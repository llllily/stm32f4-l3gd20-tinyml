import argparse
import struct
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

BASE_DIR = Path(__file__).resolve().parent
DATA_DIR = BASE_DIR / "data"
SAMPLE_SIZE = 24
FMT = "<hhhxx3fI"


def main() -> int:
    parser = argparse.ArgumentParser(description="Analyze GyroLogger binary data and optionally enforce QA gates")
    parser.add_argument("--bin", dest="bin_path", type=Path, default=DATA_DIR / "gyro_data.bin")
    parser.add_argument("--png", dest="out_png", type=Path, default=DATA_DIR / "gyro_analysis.png")
    parser.add_argument("--summary", dest="summary_path", type=Path, default=DATA_DIR / "gyro_analysis_summary.txt")
    parser.add_argument("--check", action="store_true", help="Enforce automated timing/integrity QA gates")
    parser.add_argument("--stationary", action="store_true",
                        help="With --check, also enforce stationary bias and noise thresholds")
    parser.add_argument("--expect-samples", type=int, default=1000)
    parser.add_argument("--target-interval", type=int, default=11)
    parser.add_argument("--interval-tol", type=int, default=1)
    parser.add_argument("--max-bias", type=float, default=0.20, help="Max |bias| (deg/s) for --stationary")
    parser.add_argument("--max-std", type=float, default=0.15, help="Max static std (deg/s) for --stationary")
    args = parser.parse_args()

    print("struct.calcsize('<hhhxx3fI') =", struct.calcsize(FMT))

    data = args.bin_path.read_bytes()
    file_size = len(data)
    print(f"File size: {file_size} bytes")
    print(f"Sample size: {SAMPLE_SIZE} bytes (incl. 2 bytes padding)")

    remainder = file_size % SAMPLE_SIZE
    if remainder != 0:
        print(f"[WARNING] File size is not a multiple of sample size! Remainder = {remainder}")
        n_samples = file_size // SAMPLE_SIZE
        data = data[:n_samples * SAMPLE_SIZE]
    else:
        n_samples = file_size // SAMPLE_SIZE

    print(f"Number of samples: {n_samples}")
    if n_samples < 2:
        print("[ERROR] Not enough samples to analyze.")
        return 1

    raw_x = np.zeros(n_samples, dtype=np.int16)
    raw_y = np.zeros(n_samples, dtype=np.int16)
    raw_z = np.zeros(n_samples, dtype=np.int16)
    dps_x = np.zeros(n_samples, dtype=np.float32)
    dps_y = np.zeros(n_samples, dtype=np.float32)
    dps_z = np.zeros(n_samples, dtype=np.float32)
    ts_ms = np.zeros(n_samples, dtype=np.uint32)

    for i in range(n_samples):
        chunk = data[i * SAMPLE_SIZE:(i + 1) * SAMPLE_SIZE]
        rx, ry, rz, dx, dy, dz, ts = struct.unpack(FMT, chunk)
        raw_x[i], raw_y[i], raw_z[i] = rx, ry, rz
        dps_x[i], dps_y[i], dps_z[i] = dx, dy, dz
        ts_ms[i] = ts

    print("\n========== Raw data statistics (counts) ==========")
    for name, arr in [("X", raw_x), ("Y", raw_y), ("Z", raw_z)]:
        print(f"--- {name} (raw counts) ---")
        print(f"  Mean  = {np.mean(arr):.3f}")
        print(f"  Min   = {np.min(arr)}")
        print(f"  Max   = {np.max(arr)}")
        print(f"  Std   = {np.std(arr, ddof=1):.3f}")

    print("\n========== Angular rate (deg/s) bias and static noise ==========")
    axis_stats = {}
    for name, arr in [("X", dps_x), ("Y", dps_y), ("Z", dps_z)]:
        bias = float(np.mean(arr))
        noise = float(np.std(arr, ddof=1))
        axis_stats[name] = (bias, noise)
        print(f"  Axis {name}: Bias (Mean) = {bias:.4f} deg/s, Noise (Std) = {noise:.4f} deg/s")

    print("\n========== Timestamp analysis ==========")
    ts_diff = np.diff(ts_ms.astype(np.int64))
    print(f"  First timestamp: {ts_ms[0]} ms")
    print(f"  Last timestamp:  {ts_ms[-1]} ms")
    print(f"  Total span:      {ts_ms[-1] - ts_ms[0]} ms")
    print(f"  Interval stats (ms): Mean={np.mean(ts_diff):.3f}, Min={np.min(ts_diff)}, Max={np.max(ts_diff)}")

    unique_intervals, counts = np.unique(ts_diff, return_counts=True)
    print(f"  Interval distribution: {dict(zip(unique_intervals.tolist(), counts.tolist()))}")

    fs = (1000.0 / np.mean(ts_diff)) if np.mean(ts_diff) > 0 else 0.0
    print(f"  Actual sampling rate ≈ {fs:.2f} Hz")

    median_interval = float(np.median(ts_diff))
    drop_idx = np.where(ts_diff > median_interval * 1.5)[0]
    print(f"  Median interval: {median_interval} ms")
    print(f"  Suspected dropped samples: {len(drop_idx)} (indices: {drop_idx[:10].tolist()}{'...' if len(drop_idx) > 10 else ''})")

    # ====== Visualization ======
    time_s = (ts_ms - ts_ms[0]) / 1000.0
    fig, axes = plt.subplots(3, 1, figsize=(12, 8), sharex=True)
    axes[0].plot(time_s, dps_x, label="X", color="tab:red")
    axes[0].set_ylabel("Angular rate X (deg/s)")
    axes[0].grid(True, alpha=0.3)
    axes[0].legend(loc="upper right")

    axes[1].plot(time_s, dps_y, label="Y", color="tab:green")
    axes[1].set_ylabel("Angular rate Y (deg/s)")
    axes[1].grid(True, alpha=0.3)
    axes[1].legend(loc="upper right")

    axes[2].plot(time_s, dps_z, label="Z", color="tab:blue")
    axes[2].set_ylabel("Angular rate Z (deg/s)")
    axes[2].set_xlabel("Time (s)")
    axes[2].grid(True, alpha=0.3)
    axes[2].legend(loc="upper right")

    fig.suptitle(f"Three-axis angular rate vs time (N={n_samples}, fs≈{fs:.1f} Hz)")
    fig.tight_layout(rect=[0, 0.03, 1, 0.95])
    fig.savefig(args.out_png, dpi=150)
    print(f"\nChart saved to: {args.out_png}")

    # ====== Data consistency: consecutive identical samples ======
    raw_data = np.column_stack((raw_x, raw_y, raw_z))
    diff = np.diff(raw_data, axis=0)
    same_count = int(np.sum(np.all(diff == 0, axis=1)))
    same_pct = same_count / (len(raw_data) - 1) * 100.0
    print("\n========== Consecutive identical samples ==========")
    print(f"  Consecutive identical sample pairs: {same_count}")
    print(f"  Percentage of identical consecutive samples: {same_pct:.2f} %")

    with args.summary_path.open("w", encoding="utf-8") as f:
        f.write(f"File: {args.bin_path.name}\n")
        f.write(f"File size: {file_size} bytes\n")
        f.write(f"Sample size: {SAMPLE_SIZE} bytes (incl. 2 bytes struct padding)\n")
        f.write(f"Number of samples: {n_samples}\n\n")
        f.write("Raw data statistics (counts):\n")
        for name, arr in [("X", raw_x), ("Y", raw_y), ("Z", raw_z)]:
            f.write(f"  {name}: Mean={np.mean(arr):.3f}, Min={np.min(arr)}, Max={np.max(arr)}, Std={np.std(arr, ddof=1):.3f}\n")
        f.write("\nAngular rate bias and static noise (deg/s):\n")
        for name, (bias, noise) in axis_stats.items():
            f.write(f"  {name}: Bias(Mean)={bias:.4f}, Noise(Std)={noise:.4f}\n")
        f.write(f"\nTimestamp: first={ts_ms[0]} ms, last={ts_ms[-1]} ms, span={ts_ms[-1] - ts_ms[0]} ms\n")
        f.write(f"Interval: Mean={np.mean(ts_diff):.3f} ms, Min={np.min(ts_diff)}, Max={np.max(ts_diff)}\n")
        f.write(f"Actual sampling rate ≈ {fs:.2f} Hz\n")
        f.write(f"Suspected dropped samples: {len(drop_idx)}\n")
        f.write(f"\nConsecutive identical sample pairs: {same_count}\n")
        f.write(f"Percentage of identical consecutive samples: {same_pct:.2f} %\n")
    print(f"Summary saved to: {args.summary_path}")

    # ====== Automated QA Gate ======
    if args.check:
        failures = []
        if remainder != 0:
            failures.append(f"Binary size not aligned to {SAMPLE_SIZE}B (remainder={remainder})")
        if args.expect_samples > 0 and n_samples != args.expect_samples:
            failures.append(f"Expected {args.expect_samples} samples, got {n_samples}")
        if len(drop_idx) != 0:
            failures.append(f"Detected {len(drop_idx)} dropped samples")
        if same_count != 0:
            failures.append(f"Detected {same_count} consecutive identical raw sample pairs")
        min_dt, max_dt = int(np.min(ts_diff)), int(np.max(ts_diff))
        if abs(min_dt - args.target_interval) > args.interval_tol or abs(max_dt - args.target_interval) > args.interval_tol:
            failures.append(
                f"Interval out of tolerance: min={min_dt}ms, max={max_dt}ms "
                f"(expected {args.target_interval}±{args.interval_tol}ms)"
            )
        if args.stationary:
            for name, (bias, noise) in axis_stats.items():
                if abs(bias) > args.max_bias:
                    failures.append(f"Axis {name} |bias|={abs(bias):.4f} > {args.max_bias:.4f} deg/s")
                if noise > args.max_std:
                    failures.append(f"Axis {name} std={noise:.4f} > {args.max_std:.4f} deg/s")

        print("\n========== Automated QA Gate ==========")
        if failures:
            print("[ANALYSIS GATE FAILED]")
            for item in failures:
                print(f"  - {item}")
            return 1
        print("[ANALYSIS GATE PASSED] All timing, integrity" + (", and stationary bias/noise" if args.stationary else "") + " checks passed.")

    return 0


if __name__ == "__main__":
    sys.exit(main())
