#!/usr/bin/env python3
"""JADE speech service: German text -> WAV (44.1 kHz, 16 bit, mono) for the JADE Touch display.

GET /tts?text=...&voice=de-DE-TanjaNeural  -> audio/wav
GET /voices                                -> JSON list of allowed voices
Uses Microsoft Edge neural voices (edge-tts) and ffmpeg. Results are cached in memory.
"""
import asyncio, hashlib, io, json, subprocess, sys
from collections import OrderedDict
from http.server import ThreadingHTTPServer, BaseHTTPRequestHandler
from urllib.parse import urlparse, parse_qs

import edge_tts

PORT = 8765
VOICES = OrderedDict([
    ("de-DE-TanjaNeural", "Tanja (Deutschland)"),
    ("en-US-AvaMultilingualNeural", "Ava (mehrsprachig, warm)"),
    ("en-US-EmmaMultilingualNeural", "Emma (mehrsprachig, klar)"),
    ("de-AT-IngridNeural", "Ingrid (Österreich)"),
    ("de-CH-LeniNeural", "Leni (Schweiz)"),
    ("de-DE-ChristophNeural", "Christoph (männlich)"),
])
DEFAULT_VOICE = "de-DE-TanjaNeural"
MAX_TEXT = 2000
cache: "OrderedDict[str, bytes]" = OrderedDict()


def synth(text: str, voice: str, rate: str) -> bytes:
    key = hashlib.sha1(f"{voice}|{rate}|{text}".encode()).hexdigest()
    if key in cache:
        cache.move_to_end(key)
        return cache[key]

    async def run() -> bytes:
        buf = bytearray()
        async for chunk in edge_tts.Communicate(text, voice, rate=rate).stream():
            if chunk["type"] == "audio":
                buf += chunk["data"]
        return bytes(buf)

    mp3 = asyncio.run(run())
    wav = subprocess.run(
        ["ffmpeg", "-loglevel", "error", "-i", "pipe:0", "-ar", "44100", "-ac", "1", "-sample_fmt", "s16",
         "-af", "adelay=150,apad=pad_dur=0.3", "-f", "wav", "pipe:1"],
        input=mp3, capture_output=True, check=True).stdout
    cache[key] = wav
    while len(cache) > 40:
        cache.popitem(last=False)
    return wav


class Handler(BaseHTTPRequestHandler):
    def _send(self, code, ctype, body):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        u = urlparse(self.path)
        q = parse_qs(u.query)
        if u.path == "/voices":
            body = json.dumps([{"id": k, "name": v} for k, v in VOICES.items()], ensure_ascii=False).encode()
            return self._send(200, "application/json; charset=utf-8", body)
        if u.path != "/tts":
            return self._send(404, "text/plain", b"not found")
        text = (q.get("text") or [""])[0].strip()[:MAX_TEXT]
        voice = (q.get("voice") or [DEFAULT_VOICE])[0]
        if voice not in VOICES:
            voice = DEFAULT_VOICE
        try:
            rate = int((q.get("rate") or ["0"])[0])
        except ValueError:
            rate = 0
        rate = f"{max(-50, min(50, rate)):+d}%"
        if not text:
            return self._send(400, "text/plain", b"text missing")
        try:
            wav = synth(text, voice, rate)
        except Exception as e:  # network or ffmpeg problem
            print("TTS error:", e, file=sys.stderr, flush=True)
            return self._send(502, "text/plain", b"tts failed")
        self._send(200, "audio/wav", wav)

    def log_message(self, fmt, *args):
        print("%s %s" % (self.address_string(), fmt % args), flush=True)


if __name__ == "__main__":
    ThreadingHTTPServer(("0.0.0.0", PORT), Handler).serve_forever()
