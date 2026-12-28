import argparse
import math
import os
import struct
import threading
import time

import cv2
import numpy as np
import serial
import serial.tools.list_ports

HERE = os.path.dirname(os.path.abspath(__file__))
FRAMES_PATH = os.path.join(HERE, "water_frames.npz")
SAMPLES_DIR = os.path.join(HERE, "calibration_samples")

MAGIC = b"\xAA\x55\xAA\x55"
MAX_FRAME_BYTES = 300_000

IMG_W, IMG_H = 64, 48
MAX_STORED = 300
K_NEAREST = 3
MIN_FRAMES = 20

INTRO_BASE_SEC = 3
INTRO_DRINK_SEC = 5
RESULT_SEC = 3


def list_ports():
    for p in serial.tools.list_ports.comports():
        print(f"  {p.device}  -  {p.description}")


def read_exact(ser, n):
    buf = bytearray()
    while len(buf) < n:
        chunk = ser.read(n - len(buf))
        if not chunk:
            return None
        buf += chunk
    return bytes(buf)


def read_frame(ser):
    window = bytearray()
    while True:
        b = ser.read(1)
        if not b:
            return None
        window += b
        if len(window) > 4:
            del window[0]
        if bytes(window) != MAGIC:
            continue

        header = read_exact(ser, 4)
        if header is None:
            return None
        (length,) = struct.unpack("<I", header)
        if length == 0 or length > MAX_FRAME_BYTES:
            window.clear()
            continue

        payload = read_exact(ser, length)
        if payload is None:
            return None
        if payload[:2] != b"\xFF\xD8" or payload[-2:] != b"\xFF\xD9":
            window.clear()
            continue
        return payload


class LatestFrame:

    def __init__(self, ser):
        self.ser = ser
        self.jpeg = None
        self.seq = 0
        self.lock = threading.Lock()
        self.running = True
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self):
        while self.running:
            try:
                j = read_frame(self.ser)
            except serial.SerialException:
                break
            if j is None:
                continue
            with self.lock:
                self.jpeg = j
                self.seq += 1

    def get(self, last_seq):
        with self.lock:
            if self.seq == last_seq:
                return None, last_seq
            return self.jpeg, self.seq


def make_thumb(frame):
    t = cv2.resize(frame, (IMG_W, IMG_H), interpolation=cv2.INTER_AREA)
    t = cv2.GaussianBlur(t, (3, 3), 0).astype(np.float32)
    t -= t.mean()
    t /= max(float(t.std()), 1e-3)
    return t.ravel()


def pdist(A, B):
    a2 = (A ** 2).sum(1)[:, None]
    b2 = (B ** 2).sum(1)[None, :]
    return np.sqrt(np.maximum(a2 + b2 - 2.0 * A @ B.T, 0.0))


def subsample(arr, n):
    if len(arr) <= n:
        return arr
    return arr[np.linspace(0, len(arr) - 1, n).astype(int)]


def knn_dist(t, bank, k=K_NEAREST):
    d = pdist(t[None, :], bank)[0]
    k = min(k, len(d))
    return float(np.partition(d, k - 1)[:k].mean())


def match_score(t, pos, neg, sharp):
    dp = knn_dist(t, pos)
    dn = knn_dist(t, neg)
    r = dn / (dp + dn + 1e-6)
    return float(min(max((r - 0.5) * sharp + 0.5, 0.0), 1.0)), dp, dn


def build_bank(drink_thumbs, base_thumbs, keep):
    P = np.array(drink_thumbs, dtype=np.float32)
    N = np.array(base_thumbs, dtype=np.float32)
    dn_i = pdist(P, N).min(1)
    cut = np.quantile(dn_i, 1.0 - keep)
    kept = P[dn_i >= cut]
    if len(kept) < 15:
        kept = P
    return subsample(kept, MAX_STORED), subsample(N, MAX_STORED), len(P), len(kept)


def save_frames(pos, neg):
    np.savez_compressed(FRAMES_PATH, pos=pos, neg=neg)


def load_frames():
    if not os.path.exists(FRAMES_PATH):
        return None
    try:
        z = np.load(FRAMES_PATH)
        pos, neg = z["pos"].astype(np.float32), z["neg"].astype(np.float32)
        if pos.shape[1] != IMG_W * IMG_H * 3 or len(pos) < 5 or len(neg) < 5:
            return None
        return pos, neg
    except Exception:
        return None


