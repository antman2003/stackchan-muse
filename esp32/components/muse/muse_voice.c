/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "muse_voice.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "muse_adpcm.h"
#include "muse_audio.h"
#include "muse_latency.h"
#include "muse_board.h"
#include "muse_chat.h"
#include "muse_input.h"
#include "muse_mem.h"
#include "muse_settings.h"
#include "muse_state.h"
#include "muse_text.h"
#include "muse_vad.h"
#include "muse_wakeword_glue.h"
#include "muse_wifi.h"

static const char *TAG = "muse_voice";

#define HELD_MAX_SECS 15
#define LIVE_MAX_SECS 30
#define TAIL_FRAMES (MUSE_AUDIO_RATE * 12 / 100)   /* capture lag + poll interval, stops before the release click */
#define HELD_MAX_FRAMES (MUSE_AUDIO_RATE * HELD_MAX_SECS)
#define LIVE_MAX_FRAMES (MUSE_AUDIO_RATE * LIVE_MAX_SECS)
#define MIN_HELD_FRAMES (MUSE_AUDIO_RATE * 3 / 10)   /* shorter presses are taps, not speech */
#if CONFIG_MUSE_BOARD_M5STACK_CARDPUTER_ADV
#define PRE_CHUNKS 6                                   /* 120 ms; a 320 ms upload burst stalls on the ADV */
#else
#define PRE_CHUNKS 16                                  /* 320 ms of audio kept from before the press */
#endif
#define SETTLE_CHUNKS 10   /* after Muse makes a sound, 200 ms of capture is its own tail */
#define SESSION_GUARD_CHUNKS 20   /* 400 ms after a reply before endpointing resumes */
#define SESSION_FOLLOWUP_MS 5000
#define REST_BACKSTOP_MS 60000

#if CONFIG_MUSE_HATCH
/* A note recorded while Hatch is out of reach is saved in PSRAM, and goes once it's back. */
#define HOLD_NOTES 1
#else
#define HOLD_NOTES 0   /* no PSRAM: a press needs Hatch */
#endif
#define HELD_MAX 4
#define HELD_TRIES 8                            /* then a saved note is dropped */
#define HELD_POLL_MS 5000                       /* resting with notes saved: check for Wi-Fi this often */
#define HELD_KEEP_US (30LL * 60 * 1000000)      /* muse_voice_notes_waiting() */
#define RETRY_MIN_US (15LL * 1000000)
#define RETRY_MAX_US (120LL * 1000000)
#define STALL_US (30LL * 1000000)               /* Hatch took none of a note this long: give up */
#define ACK_WAIT_US (30LL * 1000000)            /* asleep, waiting for the VM to have a note */

static QueueHandle_t s_queue;
static volatile bool s_monitor;
static volatile float s_monitor_db = -100.0f;
static volatile bool s_chirp;
static volatile bool s_loopback;
static volatile bool s_mp3test;

/*
 * Pre-roll: while idle the mic keeps running into this ring, so a recording
 * can start a little before the press. People start talking as they press,
 * and the power key reports the press late.
 */
typedef struct {
#if MUSE_LOW_MEM
    muse_adpcm_t start;   /* encoder state before this chunk, to decode it alone */
    uint8_t adpcm[MUSE_AUDIO_CHUNK / 2];
#else
    int16_t pcm[MUSE_AUDIO_CHUNK];
#endif
} pre_chunk_t;

static pre_chunk_t *s_pre;   /* PRE_CHUNKS, a ring */
static size_t s_pre_next, s_pre_fill;
#if MUSE_LOW_MEM
static muse_adpcm_t s_pre_enc;
#endif
static int16_t s_chunk[MUSE_AUDIO_CHUNK];
static int s_settle;
static muse_vad_t s_vad;
static volatile bool s_session;
static volatile int s_session_request;   /* 1 starts, -1 stops */
static volatile bool s_barge_in_armed;
static volatile int64_t s_barge_in_request_us;
static volatile int64_t s_barge_in_record_us;
static int s_session_turns;
static int64_t s_session_window_us;
static int64_t s_session_deadline_us;

/*
 * The note being recorded (HOLD_NOTES), kept whole in case it can't go now.
 * Streaming, Hatch has had s_sent frames of it.
 */
static int16_t *s_rec;   /* HELD_MAX_FRAMES, only when the note may need saving */
static size_t s_rec_n, s_sent;
static bool s_live = true;
static bool s_tried;     /* it went to Hatch */

typedef struct {
    int16_t *pcm;
    size_t frames;
    int64_t at_us;   /* when it was recorded */
    int tries;
} held_note_t;

static int s_held_count;
static volatile bool s_waiting;        /* muse_voice_notes_waiting() */
#if HOLD_NOTES
static held_note_t s_held[HELD_MAX];   /* oldest first */
static int64_t s_next_send_us;
static int64_t s_send_backoff_us = RETRY_MIN_US;
#endif

/* The i-th oldest pre-roll chunk, into out. */
static void pre_get(size_t i, int16_t *out)
{
    const pre_chunk_t *c = &s_pre[(s_pre_next + PRE_CHUNKS - s_pre_fill + i) % PRE_CHUNKS];
#if MUSE_LOW_MEM
    muse_adpcm_t dec = c->start;
    muse_adpcm_decode_block(&dec, c->adpcm, MUSE_AUDIO_CHUNK, out);
#else
    memcpy(out, c->pcm, sizeof(c->pcm));
#endif
}

/* Call after Muse plays anything: its own sound must not become pre-roll. */
static void pre_reset(void)
{
    s_pre_fill = 0;
    s_settle = SETTLE_CHUNKS;
}

/* One 20 ms idle read: feeds the pre-roll ring and the settings mic meter. */
static bool idle_capture(void)
{
    if (muse_audio_read(s_chunk, MUSE_AUDIO_CHUNK) != ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(20));
        return false;
    }
    if (s_monitor) {
        float db = muse_audio_dbfs(s_chunk, MUSE_AUDIO_CHUNK);
        s_monitor_db = db > s_monitor_db ? db : s_monitor_db * 0.9f + db * 0.1f;
    }
    if (s_settle > 0) {
        s_settle--;
        return false;
    }
    muse_wakeword_on_audio(s_chunk, MUSE_AUDIO_CHUNK);
    if (!__atomic_load_n(&s_session, __ATOMIC_ACQUIRE)) {
        muse_vad_track(&s_vad, s_chunk, MUSE_AUDIO_CHUNK);
    }
    pre_chunk_t *c = &s_pre[s_pre_next];
