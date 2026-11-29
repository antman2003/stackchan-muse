# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Caption wrapping keeps words whole and breaks CJK between characters,
without putting closing punctuation at the start of a line."""

from __future__ import annotations

import os
import shlex
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
CLOSING = "、。，．：；！？）」』】》"


class CaptionWrapTest(unittest.TestCase):
    binary: Path

    @classmethod
    def setUpClass(cls) -> None:
        cc = shlex.split(os.environ.get("CC", "cc"))
        if not cc or shutil.which(cc[0]) is None:
            raise unittest.SkipTest("C compiler not available")
        cls.tmp = tempfile.TemporaryDirectory()
        cls.binary = Path(cls.tmp.name) / "muse_serial_chat_harness"
        command = [
            *cc,
            "-include",
            str(ROOT / "tests" / "host_compat.h"),
            "-std=gnu11",
            "-Wall",
            "-Wextra",
            "-Werror",
            "-I",
            str(ROOT / "components" / "muse"),
            str(ROOT / "tests" / "muse_serial_chat_harness.c"),
            str(ROOT / "components" / "muse" / "muse_chat_text.c"),
            str(ROOT / "components" / "muse" / "muse_text.c"),
            "-o",
            str(cls.binary),
        ]
        proc = subprocess.run(
            command,
            cwd=ROOT,
            text=True,
            capture_output=True,
        )
        if proc.returncode:
            raise AssertionError(proc.stdout + proc.stderr)
        cls.core_binary = Path(cls.tmp.name) / "muse_serial_chat_harness_cores3"
        core_command = command.copy()
        core_command.insert(len(cc), "-DCONFIG_MUSE_BOARD_M5STACK_CORES3=1")
        core_command[-1] = str(cls.core_binary)
        proc = subprocess.run(
            core_command,
            cwd=ROOT,
            text=True,
            capture_output=True,
        )
        if proc.returncode:
            raise AssertionError(proc.stdout + proc.stderr)

    @classmethod
    def tearDownClass(cls) -> None:
        cls.tmp.cleanup()

    def wrap(self, text: str, cols: int) -> list[str]:
        proc = subprocess.run(
            [str(self.binary), "caption", str(cols)],
            input=text.encode(),
            capture_output=True,
            check=True,
        )
        return proc.stdout.decode().splitlines()

    def ticker(self, text: str, cols: int, byte_at: int) -> str:
        proc = subprocess.run(
            [str(self.binary), "ticker", str(cols), str(byte_at)],
            input=text.encode(),
            capture_output=True,
            check=True,
        )
        return proc.stdout.decode()

    def core_ticker(self, text: str, cols: int, byte_at: int) -> str:
        proc = subprocess.run(
            [str(self.core_binary), "ticker", str(cols), str(byte_at)],
            input=text.encode(),
            capture_output=True,
            check=True,
        )
        return proc.stdout.decode()

    def test_words_stay_whole(self) -> None:
        self.assertEqual(self.wrap("the quick brown fox jumps", 10), ["the quick", "brown fox", "jumps"])

    def test_stackchan_moves_to_next_line(self) -> None:
        self.assertEqual(self.wrap("一二三四五六七八StackChan!", 10), ["一二三四五六七八", "StackChan!"])

    def test_cjk_fills_each_line(self) -> None:
        text = "还伴有八级左右的雷雨大风和短时强降水出门记得带伞注意安全"
        lines = self.wrap(text, 13)
        self.assertEqual("".join(lines), text)
        self.assertEqual([len(line) for line in lines], [13, 13, 2])

    def test_closing_punctuation_never_starts_a_line(self) -> None:
        self.assertEqual(self.wrap("一二三四五，六七", 5), ["一二三四", "五，六七"])
        for cols in range(4, 16):
            lines = self.wrap("好消息在后头：冷空气正在南下，明天雨就收了。气温一路往下走。", cols)
            for line in lines[1:]:
                self.assertNotIn(line[:1], CLOSING, f"{cols} columns: {line!r}")

    def test_mixed_text_breaks_at_spaces_or_between_cjk(self) -> None:
        self.assertEqual(self.wrap("Muse 说 hello world", 8), ["Muse 说", "hello", "world"])

    def test_one_line_cjk_moves_one_character_at_a_time(self) -> None:
        text = "一二三四五六七八"
        self.assertEqual(self.ticker(text, 5, 0), "一")
        self.assertEqual(self.ticker(text, 5, len("一".encode())), "一二")
        self.assertEqual(self.ticker(text, 5, len("一二三四五".encode())), "二三四五六")

    def test_cores3_one_line_english_uses_the_same_ticker(self) -> None:
        text = "ABCDEFGH"
        self.assertEqual(self.core_ticker(text, 5, 0), "A")
        self.assertEqual(self.core_ticker(text, 5, 4), "ABCDE")
        # CoreS3 keeps reached text; LVGL clips the left edge by glyph pixels.
        self.assertEqual(self.core_ticker(text, 5, 5), "ABCDEF")


if __name__ == "__main__":
    unittest.main()
