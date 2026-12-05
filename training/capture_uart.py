#!/usr/bin/env python3
"""
Capture STM32F429_GyroLogger telemetry over USART1 (3.3V USB-to-TTL, 115200 8N1).

Saves:
  - CSV file (default: gyro_uart.csv)
  - Binary file in gyro_sample_t format '<hhhxx3fI' (default: gyro_data.bin),
    directly compatible with analyze_gyro.py.

Usage:
  python capture_uart.py                    # auto-detect USB-to-TTL COM port
  python capture_uart.py --port COM5 -c     # recalibrate + capture 1000 samples
  python capture_uart.py -r --strict        # restart capture + enforce protocol gate
  python capture_uart.py -d                 # dump current RAM buffer
"""

import argparse
import re
import struct
import sys
import time
from pathlib import Path

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    print("Missing dependency 'pyserial'. Install it with:\n  pip install pyserial")
    sys.exit(1)

SCRIPT_DIR = Path(__file__).resolve().parent
DATA_DIR = SCRIPT_DIR / "data"
SAMPLE_FMT = "<hhhxx3fI"  # matches gyro_sample_t (24 bytes)
USB_TTL_KEYWORDS = ("ch340", "cp210", "ftdi", "pl2303", "usb serial", "usb-serial", "uart", "stlink")
DONE_RE = re.compile(r"#\s*DONE:\s*samples=(\d+),\s*no_sample_errors=(\d+)")


def detect_port() -> str:
    ports = list(list_ports.comports())
    if not ports:
        raise RuntimeError("No serial COM ports found. Plug in your 3.3V USB-to-TTL adapter.")

    candidates = []
    for p in ports:
        desc = f"{p.description} {p.manufacturer or ''}".lower()
        if any(k in desc for k in USB_TTL_KEYWORDS):
            candidates.append(p)

    if len(candidates) == 1:
        print(f"Auto-selected {candidates[0].device} ({candidates[0].description})")
        return candidates[0].device

    print("Available COM ports:")
    for p in ports:
        print(f"  {p.device}: {p.description}")
    raise RuntimeError("Could not uniquely auto-detect USB-to-TTL port. Re-run with --port COMx.")


