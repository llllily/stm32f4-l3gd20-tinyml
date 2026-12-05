#!/usr/bin/env python3
"""
Unified 5-gate build / flash / capture / analysis verification pipeline
for STM32F429 L3GD20 TinyML / GyroLogger.

Gates:
  [Gate 1] Static & script syntax checks (py_compile, linker script .bss* guard)
  [Gate 2] CMake build + ELF/Map audit (Flash/RAM budget, _sbss.._ebss bounds)
  [Gate 3] OpenOCD flash + verify + reset
  [Gate 4] UART recalibration & strict 1000-sample capture (auto SWD diag on failure)
  [Gate 5] analyze_gyro.py --check [--stationary] QA acceptance gate

Usage:
  python training/verify.py                  # full 5-gate verification (stationary board)
  python training/verify.py --build-only     # Gates 1-2 only (no hardware required)
  python training/verify.py --no-flash       # Gates 1-2, 4-5 (skip reflashing)
  python training/verify.py --no-stationary  # skip zero-bias/noise thresholds in Gate 5
  python training/verify.py --port COM5      # specify UART COM port explicitly
"""

import argparse
import re
import subprocess
import sys
import time
from pathlib import Path

TRAINING_DIR = Path(__file__).resolve().parent
REPO_ROOT = TRAINING_DIR.parent
FIRMWARE_DIR = REPO_ROOT / "firmware"
BUILD_DIR = FIRMWARE_DIR / "build" / "debug"
ELF_PATH = BUILD_DIR / "STM32F429_GyroLogger.elf"
HEX_PATH = BUILD_DIR / "STM32F429_GyroLogger.hex"
BIN_PATH = BUILD_DIR / "STM32F429_GyroLogger.bin"
MAP_PATH = BUILD_DIR / "STM32F429_GyroLogger.map"
LD_PATH = FIRMWARE_DIR / "STM32F429ZITX_FLASH.ld"

DEFAULT_OPENOCD = Path(r"C:\Program Files\xpack-openocd-0.12.0-7\bin\openocd.exe")
DEFAULT_ARM_BIN = Path(r"C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\13.3 rel1\bin")

FLASH_BUDGET_BYTES = 512 * 1024   # 512 KB soft budget (MCU has 2048 KB)
RAM_BUDGET_BYTES = 128 * 1024     # 128 KB soft budget (MCU has 192 KB)
REQUIRED_BSS_SYMBOLS = ("huart1", "hspi5", "g_gyroSample", "g_sampleCount")


def banner(title: str) -> None:
    print(f"\n{'=' * 68}\n  {title}\n{'=' * 68}")


def run_cmd(cmd: list[str], cwd: Path = REPO_ROOT, capture: bool = False) -> subprocess.CompletedProcess:
    print(f"$ {' '.join(cmd)}")
    if capture:
        return subprocess.run(cmd, cwd=cwd, text=True, capture_output=True)
    return subprocess.run(cmd, cwd=cwd)


def gate_1_static() -> tuple[bool, str]:
    banner("[Gate 1/5] Static & Script Syntax Checks")
    scripts = [
        str(TRAINING_DIR / "capture_uart.py"),
        str(TRAINING_DIR / "analyze_gyro.py"),
        str(TRAINING_DIR / "verify.py"),
    ]
    res = run_cmd([sys.executable, "-m", "py_compile", *scripts])
    if res.returncode != 0:
        return False, "Python syntax check failed"

    if not LD_PATH.exists():
        return False, f"Linker script not found: {LD_PATH}"

    ld_text = LD_PATH.read_text(encoding="utf-8")
    if "*(.bss*)" not in ld_text:
        return False, "Linker script STM32F429ZITX_FLASH.ld is missing *(.bss*) inside .bss"

    print("Static checks OK (Python scripts valid, linker script includes *(.bss*)).")
    return True, "py_compile + linker guard OK"


def parse_map_symbols(map_text: str) -> dict[str, int]:
    symbols: dict[str, int] = {}
    pat = re.compile(r"^\s+0x([0-9a-fA-F]+)\s+([A-Za-z_][A-Za-z0-9_]*)\b")
    for line in map_text.splitlines():
        m = pat.match(line)
        if m:
            addr = int(m.group(1), 16)
            name = m.group(2)
            if name not in symbols:
                symbols[name] = addr
    return symbols


