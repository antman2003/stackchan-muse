/* SPDX-License-Identifier: Apache-2.0 */

#include "muse_wakeword_glue.h"

#if CONFIG_MUSE_WAKEWORD_ENABLE

#include <stdatomic.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"

#include "muse_audio.h"
#include "muse_mem.h"
#include "muse_state.h"
#include "muse_voice.h"
#include "muse_wakeword.h"
#include "ww_runner.h"

static const char *TAG = "muse_wake";

#define TAP_CHUNKS 25
#define TAP_BYTES (TAP_CHUNKS * MUSE_AUDIO_CHUNK * sizeof(int16_t))
#define WAKE_TASK_STACK 8192
#define WAKE_TASK_PRIO 5
#define HANDOFF_TIMEOUT_US (3 * 1000000LL)

static StreamBufferHandle_t s_tap;
static ww_runner_t *s_runner;
static muse_wakeword_core_t s_core;
static atomic_bool s_enabled = true;
static atomic_bool s_handoff;
static atomic_uint s_dropped_frames;
static atomic_uint s_wakes;
static atomic_uint s_cancels;
static atomic_uint s_session_starts;
static atomic_bool s_runner_ok;
static int64_t s_handoff_us;
static bool s_saw_session;

static void core_idle(void)
{
    s_core.state = MUSE_WW_IDLE;
    s_core.armed_chunks = 0;
    s_core.capture_chunks = 0;
    s_core.silence_chunks = 0;
}

bool muse_wakeword_enabled(void)
{
    return atomic_load(&s_enabled);
}

void muse_wakeword_set_enabled(bool on)
{
    atomic_store(&s_enabled, on);
    if (!on) atomic_store(&s_handoff, false);
}

void muse_wakeword_on_audio(const int16_t *pcm, size_t frames)
{
    bool session = muse_voice_session_active();
    bool barge_in = session && muse_voice_barge_in_armed();
    if (!s_tap || !atomic_load(&s_enabled) || atomic_load(&s_handoff)
        || (session && !barge_in) || frames != MUSE_AUDIO_CHUNK) {
        return;
    }
    size_t bytes = frames * sizeof(*pcm);
    if (xStreamBufferSend(s_tap, pcm, bytes, 0) != bytes) {
        atomic_fetch_add(&s_dropped_frames, frames);
    }
}

static void reset_listener(void)
{
    core_idle();
    ww_runner_reset(s_runner);
    xStreamBufferReset(s_tap);
}