#if MUSE_LOW_MEM
    c->start = s_pre_enc;
    muse_adpcm_encode_block(&s_pre_enc, s_chunk, MUSE_AUDIO_CHUNK, c->adpcm);
#else
    memcpy(c->pcm, s_chunk, sizeof(c->pcm));
#endif
    s_pre_next = (s_pre_next + 1) % PRE_CHUNKS;
    s_pre_fill = s_pre_fill < PRE_CHUNKS ? s_pre_fill + 1 : PRE_CHUNKS;
    return true;
}

/* Non-blocking: returns true if an event of `type` arrived (others dropped). */
static bool got_event(muse_ptt_t type)
{
    muse_input_event_t ev;
    bool hit = false;
    while (xQueueReceive(s_queue, &ev, 0) == pdTRUE) {
        muse_state_poke();
        hit |= ev.type == type;
    }
    return hit;
}

/* Level stats of a recording, gathered chunk by chunk for the log. */
typedef struct {
    double acc;
    size_t frames;
    int peak, clipped;
    float floor_db;
    float tail_db[25];   /* the last 0.5 s, to see where speech ends and the release click lands */
    size_t chunks;
} rec_stats_t;

/* Adds one captured chunk (up to MUSE_AUDIO_CHUNK frames) to the stats. */
static void keep(rec_stats_t *st, const int16_t *pcm, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        int v = abs(pcm[i]);
        st->peak = v > st->peak ? v : st->peak;
        st->clipped += v >= 32000;
        st->acc += (double)pcm[i] * pcm[i];
    }
    st->frames += n;
    if (n == MUSE_AUDIO_CHUNK) {
        float db = muse_audio_dbfs(pcm, n);
        st->floor_db = db < st->floor_db ? db : st->floor_db;
        st->tail_db[st->chunks++ % 25] = db;
    }
}

/* Gives Hatch what it has room for of the note being recorded. */
static void feed_live(void)
{
#if HOLD_NOTES
    if (s_live && s_sent < s_rec_n) {
        s_sent += muse_hatch_turn_audio_wait(s_rec + s_sent, s_rec_n - s_sent, 0);
    }
#endif
}

/* Streams the note being recorded from its start, then the rest as it comes. */
static void go_live(void)
{
    muse_hatch_turn_begin();
    s_live = s_tried = true;
    s_sent = 0;
    feed_live();
}

/* One chunk of speech: into the stats, and on to Hatch, by way of the kept note if there is one. */
static void take(rec_stats_t *st, const int16_t *pcm)
{
    keep(st, pcm, MUSE_AUDIO_CHUNK);
    if (!s_rec) {
        if (s_live) {
            muse_hatch_turn_audio(pcm, MUSE_AUDIO_CHUNK);
        }
        return;
    }
    memcpy(s_rec + s_rec_n, pcm, MUSE_AUDIO_CHUNK * sizeof(int16_t));
    s_rec_n += MUSE_AUDIO_CHUNK;
    feed_live();
}

/*
 * Records speech until release or the mode's limit, starting with the pre-roll;
 * *held gets the part after the press. A ready, unblocked Hatch streams for up
 * to LIVE_MAX_SECS without retaining a full PCM retry copy. Offline, or while
 * an older saved note has priority, HELD_MAX_SECS is kept in s_rec to send
 * later. Returns false if a live-only turn fails (why says what failed). There
 * is no start chirp: anything played now would land on top of the first words.
 */
