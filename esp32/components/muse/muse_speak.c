/*
 * Azure Speech for a finished reply: 16 kHz mono PCM streamed into the
 * existing onboard speech path. The key stays in NVS and is never logged.
 */

#include "muse_speak.h"

#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"

#include "muse_settings.h"
#include "muse_text.h"

static const char *TAG = "muse_speak";

#define TEXT_CAP 900
#define SSML_CAP (TEXT_CAP * 6 + 256)
#define PCM_RING (64 * 1024)
#define HTTP_STACK (16 * 1024)

static TaskHandle_t s_task;
static StreamBufferHandle_t s_pcm;
static SemaphoreHandle_t s_lock;
static char s_text[TEXT_CAP + 1];
static char s_next[TEXT_CAP + 1];
static volatile uint32_t s_gen;
static volatile bool s_running;
static volatile bool s_failed;

static bool current(uint32_t gen)
{
    return gen == s_gen && s_running;
}

static size_t xml_escape(const char *in, char *out, size_t cap)
{
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)in; *p && n + 8 < cap;) {
        const char *esc = NULL;
        if (*p == '&') {
            esc = "&amp;";
        } else if (*p == '<') {
            esc = "&lt;";
        } else if (*p == '>') {
            esc = "&gt;";
        } else if (*p == '"') {
            esc = "&quot;";
        } else if (*p == '\'') {
            esc = "&apos;";
        }
        if (esc) {
            size_t k = strlen(esc);
            memcpy(out + n, esc, k);
            n += k;
            p++;
            continue;
        }
        size_t bytes = *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : *p >= 0xC0 ? 2 : 1;
        if (n + bytes >= cap) {
            break;
        }
        memcpy(out + n, p, bytes);
        n += bytes;
        p += bytes;
    }
    out[n] = '\0';
    return n;
}

static bool fetch(uint32_t gen)
{
    char key[MUSE_AZURE_KEY_MAX + 1];
    char region[MUSE_AZURE_REGION_MAX + 1];
    char url[96];
    char *ssml = NULL;
    muse_settings_azure_key(key);
    muse_settings_azure_region(region);
    if (!key[0] || !region[0]) {
        return false;
    }
    snprintf(url, sizeof(url), "https://%s.tts.speech.microsoft.com/cognitiveservices/v1", region);

    ssml = heap_caps_malloc(SSML_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!ssml) {
        memset(key, 0, sizeof(key));
        return false;
    }
    char *escaped = heap_caps_malloc(TEXT_CAP * 6 + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!escaped) {
        free(ssml);
        memset(key, 0, sizeof(key));
        return false;
    }
    xml_escape(s_text, escaped, TEXT_CAP * 6 + 1);
    const char *voice = muse_text_has_cjk(s_text) ? "zh-CN-XiaoxiaoNeural" : "en-US-JennyNeural";
    const char *lang = muse_text_has_cjk(s_text) ? "zh-CN" : "en-US";
    int body = snprintf(ssml, SSML_CAP,
                        "<speak version='1.0' xml:lang='%s'><voice name='%s'>%s</voice></speak>",
                        lang, voice, escaped);
    free(escaped);
    if (body < 0 || body >= SSML_CAP) {
        free(ssml);
        memset(key, 0, sizeof(key));
        return false;
    }

    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = 15000,
        .buffer_size = 2048,
    };
    esp_http_client_handle_t http = esp_http_client_init(&cfg);
    bool ok = false;
    size_t audio = 0;
    if (!http) {
        goto done;
    }
    esp_http_client_set_header(http, "Ocp-Apim-Subscription-Key", key);
    memset(key, 0, sizeof(key));
    esp_http_client_set_header(http, "Content-Type", "application/ssml+xml");
    esp_http_client_set_header(http, "X-Microsoft-OutputFormat", "raw-16khz-16bit-mono-pcm");
    esp_http_client_set_header(http, "User-Agent", "stackchan-muse");
    if (esp_http_client_open(http, body) != ESP_OK) {
        ESP_LOGW(TAG, "cannot reach Azure Speech");
        goto done;
    }
    if (esp_http_client_write(http, ssml, body) != body || esp_http_client_fetch_headers(http) < 0) {
        ESP_LOGW(TAG, "Azure request failed");
        goto done;
    }
    int status = esp_http_client_get_status_code(http);
    if (status != 200) {
        ESP_LOGW(TAG, "Azure HTTP %d voice=%s", status, voice);
        goto done;
    }
    ESP_LOGI(TAG, "Azure voice=%s region=%s", voice, region);
    uint8_t buf[1024];
    uint8_t pending = 0;
    bool have_pending = false;
    while (current(gen)) {
        int n = esp_http_client_read(http, (char *)buf, sizeof(buf));
        if (n < 0) {
            goto done;
        }
        if (n == 0) {
            ok = audio > 0 && !have_pending;
            break;
        }
        const uint8_t *p = buf;
        if (have_pending) {
            uint8_t pair[2] = {pending, p[0]};
            if (xStreamBufferSend(s_pcm, pair, 2, pdMS_TO_TICKS(1000)) != 2) {
                goto done;
            }
            audio += 2;
            p++;
            n--;
            have_pending = false;
        }
        size_t even = (size_t)n & ~1u;
        size_t sent = 0;
        while (sent < even && current(gen)) {
            size_t put = xStreamBufferSend(s_pcm, p + sent, even - sent, pdMS_TO_TICKS(1000));
            if (!put) {
                goto done;
            }
            sent += put;
            audio += put;
        }
        if ((size_t)n != even) {
            pending = p[even];
            have_pending = true;
        }
    }
    ESP_LOGI(TAG, "Azure audio %u bytes", (unsigned)audio);
