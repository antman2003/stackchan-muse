# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0

"""Source contracts for the bounded Hey Muse reply-interrupt path.

The target build proves the C types and symbols.  These checks keep the safety
gates visible: capture is armed only for session reply playback, wake audio is
not admitted during other active-session states, and a detected wake uses the
existing cancel-then-record path rather than opening a second session.
"""

import re
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
VOICE = (ROOT / "components/muse/muse_voice.c").read_text(encoding="utf-8")
WAKE = (ROOT / "components/muse/muse_wakeword_glue.c").read_text(encoding="utf-8")


def function_body(source: str, name: str) -> str:
    match = re.search(rf"\b{name}\s*\([^;]*?\)\s*\{{", source, re.S)
    if not match:
        raise AssertionError(f"function not found: {name}")
    depth = 1
    pos = match.end()
    while pos < len(source) and depth:
        if source[pos] == "{":
            depth += 1
        elif source[pos] == "}":
            depth -= 1
        pos += 1
    if depth:
        raise AssertionError(f"unterminated function: {name}")
    return source[match.end():pos - 1]


class VoiceBargeInContract(unittest.TestCase):
    def test_reply_capture_is_session_and_playback_gated(self):
        reply = function_body(VOICE, "hatch_reply")
        arm = reply.index("__atomic_store_n(&s_barge_in_armed, true")
        first_pcm = reply.index("if (!speaking)")
        self.assertGreater(arm, first_pcm)
        self.assertRegex(reply[first_pcm:arm + 100], r"(?s)if \(session_turn\).*s_barge_in_armed")
        self.assertIn("muse_audio_read(mic, MUSE_AUDIO_CHUNK)", reply)
        self.assertIn("muse_wakeword_on_audio(mic, MUSE_AUDIO_CHUNK)", reply)
        self.assertGreater(reply.rindex("__atomic_store_n(&s_barge_in_armed, false"), arm)

    def test_active_session_only_admits_audio_in_barge_window(self):
        on_audio = function_body(WAKE, "muse_wakeword_on_audio")
        self.assertIn("barge_in = session && muse_voice_barge_in_armed()", on_audio)
        self.assertIn("(session && !barge_in)", on_audio)

    def test_reply_wake_requests_interrupt_not_new_session(self):
        task = function_body(WAKE, "wake_task")
        branch = task[task.index("if (barge_in)"):task.index("muse_state_set_asleep(false)")]
        self.assertIn("muse_voice_request_barge_in()", branch)
        self.assertNotIn("muse_voice_request_session_start()", branch)

    def test_interrupt_cancels_turn_and_reuses_record_path(self):
        reply = function_body(VOICE, "hatch_reply")
        branch = reply[reply.index("if (barge_in_us)"):reply.index("size_t n = muse_hatch_turn_read")]
        self.assertIn("muse_hatch_turn_cancel()", branch)
        self.assertIn("return true", branch)
        finish = function_body(VOICE, "finish_note")
        self.assertIn("return interrupted", finish)
        task = function_body(VOICE, "voice_task")
        self.assertIn("record(pending_down, endpoint_start", task)


if __name__ == "__main__":
    unittest.main()