def banner(frame, lines, color=(0, 255, 255)):
    h, w = frame.shape[:2]
    band_h = 38 * len(lines) + 14
    y0 = max(h // 2 - band_h // 2, 0)
    overlay = frame.copy()
    cv2.rectangle(overlay, (0, y0), (w, y0 + band_h), (0, 0, 0), -1)
    cv2.addWeighted(overlay, 0.6, frame, 0.4, 0, frame)
    for i, (text, scale) in enumerate(lines):
        (tw, _), _ = cv2.getTextSize(text, cv2.FONT_HERSHEY_SIMPLEX, scale, 2)
        cv2.putText(frame, text, (max((w - tw) // 2, 4), y0 + 36 * (i + 1)),
                    cv2.FONT_HERSHEY_SIMPLEX, scale, color, 2)


def fmt_elapsed(sec):
    sec = int(sec)
    if sec < 60:
        return f"{sec}s"
    m, s = divmod(sec, 60)
    if m < 60:
        return f"{m}m {s:02d}s"
    return f"{m // 60}h {m % 60:02d}m"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", help="serial port of the XIAO (e.g. COM6)")
    ap.add_argument("--flip", action="store_true", help="mirror image horizontally")
    ap.add_argument("--rotate", type=int, choices=[0, 90, 180, 270], default=0)
    ap.add_argument("--recalibrate", action="store_true",
                    help="ignore saved frames and calibrate again")
    ap.add_argument("--baseline-sec", type=float, default=6.0,
                    help="seconds of 'normal behaviour' recording")
    ap.add_argument("--capture-sec", type=float, default=8.0,
                    help="max seconds of drinking recording (SPACE ends it early)")
    ap.add_argument("--keep", type=float, default=0.7,
                    help="fraction of drinking frames to keep (drops the ones that look like normal)")
    ap.add_argument("--sharp", type=float, default=4.0,
                    help="how sharply the match score separates drinking from not")
    ap.add_argument("--on", type=float, default=0.6, help="smoothed score to start a sip")
    ap.add_argument("--off", type=float, default=0.35, help="smoothed score to end a sip")
    ap.add_argument("--hold", type=float, default=0.5,
                    help="seconds the score must stay high to count a sip")
    ap.add_argument("--tau", type=float, default=0.35, help="smoothing time constant (s)")
    ap.add_argument("--no-send", action="store_true",
                    help="don't send sip events back to the HydraPad over USB")
    ap.add_argument("--no-samples", action="store_true",
                    help="don't save example JPEGs of your calibration")
    ap.add_argument("--remind-min", type=float, default=30.0,
                    help="minutes without a drink before the reminder banner shows")
    args = ap.parse_args()

    if not args.port:
        print("No --port given. Available ports:")
        list_ports()
        return

    ser = serial.Serial(args.port, 115200, timeout=1.0)
    ser.reset_input_buffer()
    grabber = LatestFrame(ser)

    rotations = {90: cv2.ROTATE_90_CLOCKWISE, 180: cv2.ROTATE_180,
                 270: cv2.ROTATE_90_COUNTERCLOCKWISE}

    bank = None if args.recalibrate else load_frames()
    if bank:
        print(f"Loaded saved frames ({len(bank[0])} drinking / {len(bank[1])} normal). "
              "Press c in the window to recalibrate.")
    phase = "detect" if bank else "intro_base"
    phase_t = time.time()
    base_thumbs, drink_thumbs = [], []
    saved_jpgs, last_save = 0, 0.0
    result_msg, result_ok = "", False
    finish_now = False

    seq = 0
    fps, last_t = 0.0, time.time()
    start = time.time()
    ema, above_since = 0.0, None
    drinking = False
    sips = 0
    last_drink = None

    def goto(name):
        nonlocal phase, phase_t
        phase, phase_t = name, time.time()

    print("Waiting for frames... (q quit, r reset sips, c recalibrate)")

    try:
        while True:
            jpeg, seq = grabber.get(seq)
            if jpeg is None:
                if cv2.waitKey(2) & 0xFF == ord("q"):
                    break
                continue

            frame = cv2.imdecode(np.frombuffer(jpeg, np.uint8), cv2.IMREAD_COLOR)
            if frame is None:
                continue
            if args.rotate:
                frame = cv2.rotate(frame, rotations[args.rotate])
            if args.flip:
                frame = cv2.flip(frame, 1)

            h, w = frame.shape[:2]
            now = time.time()
            dt = max(now - last_t, 1e-3)
            elapsed = now - phase_t
            thumb = make_thumb(frame)
            clean = frame.copy() if phase == "capture" else None

            if phase == "intro_base":
                left = max(math.ceil(INTRO_BASE_SEC - elapsed), 0)
                banner(frame, [("Step 1 of 2: act normal", 0.8),
                               ("talk, move around - DON'T drink", 0.6),
                               (f"Starting in {left}", 0.8)])
                if elapsed >= INTRO_BASE_SEC:
                    base_thumbs.clear()
                    drink_thumbs.clear()
                    saved_jpgs, last_save = 0, 0.0
                    goto("baseline")

            elif phase == "baseline":
                base_thumbs.append(thumb)
                left = max(math.ceil(args.baseline_sec - elapsed), 0)
                banner(frame, [("RECORDING NORMAL BEHAVIOUR", 0.75),
                               (f"{left}s  (no drinking)", 0.7)], (255, 255, 0))
                if elapsed >= args.baseline_sec:
                    goto("intro_drink")

            elif phase == "intro_drink":
                left = max(math.ceil(INTRO_DRINK_SEC - elapsed), 0)
                banner(frame, [("Step 2 of 2: get your bottle", 0.8),
                               ("you'll drink in front of the camera", 0.6),
                               (f"Starting in {left}", 0.8)])
                if elapsed >= INTRO_DRINK_SEC:
                    goto("capture")

            elif phase == "capture":
                drink_thumbs.append(thumb)
                if not args.no_samples and saved_jpgs < 12 and now - last_save >= 0.6:
                    os.makedirs(SAMPLES_DIR, exist_ok=True)
                    cv2.imwrite(os.path.join(SAMPLES_DIR, f"drink_{saved_jpgs:02d}.jpg"), clean)
                    saved_jpgs += 1
                    last_save = now
                left = max(math.ceil(args.capture_sec - elapsed), 0)
                banner(frame, [("CALIBRATING - DRINK NOW", 0.85),
                               (f"2-3 sips is enough   {left}s", 0.7),
                               ("press SPACE when done", 0.55)], (0, 0, 255))
                if elapsed >= args.capture_sec or finish_now:
                    finish_now = False
                    if len(drink_thumbs) < MIN_FRAMES or len(base_thumbs) < MIN_FRAMES:
                        result_ok = False
                        result_msg = (f"Too few frames ({len(drink_thumbs)} drink / "
                                      f"{len(base_thumbs)} normal)")
                        print("Calibration failed:", result_msg)
                    else:
                        pos, neg, total, kept = build_bank(drink_thumbs, base_thumbs, args.keep)
                        save_frames(pos, neg)
                        bank = (pos, neg)
                        result_ok = True
                        result_msg = f"kept {kept} of {total} drinking frames, {len(neg)} normal"
                        print("Calibration done:", result_msg)
                    goto("result")

            elif phase == "result":
                if result_ok:
                    banner(frame, [("CALIBRATION DONE", 0.9), (result_msg, 0.5)], (0, 255, 0))
                    if elapsed >= RESULT_SEC:
                        sips, last_drink, start = 0, None, time.time()
                        ema, above_since, drinking = 0.0, None, False
                        goto("detect")
                else:
                    banner(frame, [("CALIBRATION FAILED", 0.9), (result_msg, 0.5),
                                   ("press c to try again", 0.6)], (0, 0, 255))

            else:
                p, dp, dn = match_score(thumb, bank[0], bank[1], args.sharp)
                a = math.exp(-dt / args.tau)
                ema = a * ema + (1 - a) * p

                if not drinking:
                    if ema >= args.on:
                        above_since = above_since or now
                        if now - above_since >= args.hold:
                            drinking = True
                            sips += 1
                            if not args.no_send:
                                try:
                                    ser.write(b"S")
                                except serial.SerialException:
                                    pass
                    else:
                        above_since = None
                else:
                    last_drink = now
                    if ema < args.off:
                        drinking = False
                        above_since = None

                ref = last_drink if last_drink is not None else start
                since = now - ref
                status = "DRINKING" if drinking else "idle"
                status_color = (0, 255, 0) if drinking else (255, 255, 255)
                last_txt = "never" if last_drink is None else fmt_elapsed(now - last_drink) + " ago"

                cv2.putText(frame, status, (10, 25), cv2.FONT_HERSHEY_SIMPLEX, 0.8, status_color, 2)
                cv2.putText(frame, f"Sips: {sips}", (10, 52), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 255, 255), 2)
                cv2.putText(frame, f"Last drink: {last_txt}", (10, 76), cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 255, 255), 2)
                cv2.putText(frame, f"match:{p:.2f} smooth:{ema:.2f}  (d:{dp:.0f} n:{dn:.0f})", (10, 100),
                            cv2.FONT_HERSHEY_SIMPLEX, 0.5, (255, 200, 0), 1)
                cv2.rectangle(frame, (10, 108), (10 + int(100 * min(ema, 1.0)), 114),
                              (0, 255, 0) if ema >= args.on else (0, 200, 255), -1)

                if since > args.remind_min * 60:
                    cv2.rectangle(frame, (0, h - 40), (w, h), (0, 0, 255), -1)
                    cv2.putText(frame, "DRINK SOME WATER!", (10, h - 12),
                                cv2.FONT_HERSHEY_SIMPLEX, 0.8, (255, 255, 255), 2)

            fps = 0.9 * fps + 0.1 * (1.0 / dt)
            last_t = now
            cv2.putText(frame, f"{fps:.0f} FPS", (w - 90, 25),
                        cv2.FONT_HERSHEY_SIMPLEX, 0.6, (0, 255, 255), 2)

            cv2.imshow("Water drinking detector", frame)
            key = cv2.waitKey(1) & 0xFF
            if key == ord("q"):
                break
            elif key == ord("c"):
                goto("intro_base")
            elif key == ord(" ") and phase == "capture":
                finish_now = True
            elif key == ord("r") and phase == "detect":
                sips, last_drink, start = 0, None, time.time()
                ema, above_since, drinking = 0.0, None, False
    finally:
        grabber.running = False
        ser.close()
        cv2.destroyAllWindows()


if __name__ == "__main__":
    main()
