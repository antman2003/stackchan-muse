/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 the StackChan K151 Muse port authors.
 */

/*
 * Energy-based speech endpoint detection for bounded hands-free turns.
 * Adapted from references/StackChan-Muse. The thresholds are reference
 * defaults and must be verified and tuned during target-device validation.
 * Frames are 20 ms of mono PCM at 16 kHz.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MUSE_VAD_FRAME 320
#define MUSE_VAD_MARGIN_DB 10.0f
#define MUSE_VAD_MIN_DB (-60.0f)
#define MUSE_VAD_START_FRAMES 5
#define MUSE_VAD_END_FRAMES 100
#define MUSE_VAD_MIN_SPEECH 20
#define MUSE_VAD_FLOOR_INIT (-70.0f)
#define MUSE_VAD_BELOW_PEAK_DB 16.0f

typedef enum {
    MUSE_VAD_NONE,
    MUSE_VAD_START,
    MUSE_VAD_END,
    MUSE_VAD_NOISE,
} muse_vad_event_t;

typedef struct {
    float floor_db;
    bool in_speech;
    int run;
    int quiet;
    int speech;
    float peak_db;
} muse_vad_t;

void muse_vad_init(muse_vad_t *v);
void muse_vad_track(muse_vad_t *v, const int16_t *pcm, size_t n);
void muse_vad_reset(muse_vad_t *v);
float muse_vad_frame_db(const int16_t *pcm, size_t n);
muse_vad_event_t muse_vad_feed(muse_vad_t *v, const int16_t *pcm, size_t n);