static bool record(bool barge_in, bool endpointed, bool *no_speech,
                   size_t *held, char *why, size_t cap)
{
    *no_speech = false;
    muse_state_set_mode(MUSE_MODE_LISTENING);
    muse_state_set_progress(0);
    s_rec_n = s_sent = 0;
    s_live = s_tried = false;
    if (!s_rec || (muse_hatch_ready() && !s_held_count)) {
        go_live();
    }
    muse_state_set_caption(s_live ? "LISTENING..." : "RECORDING...");
    bool heard = false, ok = true;
    bool gave_up = false;   /* Hatch failed this note: it's kept, and goes later */
    char text[96];
    rec_stats_t st = { 0 };

    size_t n = 0;
    if (barge_in) {
        int64_t requested_us = __atomic_exchange_n(&s_barge_in_record_us, 0, __ATOMIC_ACQ_REL);
        if (requested_us) {
            ESP_LOGI(TAG, "voice barge-in: recording after %.1f ms",
                     (esp_timer_get_time() - requested_us) / 1000.0);
        }
        /* Pressed during playback: the queued tail of the reply is still sounding. */
        for (int i = 0; i < SETTLE_CHUNKS; i++) {
            muse_audio_read(s_chunk, MUSE_AUDIO_CHUNK);
        }
    } else {
        for (size_t i = 0; i < s_pre_fill; i++) {
            pre_get(i, s_chunk);
            take(&st, s_chunk);
            n += MUSE_AUDIO_CHUNK;
        }
    }
    size_t pre = n;
    bool released = false;
    const size_t max_frames = s_rec ? HELD_MAX_FRAMES : LIVE_MAX_FRAMES;
    size_t stop_at = max_frames;
    while (n + MUSE_AUDIO_CHUNK <= stop_at) {
        if (muse_audio_read(s_chunk, MUSE_AUDIO_CHUNK) != ESP_OK) {
            break;
        }
        muse_state_set_level(muse_audio_level(s_chunk, MUSE_AUDIO_CHUNK));
        take(&st, s_chunk);
        /* Live transcript as the caption. A failure stops the streaming; the
         * kept note goes later, or without one the failure is the caption. */
        muse_hatch_ev_t ev;
        while (s_live && (ev = muse_hatch_turn_event(text, sizeof(text))) != MUSE_HATCH_EV_NONE) {
            if (ev == MUSE_HATCH_EV_HEARD && text[0]) {
                heard = true;
                muse_state_set_caption("%s", text);
            } else if (ev == MUSE_HATCH_EV_ERROR) {
                ESP_LOGW(TAG, "muse: %s", text);
                muse_hatch_turn_cancel();
                s_live = false;
                gave_up = true;
                if (!s_rec) {
                    ok = false;
                    strlcpy(why, text, cap);
                    muse_state_set_caption("%s", text);
                }
            }
        }
        n += MUSE_AUDIO_CHUNK;
        if (endpointed) {
            muse_vad_event_t vad = muse_vad_feed(&s_vad, s_chunk, MUSE_AUDIO_CHUNK);
            if (vad == MUSE_VAD_NOISE) {
                *no_speech = true;
                break;
            }
            if (vad == MUSE_VAD_END && !released) {
                released = true;
                muse_latency_mark(M1_T0, "end_speech");
                size_t tail = MUSE_AUDIO_RATE / 10;
                stop_at = n + tail < max_frames ? n + tail : max_frames;
                ESP_LOGI(TAG, "session: endpoint at %.2fs", (double)n / MUSE_AUDIO_RATE);
            }
        }
        bool tick = n % (MUSE_AUDIO_CHUNK * 5) == 0;
        if (tick && s_rec && !s_live && !gave_up && !s_held_count && muse_hatch_ready()) {
            ESP_LOGI(TAG, "Muse in reach: streaming the note so far");
            go_live();
        }
        muse_state_set_progress((float)n / max_frames);
        if (!heard && ok && tick) {
            muse_state_set_caption("%s %.1fs", s_live ? "LISTENING" : "RECORDING", (double)n / MUSE_AUDIO_RATE);
        }
        /*
         * Capture runs 60-80 ms behind real time and people let go on their
         * last syllable, so keep going briefly after release.
         */
        if (!endpointed && !released && got_event(MUSE_PTT_UP)) {
            released = true;
            /* T0 is this release, not the tail and not the later upload. */
            muse_latency_mark(M1_T0, "end_speech");
            stop_at = n + TAIL_FRAMES < max_frames ? n + TAIL_FRAMES : max_frames;
        }
    }
    if (!released && !*no_speech) {
        muse_latency_mark(M1_T0, "end_speech");
    }
    muse_latency_note("tail_captured");
    muse_state_set_level(0);
    *held = n - pre;

    char tail[160];
    int tl = 0;
    size_t shown = st.chunks < 25 ? st.chunks : 25;
    for (size_t i = st.chunks - shown; i < st.chunks; i++) {
        tl += snprintf(tail + tl, sizeof(tail) - tl, " %.0f", st.tail_db[i % 25]);
    }
    ESP_LOGI(TAG, "end levels:%s", tail);
    float rms_db = st.frames ? 10.0f * log10f((float)(st.acc / st.frames / (32768.0 * 32768.0)) + 1e-10f) : -100.0f;
    ESP_LOGI(TAG, "recorded %.2fs%s: rms %.1f dBFS, peak %.1f dBFS, floor %.1f dBFS, %d clipped, gain %d dB",
             (double)n / MUSE_AUDIO_RATE, released ? "" : " (max)", rms_db < -100.0f ? -100.0f : rms_db,
             20.0 * log10((st.peak + 1) / 32768.0), st.floor_db, st.clipped, muse_settings_mic_gain());
    return ok;
}

static void go_idle(const char *caption);

#define SEND_FAILED_CAPTION "SEND FAILED - PLEASE SAY AGAIN"
#define REPLY_FAILED_CAPTION "NOTE SENT - REPLY FAILED"

/*
 * Plays Hatch's reply as it arrives, with its text as the caption. Returns
 * true if interrupted by a new press. *delivered: the VM has the note.
 */
/* Short PCM baked into flash. One plays if the reply is still silent after 2.5 s. */
#define HOLD_AFTER_US 5000000
#define HOLD_CLIPS 8

#if CONFIG_MUSE_HATCH
static const int16_t *hold_clip(int index, size_t *frames)
{
    extern const uint8_t h00_s[] asm("_binary_hold_00_pcm_start");
    extern const uint8_t h00_e[] asm("_binary_hold_00_pcm_end");
    extern const uint8_t h01_s[] asm("_binary_hold_01_pcm_start");
    extern const uint8_t h01_e[] asm("_binary_hold_01_pcm_end");
    extern const uint8_t h02_s[] asm("_binary_hold_02_pcm_start");
    extern const uint8_t h02_e[] asm("_binary_hold_02_pcm_end");
    extern const uint8_t h03_s[] asm("_binary_hold_03_pcm_start");
    extern const uint8_t h03_e[] asm("_binary_hold_03_pcm_end");
    extern const uint8_t h04_s[] asm("_binary_hold_04_pcm_start");
    extern const uint8_t h04_e[] asm("_binary_hold_04_pcm_end");
    extern const uint8_t h05_s[] asm("_binary_hold_05_pcm_start");
    extern const uint8_t h05_e[] asm("_binary_hold_05_pcm_end");
    extern const uint8_t h06_s[] asm("_binary_hold_06_pcm_start");
    extern const uint8_t h06_e[] asm("_binary_hold_06_pcm_end");
    extern const uint8_t h07_s[] asm("_binary_hold_07_pcm_start");
    extern const uint8_t h07_e[] asm("_binary_hold_07_pcm_end");
    static const uint8_t *const starts[] = { h00_s, h01_s, h02_s, h03_s, h04_s, h05_s, h06_s, h07_s };
    static const uint8_t *const ends[] = { h00_e, h01_e, h02_e, h03_e, h04_e, h05_e, h06_e, h07_e };
    *frames = (size_t)(ends[index] - starts[index]) / sizeof(int16_t);
    return (const int16_t *)starts[index];
}
#endif