def main() -> int:
    parser = argparse.ArgumentParser(description="Capture GyroLogger UART CSV into CSV + gyro_data.bin")
    parser.add_argument("--port", help="Serial port (e.g. COM5). Auto-detected if omitted.")
    parser.add_argument("--baud", type=int, default=115200, help="Baud rate (default: 115200)")
    parser.add_argument("--csv", type=Path, default=DATA_DIR / "gyro_uart.csv", help="Output CSV path")
    parser.add_argument("--bin", dest="bin_path", type=Path, default=DATA_DIR / "gyro_data.bin",
                        help="Output binary path for analyze_gyro.py")
    parser.add_argument("-r", "--restart", action="store_true",
                        help="Send 'r' command to restart a fresh 1000-sample capture")
    parser.add_argument("-c", "--calibrate", action="store_true",
                        help="Send 'c' command to run 200-sample stationary bias calibration then capture")
    parser.add_argument("-d", "--dump", action="store_true",
                        help="Send 'd' command to dump the board's current RAM buffer")
    parser.add_argument("--toggle-lpf", action="store_true",
                        help="Send 'f' command before capture to toggle first-order low-pass filter")
    parser.add_argument("--idle-timeout", type=float, default=6.0,
                        help="Abort if no UART bytes arrive for this many seconds (default: 6.0, 0=disable)")
    parser.add_argument("--expect-samples", type=int, default=1000,
                        help="Expected sample count in --strict mode (default: 1000)")
    parser.add_argument("--strict", action="store_true",
                        help="Return non-zero exit code if protocol/count/calibration checks fail")
    parser.add_argument("--quiet", action="store_true", help="Do not echo every sample line")
    args = parser.parse_args()

    try:
        port = args.port or detect_port()
    except RuntimeError as exc:
        print(f"[ERROR] {exc}")
        return 1

    samples = []
    rx_bytes_total = 0
    saw_done = False
    saw_cal_ok = False
    saw_cal_fallback = False
    done_errors = 0
    timed_out = False

    args.csv.parent.mkdir(parents=True, exist_ok=True)
    args.bin_path.parent.mkdir(parents=True, exist_ok=True)

    print(f"Opening {port} @ {args.baud} 8N1 (idle timeout={args.idle_timeout:.1f}s, Ctrl+C to stop)...")
    with serial.Serial(port, args.baud, timeout=0.5) as ser, args.csv.open("w", encoding="utf-8", newline="\n") as csv_f:
        csv_f.write("idx,timestamp_ms,raw_x,raw_y,raw_z,dps_x,dps_y,dps_z\n")
        ser.reset_input_buffer()

        if args.toggle_lpf:
            time.sleep(0.1)
            ser.write(b"f")
            print("Sent 'f' (toggle LPF)")
            time.sleep(0.05)

        if args.calibrate:
            time.sleep(0.1)
            ser.write(b"c")
            print("Sent 'c' (recalibrate + restart capture)")
        elif args.restart:
            time.sleep(0.1)
            ser.write(b"r")
            print("Sent 'r' (restart capture)")
        elif args.dump:
            time.sleep(0.1)
            ser.write(b"d")
            print("Sent 'd' (dump RAM buffer)")

        last_rx_time = time.monotonic()

        try:
            while True:
                raw_line = ser.readline()
                if not raw_line:
                    if args.idle_timeout > 0 and (time.monotonic() - last_rx_time) >= args.idle_timeout:
                        timed_out = True
                        print(f"[ERROR] UART idle timeout ({args.idle_timeout:.1f}s, total rx={rx_bytes_total} bytes).")
                        break
                    continue

                rx_bytes_total += len(raw_line)
                last_rx_time = time.monotonic()
                line = raw_line.decode("utf-8", errors="replace").strip()
                if not line:
                    continue

                if line.startswith("#") or line.startswith("idx,"):
                    print(line)
                    if line.startswith("# CAL_OK:"):
                        saw_cal_ok = True
                    elif line.startswith("# CAL_FALLBACK:"):
                        saw_cal_fallback = True
                    elif line.startswith("# RESTART") or line.startswith("# DUMP_BEGIN"):
                        samples.clear()
                        csv_f.seek(0)
                        csv_f.truncate()
                        csv_f.write("idx,timestamp_ms,raw_x,raw_y,raw_z,dps_x,dps_y,dps_z\n")
                    elif line.startswith("# DONE:") or line.startswith("# DUMP_END"):
                        m = DONE_RE.match(line)
                        if m:
                            done_errors = int(m.group(2))
                        saw_done = True
                        break
                    continue

                parts = line.split(",")
                if len(parts) != 8:
                    print(f"[skip] {line}")
                    continue

                try:
                    idx = int(parts[0])
                    ts_ms = int(parts[1])
                    rx, ry, rz = int(parts[2]), int(parts[3]), int(parts[4])
                    dx, dy, dz = float(parts[5]), float(parts[6]), float(parts[7])
                except ValueError:
                    print(f"[parse error] {line}")
                    continue

                csv_f.write(f"{line}\n")
                samples.append((rx, ry, rz, dx, dy, dz, ts_ms))
                if not args.quiet and (idx % 50 == 0 or idx < 5):
                    print(line)
        except KeyboardInterrupt:
            print("\nStopped by user.")

    if samples:
        with args.bin_path.open("wb") as bin_f:
            for rx, ry, rz, dx, dy, dz, ts_ms in samples:
                bin_f.write(struct.pack(SAMPLE_FMT, rx, ry, rz, dx, dy, dz, ts_ms))
        print(f"Saved {len(samples)} samples to {args.csv} and {args.bin_path} ({len(samples) * 24} bytes).")
    else:
        print("No valid samples captured.")

    # Protocol / strict checks
    failures = []
    if timed_out:
        failures.append(f"UART idle timeout (rx_bytes={rx_bytes_total})")
    if args.strict:
        if not saw_done:
            failures.append("Did not receive completion marker (# DONE / # DUMP_END)")
        if done_errors != 0:
            failures.append(f"Board reported no_sample_errors={done_errors}")
        if args.calibrate and not saw_cal_ok:
            failures.append("Calibration did not report # CAL_OK" + (" (saw CAL_FALLBACK)" if saw_cal_fallback else ""))
        if args.expect_samples > 0 and len(samples) != args.expect_samples:
            failures.append(f"Expected {args.expect_samples} samples, got {len(samples)}")

    if failures:
        print("[CAPTURE GATE FAILED]")
        for f in failures:
            print(f"  - {f}")
        return 1

    if args.strict:
        print(f"[CAPTURE GATE PASSED] samples={len(samples)}, errors={done_errors}, cal_ok={saw_cal_ok}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
