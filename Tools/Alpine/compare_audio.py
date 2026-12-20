"""Align measured Unreal float mix and reference video events into A/B WAVs."""
import argparse
import csv
from datetime import datetime
import json
from pathlib import Path
import re
import subprocess
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
PARIS = ROOT / json.loads((ROOT / "Config/Stelvio-Referenz.json").read_text(encoding="utf-8-sig"))["video"]
POV = ROOT / "Saved/StelvioPOV/Video/LIesrvXHvkY.mkv"
PAIRS = [
    ("paris_16_ue_F2834", PARIS, 16.16, 2834),
    ("paris_57_ue_F7235", PARIS, 57., 7235),
    ("paris_74_8_ue_F11098", PARIS, 74.8, 11098),
    ("ravelli_pov_125_5_ue_F7658", POV, 125.5, 7658),
]


def read_recording(mix, log):
    text = log.read_text(encoding="utf-8", errors="replace")
    meta = re.search(r"SKI_MIX frames (\d+) channels (\d+) rate (\d+)", text)
    if not meta:
        raise ValueError("No completed Unreal audio recording")
    samples, channels, rate = map(int, meta.groups())
    raw = np.fromfile(mix, dtype="<f4")
    if len(raw) != samples or not np.isfinite(raw).all() or not raw.any():
        raise ValueError("Missing or invalid PCM data")
    offline = 'render mode: NonRealtime' in text
    events = []
    counter = 0
    previous = None
    for line in text.splitlines():
        m = re.search(r"^\[([\d.:-]+)\]\[\s*(\d+)\].*SKI_AUDIO (\d+) speed ([\d.]+).* air (\d+) remaining ([-\d.]+)", line)
        if m:
            stamp = datetime.strptime(m[1], "%Y.%m.%d-%H.%M.%S:%f")
            if not events:
                start = stamp
            if previous is not None:
                counter += (int(m[2])-previous) % 1000
            previous = int(m[2])
            events.append((int(m[3]),counter if offline else (stamp-start).total_seconds(),
                           float(m[4]),int(m[5]),float(m[6])))
    if offline and events:
        # The offline mixer advances with engine updates. Unwrap the log's
        # three-digit frame index and check its rate against the actual PCM.
        end = int(re.search(r"\[\s*(\d+)\].*SKI_MIX frames", text)[1])
        updates = counter + (end-previous) % 1000
        fps = updates*rate/(samples/channels)
        if abs(fps-30)>.05:
            raise ValueError(f"Expected a 30 Hz offline capture, got {fps:.3f}")
        events = [(tick, frame/30, speed, air, rem) for tick,frame,speed,air,rem in events]
    if not events or events[0][0] != 0 or any(a[0]>=b[0] for a,b in zip(events,events[1:])):
        raise ValueError("Expected one continuous replay with SKI_AUDIO telemetry")
    return raw.reshape(-1,channels), rate, events


def rms_db(x):
    rms = float(np.sqrt(np.mean(x*x)))
    if rms < 1e-7:
        raise ValueError("Silent A/B segment")
    return round(float(20*np.log10(rms)), 2)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mix", type=Path, required=True)
    parser.add_argument("--log", type=Path, required=True)
    parser.add_argument("--out", type=Path, default=ROOT/"Docs/VisualAudit/StelvioWald/Ton")
    args = parser.parse_args()
    mix, rate, events = read_recording(args.mix, args.log)
    channels = mix.shape[1]
    args.out.mkdir(parents=True, exist_ok=True)
    rows = []
    for name, video, sec, frame in PAIRS:
        # Use the measured mixer timeline, including the countdown.
        # Each edited video has its own independent reference time.
        lo, hi = next((a,b) for a,b in zip(events,events[1:]) if a[0]<=frame<=b[0])
        if hi[0]-lo[0]>100:
            raise ValueError("Too few telemetry samples")
        ts = lo[1]+(hi[1]-lo[1])*(frame-lo[0])/(hi[0]-lo[0])
        center = round(ts*rate)
        game = mix[center-2*rate:center+2*rate]
        pcm = subprocess.check_output(["ffmpeg","-v","error","-ss",str(sec-2),"-i",str(video),
            "-t","4","-vn","-ac",str(channels),"-ar",str(rate),"-f","f32le","pipe:1"])
        orig = np.frombuffer(pcm, dtype="<f4").reshape(-1, channels)
        if min(len(orig), len(game)) < 3.98*rate:
            raise ValueError(f"{name} incomplete segment")
        n = min(len(orig),len(game))
        game, orig = game[:n], orig[:n]
        a, b = rms_db(game), rms_db(orig)
        silence = np.zeros((round(.4*rate), channels), np.float32)
        joined = np.concatenate([game, silence, orig])
        q = (joined*(.92/np.max(np.abs(joined)))*32767).astype("<i2")
        with wave.open(str(args.out/(name+"_AB.wav")), "wb") as w:
            w.setnchannels(channels)
            w.setsampwidth(2)
            w.setframerate(rate)
            w.writeframes(q.tobytes())
        tick, _, speed, air, rem = min((lo,hi), key=lambda row: abs(row[0]-frame))
        rows.append([name,video.name,sec,frame,tick,round(ts,3),speed,air,rem,a,b])
        print(name,rows[-1][3:])
    with (args.out/"measurements.csv").open("w",newline="",encoding="utf-8") as f:
        writer=csv.writer(f)
        writer.writerow(["pair","reference_file","video_s","ue_frame","nearest_tick","mix_s",
                         "speed_normalized","airborne","remaining_m","game_rms_dbfs","reference_rms_dbfs"])
        writer.writerows(rows)


if __name__=="__main__":
    main()
