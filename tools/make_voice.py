#!/usr/bin/env python3
"""
Pebble voice generator — makes all of Pebble's spoken phrases with the
macOS "Samantha" voice, pitched up to sound cute, and writes them into
src/voice_data.h for the sketch.

Run it again any time you change the phrases or the quotes list:
    python3 tools/make_voice.py

Needs only macOS (the `say` command) and Python 3 — nothing to install.
"""
import os, re, subprocess, tempfile, wave, struct, math

# ---------------- Voice settings ----------------
VOICE      = "Samantha"
RATE_WPM   = 105          # speaking speed before pitching (slow, so it ends up calm after pitching)
PITCH      = 1.4          # 1.0 = normal; higher = smaller / cuter (also a bit faster)
SRC_RATE   = 16000        # what `say` renders at
OUT_RATE   = 11025        # stored sample rate (played back at 22050 with 2x upsampling)

HERE   = os.path.dirname(os.path.abspath(__file__))
SKETCH = os.path.dirname(HERE)
MAIN   = os.path.join(SKETCH, "pebble.ino")
OUT    = os.path.join(SKETCH, "src", "voice_data.h")

# ---------------- Phrases ----------------
# (enum name, what Pebble says)
PHRASES = [
    ("V_HELLO",          "Hi, I'm Pebble!"),
    ("V_INTRO_TAP",      "Tap me to change my mood."),
    ("V_INTRO_HOLD",     "Hold me for a giggle!"),
    ("V_INTRO_WATER",    "I'll remind you to drink water."),
    ("V_INTRO_FRIENDS",  "Let's be friends!"),
    ("V_WATER",          "Time to drink some water!"),
    ("V_CUP_NUMBER",     "Yay! That's cup number"),
    ("V_GOOD_MORNING",   "Good morning!"),
    ("V_ONLINE",         "Yay! I'm online!"),
    ("V_SNOOZE",         "Okay, I'll remind you later."),
    ("V_FOCUS_START",    "Let's focus!"),
    ("V_FOCUS_DONE",     "Great job! Time for a break."),
    ("V_BREAK_OVER",     "Break's over!"),
    ("V_NEW_YEAR",       "Happy New Year!"),
    ("V_HALLOWEEN",      "Happy Halloween!"),
    ("V_EID",            "Eed Moobahrak!"),      # spelled the way it sounds
    ("V_BIRTHDAY",       "Happy birthday!"),
    ("V_ALARM",          "Time to wake up!"),
    ("V_HEADS",          "Heads!"),
    ("V_TAILS",          "Tails!"),
    ("V_ITS",            "It's"),
    ("V_DEGREES",        "degrees"),
    ("V_AND",            "and"),
    ("V_FEELS_LIKE",     "Feels like"),
    ("V_MINUS",          "minus"),
    ("V_AM",             "A M"),
    ("V_PM",             "P M"),
    ("V_OH",             "oh"),
    ("V_OCLOCK",         "o'clock"),
    # weather words (same order as the weather tab's labels)
    ("V_SUNNY",          "sunny"),
    ("V_CLEAR",          "clear"),
    ("V_PARTLY_SUNNY",   "partly sunny"),
    ("V_PARTLY_CLOUDY",  "partly cloudy"),
    ("V_CLOUDY",         "cloudy"),
    ("V_FOGGY",          "foggy"),
    ("V_DRIZZLY",        "drizzly"),
    ("V_RAINY",          "rainy"),
    ("V_SNOWY",          "snowy"),
    ("V_STORMY",         "stormy"),
]

NUMBER_WORDS = ["zero", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine",
                "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen", "sixteen",
                "seventeen", "eighteen", "nineteen"]
TENS_WORDS = ["twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"]

# How some quotes should be *spoken* (symbols / emoticons don't read well)
SPEECH_FIX = {
    ":)": "",
    "*pat my head*": "pat my head!",
    "You + coffee = unstoppable": "You plus coffee equals unstoppable!",
    "Rest your eyes: look far away": "Rest your eyes. Look far away.",
    "Breathe in... breathe out": "Breathe in. Breathe out.",
}


def quotes_from_sketch():
    """Reads the QUOTES list straight from the main tab, so the order always matches."""
    src = open(MAIN, encoding="utf-8").read()
    block = src[src.index("const Quote QUOTES[]"):]
    block = block[:block.index("};")]
    return re.findall(r'\{\s*"((?:[^"\\]|\\.)*)"\s*,\s*(?:true|false)\s*\}', block)


def speakable(text):
    for k, v in SPEECH_FIX.items():
        text = text.replace(k, v)
    return text.strip()


# ---------------- Audio processing ----------------

