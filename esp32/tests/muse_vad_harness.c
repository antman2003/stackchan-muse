/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 the StackChan K151 Muse port authors.
 */

#include <stdio.h>
#include <stdlib.h>

#include "muse_vad.h"

int main(void)
{
    static const char *const names[] = { "none", "start", "end", "noise" };
    muse_vad_t vad;
    muse_vad_init(&vad);
    int16_t frame[MUSE_VAD_FRAME];
    int track = getenv("VAD_TRACK") ? atoi(getenv("VAD_TRACK")) : 0;

    for (int i = 0; fread(frame, sizeof(int16_t), MUSE_VAD_FRAME, stdin) == MUSE_VAD_FRAME; i++) {
        if (i < track) {
            muse_vad_track(&vad, frame, MUSE_VAD_FRAME);
            continue;
        }
        muse_vad_event_t event = muse_vad_feed(&vad, frame, MUSE_VAD_FRAME);
        if (event != MUSE_VAD_NONE) {
            printf("%d %s\n", i, names[event]);
        }
    }
    return 0;
}
