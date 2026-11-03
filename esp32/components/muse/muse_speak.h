#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Cloud speech. begin() is false when Azure is not configured. */
bool muse_speak_begin(const char *utf8);
/* Queues another sentence onto the utterance begin() started, without
 * clearing audio that has not been played. 0 if that utterance already ended. */
size_t muse_speak_more(const char *utf8);
void muse_speak_cancel(void);

/* Next 16 kHz samples. -1 means audio has not arrived yet; 0 means finished. */
int muse_speak_take(int16_t *dst, int max_samples);