static bool hatch_reply(bool *delivered)
{
    bool session_turn = __atomic_load_n(&s_session, __ATOMIC_ACQUIRE);
    muse_state_set_mode(MUSE_MODE_THINKING);
    muse_state_set_caption("SENDING VOICE NOTE");   /* until there's a transcript or reply */
    static int16_t buf[MUSE_AUDIO_CHUNK];
    static int16_t mic[MUSE_AUDIO_CHUNK];
    static const int16_t silence[MUSE_AUDIO_CHUNK];
    char text[96];
    static char page[MUSE_CAPTION_MAX];
    bool done = false, speaking = false, replied = false;
    size_t played = 0;
    const int16_t *hold = NULL;
    size_t hold_n = 0, hold_at = 0;
    bool heard_en = false;
    int64_t t0 = esp_timer_get_time();
    *delivered = false;
    __atomic_store_n(&s_barge_in_armed, false, __ATOMIC_RELEASE);
    __atomic_store_n(&s_barge_in_request_us, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s_barge_in_record_us, 0, __ATOMIC_RELEASE);
    for (;;) {
        muse_hatch_ev_t ev;
        while ((ev = muse_hatch_turn_event(text, sizeof(text))) != MUSE_HATCH_EV_NONE) {
            switch (ev) {
            case MUSE_HATCH_EV_HEARD:
                heard_en = text[0] && !muse_text_has_cjk(text);
                if (!speaking && !replied) {
                    muse_state_set_caption("\"%s\"", text);
                }
                break;
            case MUSE_HATCH_EV_SENT:
                *delivered = true;
                if (!speaking && !replied) {
                    muse_state_set_caption("NOTE SENT - WAITING FOR MUSE");
                }
                break;
            case MUSE_HATCH_EV_REPLY:
                if (!hold) {
                    heard_en = text[0] && !muse_text_has_cjk(text);
                }
                replied = *delivered = true;
                /* Keep the waiting caption until audio starts. Showing the
                 * opening glyph at played == 0 makes it visibly stall while
                 * TTS is still being fetched. */
                break;
            case MUSE_HATCH_EV_DONE:
                done = *delivered = true;
                break;
            case MUSE_HATCH_EV_ERROR:
                ESP_LOGW(TAG, "muse: %s", text);
                __atomic_store_n(&s_barge_in_armed, false, __ATOMIC_RELEASE);
                muse_state_set_level(0);
                go_idle(*delivered ? REPLY_FAILED_CAPTION : SEND_FAILED_CAPTION);
                return false;
            default:
                break;
            }
        }
        if (got_event(MUSE_PTT_DOWN)) {
            ESP_LOGI(TAG, "reply interrupted");
            __atomic_store_n(&s_barge_in_armed, false, __ATOMIC_RELEASE);
            muse_latency_finish("cancelled");
            muse_hatch_turn_cancel();
            muse_state_set_level(0);
            return true;
        }
        int64_t barge_in_us = __atomic_exchange_n(&s_barge_in_request_us, 0, __ATOMIC_ACQ_REL);
        if (barge_in_us) {
            __atomic_store_n(&s_barge_in_armed, false, __ATOMIC_RELEASE);
            __atomic_store_n(&s_barge_in_record_us, barge_in_us, __ATOMIC_RELEASE);
            ESP_LOGI(TAG, "voice barge-in: reply cancel after %.1f ms",
                     (esp_timer_get_time() - barge_in_us) / 1000.0);
            muse_latency_finish("voice barge-in");
            muse_hatch_turn_cancel();
            muse_state_set_level(0);
            return true;
        }
        size_t n = muse_hatch_turn_read(buf, MUSE_AUDIO_CHUNK,
                                        speaking || done || (hold && hold_at < hold_n) ? 0 : 20);
        if (n) {
            hold = NULL;   /* the reply takes the speaker */
            if (!speaking) {
                speaking = true;
                if (session_turn) {
                    __atomic_store_n(&s_barge_in_armed, true, __ATOMIC_RELEASE);
                }
                muse_state_set_mode(MUSE_MODE_SPEAKING);
                ESP_LOGI(TAG, "reply audio after %.2fs", (esp_timer_get_time() - t0) / 1e6);
            }
            muse_state_set_level(muse_audio_level(buf, n));
            /* T6/T7_PROXY: first non-silent reply chunk into the codec. Silence
             * between messages, below, is not this handoff. T7_PROXY is the
             * write returning, not speaker onset. */
            bool audible = false;
            for (size_t i = 0; i < n; i++) {
                if (buf[i]) {
                    audible = true;
                    break;
                }
            }
            if (audible) {
                muse_latency_mark(M1_T6, "playback_submit");
            }
            esp_err_t wrote = muse_audio_write(buf, n);
            if (audible && wrote == ESP_OK) {
                muse_latency_mark(M1_T7_PROXY, "playback_write_done");
            }
            played += n;
        } else if (speaking) {
            /* Between messages, and after the last one: keep the speaker fed so
             * it doesn't replay stale DMA. After the audio is drained, keep
             * advancing `played` so leftover caption can leave to the left. */
            muse_state_set_level(0);
            muse_audio_write(silence, MUSE_AUDIO_CHUNK);
            if (muse_hatch_turn_drained()) {
                played += MUSE_AUDIO_CHUNK;
            }
        } else if (done) {
            break;
        } else if (!session_turn && !hold && esp_timer_get_time() - t0 >= HOLD_AFTER_US) {
#if CONFIG_MUSE_HATCH
            /* Clips 0–5 and 7 are Xiaoxiao. Clip 6 is Jenny, matching an English reply. */
            static const int zh_clips[] = { 0, 1, 2, 3, 4, 5, 7 };
            int clip = heard_en ? 6 : zh_clips[esp_random() % (sizeof(zh_clips) / sizeof(zh_clips[0]))];
            hold = hold_clip(clip, &hold_n);
            hold_at = 0;
            ESP_LOGI(TAG, "waiting phrase");
#endif
        }
        if (!n && !speaking && hold && hold_at < hold_n) {
            size_t chunk = hold_n - hold_at < MUSE_AUDIO_CHUNK ? hold_n - hold_at : MUSE_AUDIO_CHUNK;
            muse_audio_write(hold + hold_at, chunk);
            hold_at += chunk;
        }
        if (speaking && __atomic_load_n(&s_barge_in_armed, __ATOMIC_ACQUIRE)) {
            if (muse_audio_read(mic, MUSE_AUDIO_CHUNK) == ESP_OK) {
                muse_wakeword_on_audio(mic, MUSE_AUDIO_CHUNK);
            } else {
                ESP_LOGW(TAG, "voice barge-in: mic read failed");
            }
        }
        /* Start the ticker only once playback advances its clock. */
        if (speaking && muse_hatch_turn_caption(played, page, sizeof(page))) {
            muse_state_set_caption("%s", page);
        } else if (speaking && muse_hatch_turn_drained()) {
            muse_state_set_caption("%s", "");
            if (done) {
                break;
            }
        }
    }
    __atomic_store_n(&s_barge_in_armed, false, __ATOMIC_RELEASE);
    muse_state_set_level(0);
    ESP_LOGI(TAG, "muse reply: %.2fs of audio, %.2fs total", (double)played / MUSE_AUDIO_RATE,
             (esp_timer_get_time() - t0) / 1e6);
    if (!played) {
        /* No speech (TTS unavailable): leave the reply text up for a moment. */
        vTaskDelay(pdMS_TO_TICKS(2500));
    }
    return false;
}