static void wake_task(void *arg)
{
    (void)arg;
    int16_t pcm[MUSE_AUDIO_CHUNK];
    bool applied = false;
    for (;;) {
        bool enabled = atomic_load(&s_enabled);
        bool session = muse_voice_session_active();
        bool barge_in = session && muse_voice_barge_in_armed();
        bool handoff = atomic_load(&s_handoff);

        if (session) s_saw_session = true;
        if (handoff && ((!session && s_saw_session)
                        || (!session && esp_timer_get_time() - s_handoff_us > HANDOFF_TIMEOUT_US))) {
            atomic_store(&s_handoff, false);
            s_saw_session = false;
            handoff = false;
            reset_listener();
        }

        bool listening = enabled && !handoff && (!session || barge_in);
        if (listening != applied) {
            ww_runner_set_listening(s_runner, listening);
            if (!listening) reset_listener();
            applied = listening;
            ESP_LOGI(TAG, "listening %s", listening ? "on" : "off");
        }
        atomic_store(&s_runner_ok, ww_runner_ok(s_runner));

        size_t got = xStreamBufferReceive(s_tap, pcm, sizeof(pcm), pdMS_TO_TICKS(20));
        if (!listening || got != sizeof(pcm)) continue;

        ww_event_t event = ww_runner_feed(s_runner, pcm, MUSE_AUDIO_CHUNK);
        muse_ww_state_t before = muse_wakeword_core_state(&s_core);
        muse_wakeword_input_t in = {
            .event = event,
            .voiced = muse_wakeword_energy_voiced(pcm, MUSE_AUDIO_CHUNK,
                                                   MUSE_WAKEWORD_ENERGY_RMS_DEFAULT),
            .enabled = true,
        };
        uint32_t action = muse_wakeword_core_tick(&s_core, &in);
        muse_ww_state_t after = muse_wakeword_core_state(&s_core);

        if (before == MUSE_WW_IDLE && after == MUSE_WW_ARMED) {
            atomic_fetch_add(&s_wakes, 1);
            if (barge_in) {
                core_idle();
                ww_runner_reset(s_runner);
                muse_voice_request_barge_in();
                ESP_LOGI(TAG, "Hey Muse detected during reply: requested voice barge-in");
                continue;
            }
            muse_state_set_asleep(false);
            muse_state_set_caption("HEY MUSE HEARD - SPEAK NOW");
            /* The conversation controller already owns a tested VAD and its
             * 5 s start window.  Hand off immediately instead of applying a
             * second fixed-RMS speech gate here: that gate can hear the wake
             * model succeed yet reject the following, quieter question. */
            atomic_fetch_add(&s_session_starts, 1);
            atomic_store(&s_handoff, true);
            s_handoff_us = esp_timer_get_time();
            s_saw_session = false;
            core_idle();
            ww_runner_reset(s_runner);
            muse_voice_request_session_start();
            ESP_LOGI(TAG, "Hey Muse detected: requested conversation session");
        }
        if (action & MUSE_WW_ACTION_CANCELLED) {
            atomic_fetch_add(&s_cancels, 1);
            muse_state_set_caption("%s", "");
            ESP_LOGI(TAG, "wake ignored: no speech followed");
        }
        if (action & MUSE_WW_ACTION_POST_PTT_DOWN) {
            atomic_fetch_add(&s_session_starts, 1);
            atomic_store(&s_handoff, true);
            s_handoff_us = esp_timer_get_time();
            s_saw_session = false;
            core_idle();
            ww_runner_reset(s_runner);
            muse_voice_request_session_start();
            ESP_LOGI(TAG, "speech after wake: requested conversation session");
        }
    }
}

esp_err_t muse_wakeword_init(void)
{
    if (s_runner) return ESP_OK;
    s_tap = xStreamBufferCreateWithCaps(TAP_BYTES, MUSE_AUDIO_CHUNK * sizeof(int16_t), MUSE_BIG_CAPS);
    ww_config_t runner_cfg = {
        .sample_rate_hz = MUSE_AUDIO_RATE,
        .sensitivity = WW_SENSITIVITY_DEFAULT,
        .vad = WW_VAD_ENERGY,
    };
    s_runner = ww_runner_create(&runner_cfg);
    if (!s_tap || !s_runner) {
        ESP_LOGE(TAG, "wake word init failed");
        return ESP_ERR_NO_MEM;
    }
    muse_wakeword_config_t core_cfg = muse_wakeword_default_config();
    muse_wakeword_core_init(&s_core, &core_cfg);
    atomic_store(&s_runner_ok, ww_runner_ok(s_runner));
    if (xTaskCreatePinnedToCoreWithCaps(wake_task, "muse_wake", WAKE_TASK_STACK, NULL,
                                        WAKE_TASK_PRIO, NULL, MUSE_AUDIO_CORE,
                                        MUSE_BIG_CAPS) != pdPASS) {
        ESP_LOGE(TAG, "wake task allocation failed");
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(TAG, "Hey Muse runner ready; listening on");
    return ESP_OK;
}

void muse_wakeword_status(muse_wakeword_status_t *out)
{
    if (!out) return;
    *out = (muse_wakeword_status_t){
        .enabled = atomic_load(&s_enabled),
        .listening = atomic_load(&s_enabled) && !atomic_load(&s_handoff)
                     && (!muse_voice_session_active() || muse_voice_barge_in_armed()),
        .runner_ok = atomic_load(&s_runner_ok),
        .wakes = atomic_load(&s_wakes),
        .cancels = atomic_load(&s_cancels),
        .session_starts = atomic_load(&s_session_starts),
        .dropped_frames = atomic_load(&s_dropped_frames),
    };
}

#endif
