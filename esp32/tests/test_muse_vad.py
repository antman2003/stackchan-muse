"""Host tests for the energy-based speech endpoint detector."""

from __future__ import annotations

import math
import os
import random
import shlex
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
RATE = 16000
FRAME = 320


def segment(seconds: float, db: float, speech: bool, rng: random.Random) -> list[int]:
    sample_count = int(seconds * RATE)
    amplitude = 32768 * 10 ** (db / 20)
    output = []
    for i in range(sample_count):
        if speech:
            envelope = 0.6 + 0.4 * math.sin(2 * math.pi * 4 * i / RATE)
            value = envelope * (
                math.sin(2 * math.pi * 180 * i / RATE)
                + 0.5 * math.sin(2 * math.pi * 540 * i / RATE)
            )
            value = value / 0.79 + rng.gauss(0, 0.05)
        else:
            value = rng.gauss(0, 1)
        output.append(max(-32768, min(32767, int(amplitude * value))))
    return output


class VadTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        compiler = shlex.split(os.environ.get("CC", "cc"))
        if not compiler or shutil.which(compiler[0]) is None:
            raise unittest.SkipTest("C compiler not available")
        cls.temp_dir = tempfile.TemporaryDirectory()
        cls.addClassCleanup(cls.temp_dir.cleanup)
        cls.executable = Path(cls.temp_dir.name) / ("muse_vad.exe" if os.name == "nt" else "muse_vad")
        include = ROOT / "components" / "muse"
        harness = ROOT / "tests" / "muse_vad_harness.c"
        source = ROOT / "components" / "muse" / "muse_vad.c"
        if Path(compiler[0]).stem.lower() == "cl":
            command = [
                *compiler,
                "/nologo",
                "/std:c11",
                "/W4",
                "/WX",
                "/D_CRT_SECURE_NO_WARNINGS",
                f"/I{include}",
                str(harness),
                str(source),
                f"/Fe:{cls.executable}",
            ]
        else:
            command = [
                *compiler,
                "-std=gnu11",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-I",
                str(include),
                str(harness),
                str(source),
                "-lm",
                "-o",
                str(cls.executable),
            ]
        subprocess.run(command, check=True)

    def events(
        self, *parts: tuple[float, float, bool], idle_seconds: float = 0
    ) -> list[tuple[float, str]]:
        rng = random.Random(1)
        pcm = []
        for seconds, db, speech in parts:
            pcm += segment(seconds, db, speech, rng)
        env = {**os.environ, "VAD_TRACK": str(int(idle_seconds * RATE / FRAME))}
        result = subprocess.run(
            [str(self.executable)],
            input=struct.pack(f"<{len(pcm)}h", *pcm),
            capture_output=True,
            check=True,
            env=env,
        )
        words = result.stdout.decode().split()
        return [(int(words[i]) * FRAME / RATE, words[i + 1]) for i in range(0, len(words), 2)]

    def test_one_utterance_starts_and_ends(self) -> None:
        events = self.events((1.0, -72, False), (1.5, -44, True), (2.0, -72, False))
        self.assertEqual([event for _, event in events], ["start", "end"])
        self.assertAlmostEqual(events[0][0], 1.08, delta=0.06)
        self.assertAlmostEqual(events[1][0], 4.48, delta=0.06)

    def test_short_noise_is_rejected(self) -> None:
        events = self.events((1, -72, False), (0.2, -44, True), (2, -72, False))
        self.assertEqual([event for _, event in events], ["start", "noise"])

    def test_pause_inside_utterance_does_not_end_it(self) -> None:
        events = self.events(
            (1, -72, False),
            (1, -44, True),
            (1.0, -72, False),
            (1, -44, True),
            (2.0, -72, False),
        )
        self.assertEqual([event for _, event in events], ["start", "end"])

    def test_slowly_rising_noise_does_not_start(self) -> None:
        parts = [(0.5, -72 + i, False) for i in range(20)]
        self.assertEqual(self.events(*parts), [])

    def test_tracked_steady_background_allows_louder_speech(self) -> None:
        events = self.events(
            (5, -45, False),
            (1, -45, False),
            (2, -25, True),
            (3, -45, False),
            idle_seconds=5,
        )
        self.assertEqual([event for _, event in events], ["start", "end"])


if __name__ == "__main__":
    unittest.main()