def gate_2_build() -> tuple[bool, str]:
    banner("[Gate 2/5] CMake Build & ELF/Map Audit")
    if not (BUILD_DIR / "build.ninja").exists():
        cfg = run_cmd(["cmake", "--preset", "debug"], cwd=FIRMWARE_DIR)
        if cfg.returncode != 0:
            return False, "CMake configure (--preset debug) failed"

    res = run_cmd(["cmake", "--build", "build/debug"], cwd=FIRMWARE_DIR)
    if res.returncode != 0:
        return False, "CMake build failed"

    for artifact in (ELF_PATH, HEX_PATH, BIN_PATH, MAP_PATH):
        if not artifact.exists() or artifact.stat().st_size == 0:
            return False, f"Missing or empty build artifact: {artifact.name}"

    size_exe = DEFAULT_ARM_BIN / "arm-none-eabi-size.exe"
    size_res = run_cmd([str(size_exe), ELF_PATH.name], cwd=BUILD_DIR, capture=True)
    if size_res.returncode != 0:
        return False, f"arm-none-eabi-size failed: {size_res.stderr.strip()}"

    lines = [ln.strip() for ln in size_res.stdout.splitlines() if ln.strip()]
    if len(lines) < 2:
        return False, "Unexpected arm-none-eabi-size output"
    cols = lines[1].split()
    text_b, data_b, bss_b = int(cols[0]), int(cols[1]), int(cols[2])
    flash_b = text_b + data_b
    ram_b = data_b + bss_b
    print(f"Memory audit: Flash={flash_b} B ({flash_b / 1024:.1f} KB), RAM={ram_b} B ({ram_b / 1024:.1f} KB)")

    if flash_b > FLASH_BUDGET_BYTES:
        return False, f"Flash usage {flash_b} B exceeds budget {FLASH_BUDGET_BYTES} B"
    if ram_b > RAM_BUDGET_BYTES:
        return False, f"RAM usage {ram_b} B exceeds budget {RAM_BUDGET_BYTES} B"

    map_text = MAP_PATH.read_text(encoding="utf-8", errors="replace")
    syms = parse_map_symbols(map_text)
    sbss, ebss = syms.get("_sbss"), syms.get("_ebss")
    if sbss is None or ebss is None or ebss <= sbss:
        return False, f"Invalid _sbss/_ebss in map file (sbss={sbss}, ebss={ebss})"

    for name in REQUIRED_BSS_SYMBOLS:
        addr = syms.get(name)
        if addr is None:
            return False, f"Required symbol '{name}' not found in map file"
        if not (sbss <= addr < ebss):
            return False, f"Symbol '{name}' (0x{addr:08x}) lies OUTSIDE _sbss.._ebss (0x{sbss:08x}..0x{ebss:08x})"

    print(f".bss audit OK: all key globals inside [0x{sbss:08x}, 0x{ebss:08x}).")
    return True, f"Flash {flash_b / 1024:.1f}KB, RAM {ram_b / 1024:.1f}KB, .bss OK"


def gate_3_flash(openocd: Path) -> tuple[bool, str]:
    banner("[Gate 3/5] OpenOCD Flash, Verify & Reset")
    if not openocd.exists():
        return False, f"OpenOCD not found at {openocd}"

    res = run_cmd(
        [
            str(openocd),
            "-f", "interface/stlink.cfg",
            "-f", "target/stm32f4x.cfg",
            "-c", "program build/debug/STM32F429_GyroLogger.elf verify reset exit",
        ],
        cwd=FIRMWARE_DIR,
        capture=True,
    )
    output = (res.stdout or "") + (res.stderr or "")
    for line in output.splitlines():
        if any(k in line for k in ("Target voltage", "device id", "Programming", "Verify", "Verified", "Resetting", "Error")):
            print(f"  {line}")

    if res.returncode != 0 or "** Verified OK **" not in output:
        return False, "OpenOCD flash/verify failed (check ST-LINK USB connection)"
    return True, "Flash Verified OK & Reset"


