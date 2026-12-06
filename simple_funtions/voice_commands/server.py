# The server transcribes audio with Faster-Whisper and looks for keywords like "weather".
# The device needs to be connected to a PC and to a wifi to load the server (both devices must be on the same WiFi network)
import traceback
import numpy as np

from flask import Flask, request, jsonify
from faster_whisper import WhisperModel

import io, wave, traceback
import numpy as np
from scipy.signal import resample_poly
from flask import Response

app = Flask(__name__)
model = WhisperModel("small", device="cpu", compute_type="int8")  # loaded ONCE

COMMANDS = {
    "weather":   ["weather", "temperature"],
    "music_on":  ["play music", "music on", "radio"],
    "music_off": ["stop", "pause", "music off"],
}

def find_command(text: str) -> str:
    t = text.lower()
    for name, words in COMMANDS.items():
        if any(w in t for w in words):
            return name
    return "none"


@app.post("/command")
def command():
    try:
        data = request.get_data()
        if data[:4] == b"RIFF":              # accept WAV files and raw audio
            data = data[44:]
        data = data[: len(data) // 2 * 2]
        print(f"Received {len(data)} bytes")
        audio = np.frombuffer(data, dtype=np.int16).astype(np.float32) / 32768.0

        segments, info = model.transcribe(
            audio, language="en", beam_size=1, vad_filter=True
        )
        text = " ".join(s.text for s in segments).strip()
        cmd = find_command(text)
        print(f"Heard: {text!r}  ->  {cmd}")
        return jsonify(text=text, command=cmd)
    except Exception:
        traceback.print_exc()
        return jsonify(text="", command="none")


app.run(host="0.0.0.0", port=5000)