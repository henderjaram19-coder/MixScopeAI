#!/bin/bash
# MixScope v2: niveles por elemento. Todo se procesa en tu Mac.
set -euo pipefail
[ "$(uname -m)" = "arm64" ] || { echo "Este script requiere un Mac con chip Apple (M1 o posterior)."; exit 1; }
export PATH="$HOME/.local/bin:$PATH"
command -v uv >/dev/null || curl -LsSf https://astral.sh/uv/install.sh | sh
SONG="${1:-$(osascript -e 'POSIX path of (choose file with prompt "Elige una canción")')}"
PY=$(mktemp -t mixscope).py
cat > "$PY" <<'PYEOF'
import csv, html, os, re, subprocess, sys, tempfile
import numpy as np, soundfile as sf, pyloudnorm as pyln, static_ffmpeg
from scipy.signal import resample_poly
from audio_separator.separator import Separator

static_ffmpeg.add_paths()
song = sys.argv[1]
name = os.path.splitext(os.path.basename(song))[0]
out = os.path.expanduser(f"~/Desktop/MixScope/{name}")
os.makedirs(out, exist_ok=True)
work = tempfile.mkdtemp()

# Decodificar y bajar 6 dB para que el separador no recorte ni normalice
raw = os.path.join(work, "raw.wav")
subprocess.run(["ffmpeg", "-v", "error", "-i", song, "-ac", "2", "-ar", "44100", "-c:a", "pcm_f32le", raw], check=True)
mix, sr = sf.read(raw, dtype="float32")
half = os.path.join(work, "mix.wav")
sf.write(half, mix * 0.5, sr, subtype="FLOAT")

sep = Separator(output_dir=work, output_format="WAV", normalization_threshold=1.0, amplification_threshold=0.0)
def separate(path, model):
    sep.load_model(model_filename=model)
    stems = {}
    for f in sep.separate(path):
        p = f if os.path.isabs(f) else os.path.join(work, f)
        stems[re.findall(r"_\(([^)]+)\)", os.path.basename(p))[-1].lower()] = p
    return stems

print("1/2 Separando instrumentos...")
main = separate(half, "htdemucs_6s.yaml")
print("2/2 Separando la batería...")
kit = separate(main["drums"], "MDX23C-DrumSep-aufr33-jarredou.ckpt")

def db(v):
    return 20 * np.log10(v) if v > 1e-10 else -200.0

def measure(x):
    peak = db(np.abs(x).max())
    if peak < -50:
        return None
    true = db(max(np.abs(x).max(), np.abs(resample_poly(x, 4, 1, axis=0)).max()))
    n = int(0.4 * sr)
    power = np.array([np.mean(x[i:i+n] ** 2) for i in range(0, len(x) - n + 1, n)])
    active = power[power > 1e-6]
    rms = db(np.sqrt(active.mean())) if len(active) else None
    lufs = pyln.Meter(sr).integrated_loudness(x)
    return peak, true, rms, lufs if np.isfinite(lufs) else None

items = [("MASTER (canción completa)", None), ("Kick", kit.get("kick")), ("Snare (puede incluir clap)", kit.get("snare")),
         ("Hi-Hats", kit.get("hh")), ("Toms", kit.get("toms")), ("Ride", kit.get("ride")), ("Crash", kit.get("crash")),
         ("Bajo / 808", main.get("bass")), ("Voces", main.get("vocals")), ("Guitarra", main.get("guitar")),
         ("Piano", main.get("piano")), ("Synths, melodías y efectos (juntos)", main.get("other"))]
results = []
for label, path in items:
    if label.startswith("MASTER"):
        x = mix
    elif path:
        x = sf.read(path, dtype="float32")[0] * 2.0
        sf.write(os.path.join(out, re.sub(r"[^\w]+", "_", label) + ".wav"), x, sr, subtype="FLOAT")
    else:
        continue
    results.append((label, measure(x)))

master = results[0][1]
kick = dict(results).get("Kick")
head = ["Elemento", "Peak dBFS", "True Peak dBTP", "RMS activo dBFS", "LUFS-I", "Peak vs Master", "Peak vs Kick"]
f = lambda v: "--" if v is None else f"{v:.1f}"
rows = []
for label, m in results:
    if m is None:
        rows.append([label, "no detectado"] + [""] * 5)
    else:
        rows.append([label] + [f(v) for v in m] + [f(m[0] - master[0]) if master else "--", f(m[0] - kick[0]) if kick else "--"])

with open(os.path.join(out, "niveles.csv"), "w", newline="", encoding="utf-8-sig") as fh:
    csv.writer(fh).writerows([head] + rows)
cells = lambda r, t: "<tr>" + "".join(f"<{t}>{html.escape(c)}</{t}>" for c in r) + "</tr>"
page = ("<meta charset=utf-8><style>body{background:#15171b;color:#eee;font-family:-apple-system;padding:30px}"
        "td,th{padding:8px 14px;border-bottom:1px solid #333;text-align:left}th{color:#39ff88}</style>"
        f"<h1>{html.escape(name)}</h1><table>{cells(head, 'th')}{''.join(cells(r, 'td') for r in rows)}</table>"
        "<p>El Master es medición directa. Los elementos son estimaciones de la separación por IA.</p>")
report = os.path.join(out, "niveles.html")
open(report, "w", encoding="utf-8").write(page)
subprocess.run(["open", report])
print("Listo:", out)
PYEOF
uv run --python 3.11 --with "audio-separator[cpu]" --with static-ffmpeg --with pyloudnorm python "$PY" "$SONG"
