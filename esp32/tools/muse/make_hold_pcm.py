#!/usr/bin/env python3
"""Generate the local waiting phrases as 16 kHz PCM. Does not print the key."""

import urllib.request
from pathlib import Path


WORKSPACE = Path(__file__).resolve().parents[4]
ENV = WORKSPACE / ".local" / "secrets" / "azure-speech.env"
OUT = Path(__file__).resolve().parents[2] / "components" / "muse" / "hold"

# Same rule as muse_speak.c: CJK uses Xiaoxiao, English-only uses Jenny.
PHRASES = [
    ("让我想一下。", "zh-CN", "zh-CN-XiaoxiaoNeural"),
    ("你稍等一下。", "zh-CN", "zh-CN-XiaoxiaoNeural"),
    ("嗯，我想想。", "zh-CN", "zh-CN-XiaoxiaoNeural"),
    ("好，我组织一下。", "zh-CN", "zh-CN-XiaoxiaoNeural"),
    ("等我一下。", "zh-CN", "zh-CN-XiaoxiaoNeural"),
    ("稍等，我马上说。", "zh-CN", "zh-CN-XiaoxiaoNeural"),
    ("One moment.", "en-US", "en-US-JennyNeural"),
    ("稍等，I'm on it.", "zh-CN", "zh-CN-XiaoxiaoNeural"),
]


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
        value = value.strip().strip("\"'")
        values[name.strip()] = value
    return values


def main() -> None:
    env = read_env(ENV)
    region = env.get("AZURE_SPEECH_REGION") or env.get("SPEECH_REGION")
    key = env.get("AZURE_SPEECH_KEY") or env.get("SPEECH_KEY")
    if not region or not key:
        raise SystemExit("Azure region or key is missing")
    OUT.mkdir(parents=True, exist_ok=True)
    url = f"https://{region}.tts.speech.microsoft.com/cognitiveservices/v1"
    for i, (text, lang, voice) in enumerate(PHRASES):
        safe = (text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
                .replace("'", "&apos;").replace('"', "&quot;"))
        body = (
            f"<speak version='1.0' xml:lang='{lang}'>"
            f"<voice name='{voice}'>{safe}</voice></speak>"
        ).encode()
        req = urllib.request.Request(url, data=body, method="POST")
        req.add_header("Ocp-Apim-Subscription-Key", key)
        req.add_header("Content-Type", "application/ssml+xml")
        req.add_header("X-Microsoft-OutputFormat", "raw-16khz-16bit-mono-pcm")
        req.add_header("User-Agent", "stackchan-muse")
        with urllib.request.urlopen(req, timeout=30) as resp:
            pcm = resp.read()
        if len(pcm) % 2:
            pcm = pcm[:-1]
        path = OUT / f"hold_{i:02d}.pcm"
        path.write_bytes(pcm)
        print(f"hold_{i:02d}.pcm {len(pcm)} bytes")


if __name__ == "__main__":
    main()