done:
    if (http) {
        esp_http_client_cleanup(http);
    }
    free(ssml);
    memset(key, 0, sizeof(key));
    return ok && current(gen);
}

/* Copies a queued sentence into s_text. If none is waiting, this utterance ends. */
static bool continue_or_stop(uint32_t gen)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool go = gen == s_gen && s_next[0];
    if (go) {
        memcpy(s_text, s_next, sizeof(s_text));
        s_next[0] = '\0';
    } else if (gen == s_gen) {
        s_running = false;
    }
    xSemaphoreGive(s_lock);
    return go;
}

static void worker(void *arg)
{
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        uint32_t gen = s_gen;
        if (!s_running || gen != s_gen) {
            continue;
        }
        xStreamBufferReset(s_pcm);
        do {
            s_failed = !fetch(gen);
        } while (continue_or_stop(gen));
    }
}

bool muse_speak_begin(const char *utf8)
{
    if (!utf8 || !utf8[0] || !muse_settings_azure_ready()) {
        return false;
    }
    if (!s_task) {
        s_lock = xSemaphoreCreateMutex();
        uint8_t *ring = heap_caps_malloc(PCM_RING + 1, MALLOC_CAP_SPIRAM);
        StaticStreamBuffer_t *state = heap_caps_malloc(sizeof(*state), MALLOC_CAP_SPIRAM);
        if (!s_lock || !ring || !state) {
            return false;
        }
        s_pcm = xStreamBufferCreateStatic(PCM_RING, 2, ring, state);
        if (!s_pcm || xTaskCreatePinnedToCoreWithCaps(worker, "azure_tts", HTTP_STACK, NULL, 4, &s_task,
                                                      tskNO_AFFINITY, MALLOC_CAP_SPIRAM) != pdPASS) {
            s_task = NULL;
            return false;
        }
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_gen++;
    s_running = true;
    s_failed = false;
    size_t n = strnlen(utf8, TEXT_CAP);
    while (n && ((uint8_t)utf8[n] & 0xC0) == 0x80) {
        n--;
    }
    memcpy(s_text, utf8, n);
    s_text[n] = '\0';
    s_next[0] = '\0';
    if (s_pcm) {
        xStreamBufferReset(s_pcm);
    }
    xSemaphoreGive(s_lock);
    xTaskNotifyGive(s_task);
    return true;
}

size_t muse_speak_more(const char *utf8)
{
    if (!utf8 || !utf8[0] || !s_lock) {
        return 0;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    size_t n = 0;
    /* One sentence ahead only. Appending here would glue the rest of a long
     * reply into the next request, and Azure then waits before any audio. */
    if (s_running && !s_next[0]) {
        size_t have = strlen(s_next);
        n = strnlen(utf8, TEXT_CAP - have);
        while (n && ((uint8_t)utf8[n] & 0xC0) == 0x80) {
            n--;
        }
        if (have + n > TEXT_CAP) {
            n = 0;
        }
        if (n) {
            memcpy(s_next + have, utf8, n);
            s_next[have + n] = '\0';
        }
    }
    xSemaphoreGive(s_lock);
    return n;
}

void muse_speak_cancel(void)
{
    if (s_lock) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
    }
    s_gen++;
    s_running = false;
    s_next[0] = '\0';
    if (s_lock) {
        xSemaphoreGive(s_lock);
    }
}

int muse_speak_take(int16_t *dst, int max_samples)
{
    if (!s_pcm || max_samples <= 0) {
        return 0;
    }
    size_t got = xStreamBufferReceive(s_pcm, dst, (size_t)max_samples * sizeof(int16_t), 0);
    if (got >= sizeof(int16_t)) {
        return (int)(got / sizeof(int16_t));
    }
    return s_running ? -1 : 0;
}