def run_swd_quick_diag(openocd: Path) -> None:
    print("\n--- Auto SWD Quick Diagnostics (OpenOCD) ---")
    if not openocd.exists():
        print("  OpenOCD unavailable for SWD diagnostics.")
        return
    res = run_cmd(
        [
            str(openocd),
            "-f", "interface/stlink.cfg",
            "-f", "target/stm32f4x.cfg",
            "-c", "init; halt 1000; echo [reg pc]; echo APB2ENR=[read_memory 0x40023844 32 1]; echo USART1_CR1=[read_memory 0x4001100c 32 1]; resume; exit",
        ],
        cwd=FIRMWARE_DIR,
        capture=True,
    )
    out = (res.stdout or "") + (res.stderr or "")
    for line in out.splitlines():
        if any(k in line for k in ("pc (/32):", "APB2ENR=", "USART1_CR1=")):
            print(f"  {line}")
            if line.startswith("pc (/32):"):
                pc_hex = line.split(":")[-1].strip()
                addr2line = DEFAULT_ARM_BIN / "arm-none-eabi-addr2line.exe"
                if addr2line.exists():
                    a2l = subprocess.run([str(addr2line), "-e", ELF_PATH.name, "-f", pc_hex], cwd=BUILD_DIR, text=True, capture_output=True)
                    print(f"  PC location: {' @ '.join(a2l.stdout.strip().splitlines())}")


def gate_4_capture(port: str | None, openocd: Path, mode: str) -> tuple[bool, str]:
    banner("[Gate 4/5] UART Capture & Protocol Gate")
    cmd = [sys.executable, "-u", str(TRAINING_DIR / "capture_uart.py"), f"-{mode}", "--strict", "--idle-timeout", "6.0"]
    if port:
        cmd.extend(["--port", port])

    res = run_cmd(cmd, cwd=REPO_ROOT)
    if res.returncode != 0:
        run_swd_quick_diag(openocd)
        return False, "UART capture gate failed (see SWD diag above)"
    return True, f"1000 samples captured (-{mode}, strict OK)"


def gate_5_analyze(stationary: bool) -> tuple[bool, str]:
    banner("[Gate 5/5] Data Analysis & QA Acceptance Gate")
    cmd = [sys.executable, str(TRAINING_DIR / "analyze_gyro.py"), "--check"]
    if stationary:
        cmd.append("--stationary")
    res = run_cmd(cmd, cwd=REPO_ROOT)
    if res.returncode != 0:
        return False, "Data QA acceptance gate failed"
    return True, "Timing/integrity" + (" + stationary bias/noise OK" if stationary else " OK")


def main() -> int:
    parser = argparse.ArgumentParser(description="Run 5-gate verification pipeline for STM32F429_GyroLogger")
    parser.add_argument("--build-only", action="store_true", help="Run Gates 1-2 only (no board required)")
    parser.add_argument("--no-flash", action="store_true", help="Skip Gate 3 (OpenOCD flash)")
    parser.add_argument("--no-stationary", action="store_true", help="Disable stationary bias/noise thresholds in Gate 5")
    parser.add_argument("--mode", choices=("c", "r", "d"), default="c",
                        help="UART capture command: c=recalibrate+capture (default), r=restart, d=dump")
    parser.add_argument("--port", help="Serial COM port (auto-detected if omitted)")
    parser.add_argument("--openocd", type=Path, default=DEFAULT_OPENOCD, help="Path to openocd.exe")
    args = parser.parse_args()

    t_start = time.monotonic()
    results: list[tuple[str, str, str]] = []
    overall_ok = True

    def record(name: str, ok: bool, detail: str) -> bool:
        nonlocal overall_ok
        results.append((name, "PASS" if ok else "FAIL", detail))
        if not ok:
            overall_ok = False
        return ok

    if not record("Gate 1: Static", *gate_1_static()):
        pass
    elif not record("Gate 2: Build/ELF", *gate_2_build()):
        pass
    elif args.build_only:
        results.append(("Gate 3: Flash", "SKIP", "--build-only"))
        results.append(("Gate 4: Capture", "SKIP", "--build-only"))
        results.append(("Gate 5: Analyze", "SKIP", "--build-only"))
    else:
        flash_ok = True
        if args.no_flash:
            results.append(("Gate 3: Flash", "SKIP", "--no-flash"))
        else:
            flash_ok = record("Gate 3: Flash", *gate_3_flash(args.openocd))

        if flash_ok:
            if record("Gate 4: Capture", *gate_4_capture(args.port, args.openocd, args.mode)):
                record("Gate 5: Analyze", *gate_5_analyze(not args.no_stationary))

    elapsed = time.monotonic() - t_start
    banner(f"Pipeline Summary ({elapsed:.1f}s)")
    for name, status, detail in results:
        print(f"  [{status:4s}] {name:18s} - {detail}")

    if overall_ok:
        print("\nRESULT: ALL EXECUTED GATES PASSED")
        return 0
    print("\nRESULT: PIPELINE FAILED")
    return 1


if __name__ == "__main__":
    sys.exit(main())