static void go_idle(const char *caption)
{
    muse_state_set_progress(0);
    muse_state_set_mode(MUSE_MODE_IDLE);
    muse_state_set_caption("%s", caption);
}

/* Why a press can't go to Hatch; voice notes only go there. */
static const char *not_ready_reason(void)
{
    muse_hatch_status_t st;
    muse_hatch_status(&st);
    switch (st.state) {
    case MUSE_HATCH_NOT_SET: return "SET UP MUSE FIRST";
    case MUSE_HATCH_OFFLINE: return "NO WI-FI";
    default: return "CAN'T REACH MUSE";
    }
}

static volatile bool s_resting;

/*
 * Asleep on battery with nothing to do: power the codecs down (the loop rests
 * Wi-Fi alongside). They come back within one wait on waking, and a talk press
 * that woke Muse is kept for the loop (a note may follow). On USB power
 * nothing changes asleep.
 */
static void set_resting(bool rest)
{
    if (rest == s_resting) {
        return;
    }
    s_resting = rest;
    muse_audio_power(!rest);
    muse_hatch_set_resting(rest);
    if (rest) {
        /* Presses from before sleeping are stale, but not one that just woke Muse. */
        muse_input_event_t ev;
        while (xQueueReceive(s_queue, &ev, 0) == pdTRUE) {
            if (ev.wake) {
                xQueueSendToFront(s_queue, &ev, 0);
                break;
            }
        }
    } else {
        pre_reset();
    }
    ESP_LOGI(TAG, "%s", rest ? "resting: codecs off, Wi-Fi modem sleep" : "awake: codecs on");
}

/*
 * A press that woke the screen: listen from now, into the pre-roll, and
 * record only if it's still held after a tap's length. False if it was let
 * go sooner: it only woke Muse.
 */
static bool held_on_waking(void)
{
    s_settle = 0;   /* nothing played: no tail of Muse's own to skip */
    for (size_t n = 0; n < MIN_HELD_FRAMES; n += MUSE_AUDIO_CHUNK) {
        if (got_event(MUSE_PTT_UP)) {
            return false;
        }
        idle_capture();
    }
    return !got_event(MUSE_PTT_UP);
}

static void drop_rec(void)
{
    free(s_rec);
    s_rec = NULL;
}

#if HOLD_NOTES
/* True if a press is queued, left there for the loop; releases ahead of it are dropped. */
static bool press_waiting(void)
{
    muse_input_event_t ev;
    while (xQueuePeek(s_queue, &ev, 0) == pdTRUE) {
        if (ev.type == MUSE_PTT_DOWN) {
            return true;
        }
        xQueueReceive(s_queue, &ev, 0);
    }
    return false;
}

static void back_off(void)
{
    s_next_send_us = esp_timer_get_time() + s_send_backoff_us;
    s_send_backoff_us = s_send_backoff_us * 2 > RETRY_MAX_US ? RETRY_MAX_US : s_send_backoff_us * 2;
}

