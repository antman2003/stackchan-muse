#!/usr/bin/env python3
# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0

"""Write local Azure Speech settings to a Muse board without printing them."""

import argparse
import time
from pathlib import Path

from chat import Board, BoardError, pick_port


WORKSPACE = Path(__file__).resolve().parents[4]
DEFAULT_ENV = WORKSPACE / ".local" / "secrets" / "azure-speech.env"


def read_env(path: Path) -> dict[str, str]:
    values: dict[str, str] = {}
    for raw in path.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("export "):
            line = line[7:].lstrip()
        name, sep, value = line.partition("=")
        if not sep:
            continue
        value = value.strip()
        if len(value) >= 2 and value[0] == value[-1] and value[0] in "\"'":
            value = value[1:-1]
        values[name.strip()] = value
    return values


def first(values: dict[str, str], *names: str) -> str:
    return next((values[name] for name in names if values.get(name)), "")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port")
    parser.add_argument("--env", type=Path, default=DEFAULT_ENV)
    args = parser.parse_args()

    values = read_env(args.env)
    key = first(values, "AZURE_SPEECH_KEY", "SPEECH_KEY", "AZURE_KEY")
    region = first(values, "AZURE_SPEECH_REGION", "SPEECH_REGION", "AZURE_REGION")
    missing = [name for name, value in (("Azure Speech key", key), ("Azure Speech region", region)) if not value]
    if missing:
        raise SystemExit(f"{args.env}: missing {', '.join(missing)}")
    if "\n" in key or "\r" in key or "\n" in region or "\r" in region:
        raise SystemExit("Azure settings contain a line break")

    try:
        with Board(args.port or pick_port()) as board:
            board.drain()
            board.write_line(f"tts.azure.region={region}")
            time.sleep(0.1)
            board.write_line(f"tts.azure.key={key}")
            time.sleep(0.1)
            status = board.status()
    except BoardError as exc:
        raise SystemExit(str(exc)) from exc

    if not status or not status.get("device", {}).get("tts", {}).get("configured"):
        raise SystemExit("board did not confirm Azure Speech configuration")
    print("Azure Speech credentials configured in device NVS")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
