/* SPDX-License-Identifier: Apache-2.0 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "sdkconfig.h"

typedef struct {
    bool enabled;
    bool listening;
    bool runner_ok;
    uint32_t wakes;
    uint32_t cancels;
    uint32_t session_starts;
    uint32_t dropped_frames;
} muse_wakeword_status_t;

#if CONFIG_MUSE_WAKEWORD_ENABLE
esp_err_t muse_wakeword_init(void);
void muse_wakeword_on_audio(const int16_t *pcm, size_t frames);
void muse_wakeword_set_enabled(bool on);
bool muse_wakeword_enabled(void);
void muse_wakeword_status(muse_wakeword_status_t *out);
#else
static inline esp_err_t muse_wakeword_init(void) { return ESP_OK; }
static inline void muse_wakeword_on_audio(const int16_t *pcm, size_t frames)
{
    (void)pcm;
    (void)frames;
}
static inline void muse_wakeword_set_enabled(bool on) { (void)on; }
static inline bool muse_wakeword_enabled(void) { return false; }
static inline void muse_wakeword_status(muse_wakeword_status_t *out)
{
    if (out) *out = (muse_wakeword_status_t){ 0 };
}
#endif