/* Saves the note just recorded to send later. `tried`: Hatch failed it, so it waits out the backoff. */
static void hold_rec(bool tried)
{
    if (s_held_count >= HELD_MAX) {   /* can_record() leaves room: not expected */
        drop_rec();
        go_idle("COULDN'T SAVE THE NOTE");
        return;
    }
    int16_t *pcm = heap_caps_realloc(s_rec, s_rec_n * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_held[s_held_count++] = (held_note_t){
        .pcm = pcm ? pcm : s_rec,
        .frames = s_rec_n,
        .at_us = esp_timer_get_time(),
        .tries = tried,
    };
    s_rec = NULL;
    if (tried) {
        back_off();
    }
    ESP_LOGI(TAG, "saved a %.1fs note to send later (%d waiting)", (double)s_rec_n / MUSE_AUDIO_RATE, s_held_count);
    go_idle(tried ? "SAVED, WILL TRY AGAIN" : "SAVED, SENDS WHEN ONLINE");
}

static void drop_oldest(void)
{
    free(s_held[0].pcm);
    s_held_count--;
    memmove(s_held, s_held + 1, s_held_count * sizeof(s_held[0]));
    if (!s_held_count) {
        s_next_send_us = 0;
        s_send_backoff_us = RETRY_MIN_US;
    }
}

typedef enum {
    FED,
    FEED_FAILED,    /* the turn failed, or Hatch stopped taking audio */
    FEED_PRESSED,   /* a press is queued: it goes first */
} feed_t;

/*
 * Gives Hatch a note from *sent on, waiting for room as it goes, then ends
 * the turn. Stops for a press only if `yield`.
 */
static feed_t feed_rest(const int16_t *pcm, size_t frames, size_t *sent, bool yield)
{
    char text[96];
    int64_t moved = esp_timer_get_time();
    for (;;) {
        muse_hatch_ev_t ev;
        while ((ev = muse_hatch_turn_event(text, sizeof(text))) != MUSE_HATCH_EV_NONE) {
            if (ev == MUSE_HATCH_EV_ERROR) {
                ESP_LOGW(TAG, "muse: %s", text);
                return FEED_FAILED;
            }
        }
        if (*sent == frames) {
            break;
        }
        if (yield && press_waiting()) {
            return FEED_PRESSED;
        }
        size_t n = muse_hatch_turn_audio_wait(pcm + *sent, frames - *sent, 100);
        *sent += n;
        int64_t now = esp_timer_get_time();
        if (n) {
            moved = now;
        } else if (now - moved > STALL_US) {
            ESP_LOGW(TAG, "Muse stopped taking the note");
            return FEED_FAILED;
        }
    }
    muse_hatch_turn_end();
    return FED;
}

/* Asleep: waits for the VM to have the note just sent. */
static bool wait_delivered(void)
{
    char text[96];
    int64_t give_up = esp_timer_get_time() + ACK_WAIT_US;
    while (esp_timer_get_time() < give_up) {
        muse_hatch_ev_t ev;
        while ((ev = muse_hatch_turn_event(text, sizeof(text))) != MUSE_HATCH_EV_NONE) {
            if (ev == MUSE_HATCH_EV_SENT || ev == MUSE_HATCH_EV_REPLY || ev == MUSE_HATCH_EV_DONE) {
                return true;
            }
            if (ev == MUSE_HATCH_EV_ERROR) {
                ESP_LOGW(TAG, "muse: %s", text);
                return false;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    ESP_LOGW(TAG, "no word that the note arrived");
    return false;
}

/*
 * Sends the oldest saved note. Awake, it's a turn like any other, reply and
 * all; asleep (quiet), it's done once the VM has the note, and the reply
 * waits in the app. A press while it goes up comes first, and the note stays
 * saved. Returns true if a press interrupted the reply.
 */
static bool send_held(bool quiet)
{
    held_note_t *h = &s_held[0];
    ESP_LOGI(TAG, "sending a saved note%s: %.1fs, from %llds ago, try %d", quiet ? " (asleep)" : "",
             (double)h->frames / MUSE_AUDIO_RATE, (long long)((esp_timer_get_time() - h->at_us) / 1000000),
             h->tries + 1);
    if (!quiet) {
        muse_state_set_mode(MUSE_MODE_THINKING);
        muse_state_set_caption("SENDING SAVED NOTE");
    }
    muse_hatch_turn_begin();
    size_t sent = 0;
    feed_t fed = feed_rest(h->pcm, h->frames, &sent, true);
    bool delivered = false, interrupted = false;
    if (fed == FED && quiet) {
        delivered = wait_delivered();
    } else if (fed == FED) {
        interrupted = hatch_reply(&delivered);
    }
    if (fed != FED || quiet) {
        muse_hatch_turn_cancel();   /* asleep, the reply is left for the app */
    }
    if (fed == FEED_PRESSED) {
        if (!quiet) {
            go_idle("");
        }
        return false;
    }
    const char *caption;
    if (delivered || interrupted) {
        drop_oldest();
        s_next_send_us = 0;   /* the next one right away */
        s_send_backoff_us = RETRY_MIN_US;
        if (quiet) {
            muse_state_set_caption("SAVED NOTE SENT");
        }
        return interrupted;
    } else if (++h->tries >= HELD_TRIES) {
        ESP_LOGW(TAG, "giving up on a saved note after %d tries", h->tries);
        drop_oldest();
        caption = "COULDN'T SEND A SAVED NOTE";
    } else {
        back_off();
        caption = "SAVED NOTE: WILL TRY AGAIN";
    }
    if (quiet) {
        muse_state_set_caption("%s", caption);
    } else {
        go_idle(caption);
    }
    return false;
}

/*
 * Whether to send a saved note now: Hatch within reach and the backoff over.
 * Coming within reach starts the backoff over. Keeps s_waiting too.
 */
static bool held_due(void)
{
    static bool was_ready = true;
    if (!s_held_count) {
        was_ready = true;
        s_waiting = false;
        return false;
    }
    int64_t now = esp_timer_get_time();
    s_waiting = now - s_held[0].at_us < HELD_KEEP_US;
    bool ready = muse_hatch_ready();
    if (ready && !was_ready) {
        s_next_send_us = 0;
        s_send_backoff_us = RETRY_MIN_US;
    }
    was_ready = ready;
    return ready && now >= s_next_send_us;
}
#endif

/*
 * After the release: the rest of the note goes to Hatch and the reply plays,
 * or if it can't go now it's saved to send later. Returns true if a press
 * interrupted the reply.
 */
static bool finish_note(bool *completed)
{
    bool delivered;
    *completed = false;
#if HOLD_NOTES
    if (s_rec) {
        bool fed = false, interrupted = false;
        delivered = false;
        if (s_live && s_sent == s_rec_n) {
            muse_hatch_turn_end();   /* before the chirp, which takes ~90 ms */
            fed = true;
        }
        muse_audio_chirp(0);
        if (s_live && !fed) {
            /* Hatch is behind (still connecting, say): the rest from the kept note. */
            muse_state_set_mode(MUSE_MODE_THINKING);
            muse_state_set_caption("SENDING VOICE NOTE");
            fed = feed_rest(s_rec, s_rec_n, &s_sent, false) == FED;
            if (!fed) {
                muse_hatch_turn_cancel();
            }
        }
        if (fed) {
            interrupted = hatch_reply(&delivered);
        }
        *completed = delivered && !interrupted;
        if (delivered || interrupted) {
            drop_rec();
        } else {
            hold_rec(s_tried);
        }
        return interrupted;
    }
#endif
    muse_hatch_turn_end();   /* before the chirp, which takes ~90 ms */
    muse_audio_chirp(0);
    bool interrupted = hatch_reply(&delivered);
    *completed = delivered && !interrupted;
    return interrupted;
}

/*
 * Whether a press can record: Hatch within reach, or (HOLD_NOTES) set up
 * with room to save the note. If not, the caption says why.
 */
static bool can_record(void)
{
    if (!muse_wifi_connected()) {
        muse_wifi_apply();   /* retry now, not after the backoff */
    }
    bool ready = muse_hatch_ready();
#if HOLD_NOTES
    muse_hatch_status_t st;
    muse_hatch_status(&st);
    if (st.state == MUSE_HATCH_NOT_SET) {
        go_idle("SET UP MUSE FIRST");
        return false;
    }
    if ((!ready || s_held_count) && s_held_count >= HELD_MAX) {
        go_idle("NOTES STILL WAITING TO SEND");
        return false;
    }
    if (ready && s_held_count) {
        s_next_send_us = 0;   /* the saved ones go first, right after */
    }
    if (!ready || s_held_count) {
        s_rec = heap_caps_malloc(HELD_MAX_FRAMES * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s_rec) {
            ESP_LOGE(TAG, "no memory to keep a note");
        } else {
            ESP_LOGI(TAG, "record mode: retained, up to %d s", HELD_MAX_SECS);
        }
    } else {
        ESP_LOGI(TAG, "record mode: live stream, up to %d s (no retry copy)", LIVE_MAX_SECS);
    }
#endif
    if (!ready && !s_rec) {
        go_idle(not_ready_reason());
        return false;
    }
    return true;
}

static int take_session_request(void)
{
    return __atomic_exchange_n(&s_session_request, 0, __ATOMIC_ACQ_REL);
}

static void session_listen(bool after_reply)
{
    int64_t now = esp_timer_get_time();
    int64_t guard_us = after_reply
        ? (int64_t)SESSION_GUARD_CHUNKS * MUSE_AUDIO_CHUNK * 1000000 / MUSE_AUDIO_RATE
        : 0;
    s_pre_fill = 0;
    s_settle = after_reply ? SESSION_GUARD_CHUNKS : 0;
    s_session_window_us = now + guard_us;
    s_session_deadline_us = s_session_window_us + (int64_t)SESSION_FOLLOWUP_MS * 1000;
    muse_vad_reset(&s_vad);
    muse_state_set_progress(0);
    __atomic_store_n(&s_barge_in_armed, false, __ATOMIC_RELEASE);
    muse_state_set_level(0);
    muse_state_set_mode(MUSE_MODE_LISTENING);
    muse_state_set_caption("SESSION: LISTENING");
    ESP_LOGI(TAG, "session: %s, follow-up window %d ms%s",
             after_reply ? "auto-listen" : "start", SESSION_FOLLOWUP_MS,
             after_reply ? " after 400 ms guard" : "");
}

static void session_start(void)
{
    if (__atomic_exchange_n(&s_session, true, __ATOMIC_ACQ_REL)) {
        return;
    }
    s_session_turns = 0;
    muse_state_poke();
    session_listen(false);
}

static void session_stop(const char *reason, bool show_caption)
{
    __atomic_store_n(&s_session, false, __ATOMIC_RELEASE);
    s_session_window_us = 0;
    s_session_deadline_us = 0;
    muse_vad_reset(&s_vad);
    ESP_LOGI(TAG, "session: stop (%s)", reason);
    if (show_caption) {
        go_idle("SESSION ENDED");
    }
}

static void voice_task(void *arg)
{
    bool pending_down = false;
    muse_vad_init(&s_vad);
    muse_audio_selftest();
    for (;;) {
        bool wake = false;
        bool endpoint_start = false;
        if (!pending_down) {
            muse_input_event_t ev;
            bool asleep = muse_state_asleep();
            bool battery = muse_state_on_battery();
            bool rest = asleep && battery && !s_chirp && !s_mp3test && !s_loopback
                        && !__atomic_load_n(&s_session, __ATOMIC_ACQUIRE)
                        && !__atomic_load_n(&s_session_request, __ATOMIC_ACQUIRE)
                        && !muse_wakeword_enabled();
#if HOLD_NOTES
            /* A press goes first: send_held() leaves it queued and returns
             * without backing off, so retrying before it's read would spin. */
            if (held_due() && !press_waiting()) {
                set_resting(false);   /* full power while it goes, even asleep */
                muse_wifi_power(MUSE_WIFI_FULL);
                pending_down = send_held(asleep);
                pre_reset();
                if (!pending_down && !asleep && muse_state_mode(NULL) != MUSE_MODE_IDLE) {
                    muse_state_make_happy();
                    go_idle("");
                }
                continue;
            }
#endif
            set_resting(rest);
            /* On battery Wi-Fi rests with the codecs, and between turns dozes
             * between beacons as xiaozhi's idle does; a press wakes it fully. */
            muse_wifi_power(rest ? MUSE_WIFI_REST : battery ? MUSE_WIFI_DOZE : MUSE_WIFI_FULL);
            if (rest) {
                /* Wait for waking, USB power or a bench request without
                 * polling (the timeout is only a backstop, or a look for
                 * Wi-Fi to send saved notes), so the CPU can stay asleep. */
                muse_state_wait_awake(s_waiting ? HELD_POLL_MS : REST_BACKSTOP_MS);
                continue;
            }
            if (s_chirp) {
                s_chirp = false;
                muse_audio_chirp(1);
                pre_reset();
            }
            if (s_mp3test) {
                s_mp3test = false;
                int16_t *pcm = NULL;
                size_t n = muse_hatch_mp3_selftest(&pcm);
                for (size_t i = 0; i < n; i += MUSE_AUDIO_CHUNK) {
                    muse_audio_write(pcm + i, n - i < MUSE_AUDIO_CHUNK ? n - i : MUSE_AUDIO_CHUNK);
                }
                free(pcm);
                pre_reset();
            }
            if (s_loopback) {
                s_loopback = false;
                muse_audio_loopback_test(muse_settings_volume());
                pre_reset();
            }
            /* The 20 ms read paces this loop. */
            bool fresh = idle_capture();
            int request = take_session_request();
            if (request < 0) {
                session_stop(muse_state_asleep() ? "sleep" : "screen tap", true);
                continue;
            }
            if (request > 0) {
                session_start();
                fresh = false;   /* this frame was captured before the VAD reset */
            }
            if (__atomic_load_n(&s_session, __ATOMIC_ACQUIRE)) {
                int64_t now = esp_timer_get_time();
                if (s_session_deadline_us && now >= s_session_deadline_us) {
                    ESP_LOGI(TAG, "session: inactivity timeout after %d ms", SESSION_FOLLOWUP_MS);
                    session_stop("inactivity", true);
                    continue;
                }
                muse_state_poke();
                if (fresh && muse_vad_feed(&s_vad, s_chunk, MUSE_AUDIO_CHUNK) == MUSE_VAD_START) {
                    endpoint_start = true;
                    ESP_LOGI(TAG, "session: turn start after %.2fs in follow-up window",
                             (now - s_session_window_us) / 1e6);
                    s_session_window_us = 0;
                    s_session_deadline_us = 0;
                }
            }
            if (!endpoint_start) {
                if (xQueueReceive(s_queue, &ev, 0) != pdTRUE) {
                    continue;
                }
                muse_state_poke();
                if (ev.type != MUSE_PTT_DOWN) {
                    continue;
                }
                wake = ev.wake;
            }
        }
        if (!endpoint_start && wake && !held_on_waking()) {
            continue;   /* a tap: it only woke Muse */
        }
        muse_wifi_power(MUSE_WIFI_FULL);
        if (!can_record()) {
            if (endpoint_start) {
                session_stop("not ready", false);   /* can_record() already set the caption */
            }
            pending_down = false;
            continue;
        }
        size_t held;
        char why[96];
        bool no_speech;
        bool ok = record(pending_down, endpoint_start, &no_speech, &held, why, sizeof(why));
        pending_down = false;
        if (endpoint_start && no_speech) {
            muse_hatch_turn_cancel();
            drop_rec();
            pre_reset();
            session_listen(false);
            ESP_LOGI(TAG, "session: noise rejected");
            continue;
        }
        if (held < MIN_HELD_FRAMES && !wake && !endpoint_start) {
            muse_hatch_turn_cancel();
            drop_rec();
            pre_reset();
            go_idle("HOLD LONGER TO TALK");
            continue;
        }
        if (!ok) {
            if (__atomic_load_n(&s_session, __ATOMIC_ACQUIRE)) {
                session_stop("record error", false);
            }
            pre_reset();
            go_idle(SEND_FAILED_CAPTION);   /* Live-only audio is not retained. */
            continue;
        }
        bool turn_completed;
        pending_down = finish_note(&turn_completed);
        pre_reset();
        int request = take_session_request();
        if (request < 0) {
            session_stop(muse_state_asleep() ? "sleep" : "screen tap", true);
            pending_down = false;
            continue;
        }
        if (request > 0) {
            session_start();
        }
        if (__atomic_load_n(&s_session, __ATOMIC_ACQUIRE) && !pending_down) {
            if (!turn_completed) {
                session_stop("reply failed", false);
                continue;
            }
            s_session_turns++;
            ESP_LOGI(TAG, "session: turn end (%d)", s_session_turns);
            session_listen(true);
            continue;
        }
        if (!pending_down && muse_state_mode(NULL) != MUSE_MODE_IDLE) {
            muse_state_make_happy();
            go_idle("");
        }
    }
}

esp_err_t muse_voice_start(QueueHandle_t queue)
{
    s_queue = queue;
    s_pre = heap_caps_malloc(PRE_CHUNKS * sizeof(pre_chunk_t), MUSE_BIG_CAPS);
    if (!s_pre || muse_audio_init(muse_settings_volume(), muse_settings_mic_gain()) != ESP_OK) {
        muse_state_set_mode(MUSE_MODE_ERROR);
        muse_state_set_caption("AUDIO INIT FAILED");
        return ESP_FAIL;
    }
    /* Stack in PSRAM if there is any (this task never writes flash) to spare internal RAM for Wi-Fi/BLE. */
    if (xTaskCreatePinnedToCoreWithCaps(voice_task, "muse_voice", 6144, NULL, 6, NULL, MUSE_AUDIO_CORE,
                                        MUSE_BIG_CAPS) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    if (muse_wakeword_init() != ESP_OK) {
        ESP_LOGW(TAG, "wake word unavailable; manual conversation remains active");
    }
    return ESP_OK;
}

void muse_voice_set_monitor(bool on)
{
    s_monitor_db = -100.0f;
    s_monitor = on;
}

float muse_voice_monitor_db(void)
{
    return s_monitor_db;
}

void muse_voice_request_chirp(void)
{
    s_chirp = true;
    muse_state_nudge();
}

void muse_voice_request_loopback(void)
{
    s_loopback = true;
    muse_state_nudge();
}

void muse_voice_request_mp3test(void)
{
    s_mp3test = true;
    muse_state_nudge();
}

bool muse_voice_resting(void)
{
    return s_resting;
}

bool muse_voice_notes_waiting(void)
{
    return s_waiting;
}

void muse_voice_request_session_start(void)
{
    __atomic_store_n(&s_session_request, 1, __ATOMIC_RELEASE);
    muse_state_nudge();
}

void muse_voice_request_session_stop(void)
{
    if (__atomic_exchange_n(&s_session, false, __ATOMIC_ACQ_REL)) {
        __atomic_store_n(&s_session_request, -1, __ATOMIC_RELEASE);
        muse_state_nudge();
    }
}

bool muse_voice_session_active(void)
{
    return __atomic_load_n(&s_session, __ATOMIC_ACQUIRE);
}

void muse_voice_request_barge_in(void)
{
    if (!__atomic_load_n(&s_barge_in_armed, __ATOMIC_ACQUIRE)) {
        return;
    }
    int64_t expected = 0;
    int64_t now = esp_timer_get_time();
    __atomic_compare_exchange_n(&s_barge_in_request_us, &expected, now, false,
                                __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
}

bool muse_voice_barge_in_armed(void)
{
    return __atomic_load_n(&s_barge_in_armed, __ATOMIC_ACQUIRE);
}