def render(text):
    """macOS `say` -> list of 16-bit samples at SRC_RATE."""
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as f:
        path = f.name
    subprocess.run(["say", "-v", VOICE, "-r", str(RATE_WPM), "--file-format=WAVE",
                    f"--data-format=LEI16@{SRC_RATE}", "-o", path, text], check=True)
    w = wave.open(path)
    raw = w.readframes(w.getnframes())
    w.close()
    os.unlink(path)
    return list(struct.unpack("<%dh" % (len(raw) // 2), raw))


def trim(s, thresh=500, keep=0.03):
    """Cut silence at both ends, keeping `keep` seconds of padding."""
    idx = [i for i, v in enumerate(s) if abs(v) > thresh]
    if not idx:
        return s
    pad = int(SRC_RATE * keep)
    return s[max(0, idx[0] - pad): idx[-1] + pad]


def resample(s, in_rate, out_rate):
    """Linear-interpolation resample. Treating SRC_RATE audio as SRC_RATE*PITCH
    before resampling is what raises the pitch."""
    n_out = int(len(s) * out_rate / in_rate)
    out = []
    step = in_rate / out_rate
    for i in range(n_out):
        x = i * step
        j = int(x)
        f = x - j
        a = s[j]
        b = s[j + 1] if j + 1 < len(s) else a
        out.append(a + (b - a) * f)
    return out


def normalize(s, peak=0.92):
    m = max(1.0, max(abs(v) for v in s))
    g = 32767 * peak / m
    return [max(-32767, min(32767, int(v * g))) for v in s]


def mulaw(sample):
    """16-bit linear -> 8-bit µ-law (G.711)."""
    BIAS, CLIP = 0x84, 32635
    sign = 0x80 if sample < 0 else 0
    if sample < 0:
        sample = -sample
    sample = min(sample, CLIP) + BIAS
    exp = 7
    mask = 0x4000
    while exp > 0 and not (sample & mask):
        exp -= 1
        mask >>= 1
    mant = (sample >> (exp + 3)) & 0x0F
    return (~(sign | (exp << 4) | mant)) & 0xFF


def make_clip(text):
    s = trim(render(text))
    s = resample(s, SRC_RATE * PITCH, OUT_RATE)
    s = normalize(s)
    return bytes(mulaw(v) for v in s)


# ---------------- Build ----------------

def main():
    quotes = quotes_from_sketch()
    clips = list(PHRASES)
    clips += [(f"V_NUM_{i}", w) for i, w in enumerate(NUMBER_WORDS)]
    clips += [(f"V_TENS_{(i + 2) * 10}", w) for i, w in enumerate(TENS_WORDS)]
    clips += [("V_HUNDRED", "one hundred")]
    clips += [(f"V_QUOTE_{i}", speakable(q)) for i, q in enumerate(quotes)]

    blob = bytearray()
    table = []
    for name, text in clips:
        data = make_clip(text)
        table.append((name, len(blob), len(data), text))
        blob += data
        print(f"  {name:<18} {len(data) / OUT_RATE:4.1f}s  {text}")

    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as f:
        f.write("// AUTO-GENERATED by tools/make_voice.py — do not edit by hand.\n")
        f.write(f"// Voice: {VOICE}, pitch x{PITCH}, {OUT_RATE} Hz, 8-bit mu-law. "
                f"{len(clips)} clips, {len(blob) / 1024:.0f} KB.\n")
        f.write("#pragma once\n#include <stdint.h>\n\n")
        f.write(f"#define VOICE_RATE {OUT_RATE}\n")
        f.write(f"#define VOICE_NUM_QUOTES {len(quotes)}\n\n")
        f.write("enum VoiceClip {\n")
        for name, _, _, text in table:
            f.write(f"  {name},  // {text[:60]}\n")
        f.write("  V_COUNT\n};\n\n")
        f.write("struct VoiceClipInfo { uint32_t offset, length; };\n")
        f.write("const VoiceClipInfo VOICE_CLIPS[V_COUNT] = {\n")
        for name, off, ln, _ in table:
            f.write(f"  {{{off}, {ln}}},  // {name}\n")
        f.write("};\n\n")
        f.write(f"const uint8_t VOICE_DATA[{len(blob)}] = {{\n")
        for i in range(0, len(blob), 32):
            f.write("  " + ",".join(str(b) for b in blob[i:i + 32]) + ",\n")
        f.write("};\n")

    print(f"\n{len(clips)} clips, {len(blob) / 1024:.0f} KB of audio -> {OUT}")
    print(f"Quotes read from the sketch: {len(quotes)}")


if __name__ == "__main__":
    main()
