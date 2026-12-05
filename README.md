# stm32f4-l3gd20-tinyml

Real-time **DRDY interrupt-driven 3-axis gyroscope telemetry & Edge AI (TinyML) pipeline** built on **STM32F429I-DISCO (`STM32F429ZIT6`)** and the onboard **L3GD20 MEMS gyroscope**, using a pure hand-crafted **CMake + GNU Arm Embedded Toolchain** workflow (no `.ioc` code generation).

---

## System Architecture

```mermaid
flowchart LR
    subgraph MCU["STM32F429ZIT6 (168 MHz, Cortex-M4F)"]
        L3GD20["L3GD20 Gyro<br/>95 Hz ODR, ±250 dps, BDU=1"]
        EXTI2["PA2 / EXTI2 ISR<br/>Flag + Counter only"]
        SPI5["SPI5 Master<br/>PF7/PF8/PF9, CS=PC1"]
        DSP["gyro_logger.c<br/>200-sample Bias Cal + EMA LPF"]
        UART["USART1 (115200 8N1)<br/>PA9 TX / PA10 RX"]
        L3GD20 -- "DRDY/INT2 (Rising)" --> EXTI2
        EXTI2 -- "Event flag" --> DSP
        L3GD20 <-- "6-byte burst read" --> SPI5
        SPI5 --> DSP
        DSP --> UART
    end
    subgraph Host["Host PC (Python Pipeline)"]
        TTL["3.3V USB-to-TTL<br/>(CH340 / CP210x)"]
        Cap["training/capture_uart.py<br/>CSV + gyro_data.bin"]
        QA["training/analyze_gyro.py<br/>5-Gate QA & Plots"]
        TinyML["TinyML Training & Quantization<br/>(models/ < 5 MB)"]
        UART --> TTL --> Cap --> QA --> TinyML
    end
```

### Design Highlights
- **Pure DRDY Interrupt-Driven Acquisition**: `L3GD20 CTRL_REG3 (0x22) = 0x08` (`I2_DRDY`) routes data-ready pulses to `PA2 / EXTI2`. The ISR only increments a counter and sets a `volatile` flag; all SPI5 reads execute safely in the main loop.
- **On-Chip Stationary Bias Calibration & LPF**: Automatic 200-sample (~2.1 s) zero-rate bias calibration on boot with motion-span detection and retry, plus a toggleable first-order exponential moving average filter (`y = 0.8 * y + 0.2 * x`) while preserving raw 16-bit counts.
- **Automated 5-Gate Verification (`training/verify.py`)**: Static syntax & linker `.bss*` guard → `-Werror` CMake build & Flash/RAM/`.map` audit → OpenOCD Flash verify & reset → strict UART protocol capture (with auto SWD diagnostics on failure) → statistical timing/noise QA acceptance gate.

---

## Hardware Benchmarks (Measured on STM32F429I-DISCO)

| Metric | Raw Polling (Baseline) | DRDY EXTI2 + Bias Cal + LPF | Notes |
|---|---:|---:|---|
| **Sampling Rate** | `90.91 Hz` (11 ms timer) | **`98.29 Hz`** (native 95 Hz ±5% ODR) | `{10 ms: 825, 11 ms: 174}` over 1000 samples |
| **DRDY IRQ / Sample Ratio** | N/A | **`1000 / 1000` (1:1)** | `overrun = 0`, `no_sample_errors = 0` |
| **Dropped / Duplicate Frames** | `0` / `0` | **`0` / `0`** | Verified with 115200 bps live CSV streaming |
| **Static Bias (X / Y / Z)** | `-0.51 / +3.80 / -0.28 deg/s` | **`+0.026 / -0.051 / +0.003 deg/s`** | Y-axis drift reduced by **~99%** |
| **Static Noise Std (X / Y / Z)** | `0.122 / 0.130 / 0.085 deg/s` | **`0.058 / 0.130 / 0.045 deg/s`** | EMA LPF `alpha = 0.20` |
| **Flash Footprint (`text + data`)** | `~93 KB` | **`95.4 KB`** / `2048 KB` (`4.7%`) | Debug `-O0 -g3` build |
| **RAM Footprint (`data + bss`)** | `~32 KB` | **`31.9 KB`** / `192 KB` (`16.6%`) | Includes 1000 × 24 B RAM ring buffer |

### Measured Stationary Waveform (98.3 Hz DRDY, Calibrated + LPF)

![Three-axis gyroscope stationary waveform captured over USART1 in EXTI2 DRDY mode](docs/gyro_waveform_drdy_98hz.png)

---

## Repository Structure

```text
stm32f4-l3gd20-tinyml/
├── firmware/                # Hand-crafted CMake + ARM GCC STM32F429 firmware & drivers
│   ├── App/                 # gyro_logger (DRDY, bias cal, LPF) & uart_comm (printf + CLI)
│   ├── Core/                # main.c, MSP, ISRs (EXTI2_IRQHandler), system clock (168 MHz)
│   ├── Drivers/             # CMSIS, STM32F4xx HAL, STM32F429I-Discovery BSP, L3GD20
│   ├── cmake/               # arm-none-eabi toolchain file
│   ├── CMakeLists.txt       # -Werror on Core/App, CONFIGURE_DEPENDS globbing
│   ├── CMakePresets.json    # debug / release presets
│   └── STM32F429ZITX_FLASH.ld
├── training/                # Host Python acquisition, QA analysis, verification & ML scripts
│   ├── capture_uart.py      # Auto-detect COM port, save CSV + 24-byte gyro_data.bin
│   ├── analyze_gyro.py      # Statistics, waveform plots & --check/--stationary QA gates
│   └── verify.py            # One-command 5-gate build/flash/capture/QA pipeline
├── models/                  # Final quantized TinyML models only (< 5 MB)
├── docs/                    # Architecture assets, measured waveforms, design notes
├── .vscode/                 # launch.json (OpenOCD/Cortex-Debug) & tasks.json (verify tasks)
├── .gitignore               # Excludes build/, *.elf/*.bin, __pycache__/, raw CSV datasets
└── README.md
```

> **Large Files & Releases Policy**: Build outputs (`build/`, `*.elf`, `*.bin`), Python caches (`__pycache__/`), raw datasets (`training/data/`, `*.csv`), and oversized checkpoints are excluded by `.gitignore`. Share prebuilt firmware binaries, datasets, or large models via **GitHub Releases** instead of committing them to Git history.

---

## Hardware Wiring (3.3V USB-to-TTL)

> **Safety**: Set your USB-to-TTL adapter to **3.3V logic** (never 5V). When the board is powered via ST-LINK USB, leave the adapter's **`VCC` disconnected** and wire only `GND`, `TX`, and `RX`.

| 3.3V USB-to-TTL | STM32F429I-DISCO (`USART1`) | Notes |
|---|---|---|
| `GND` | `GND` | Common ground |
| `RX` | `PA9` (`USART1_TX`, AF7) | MCU TX → Adapter RX |
| `TX` | `PA10` (`USART1_RX`, AF7) | Adapter TX → MCU RX |
| `VCC` | *Unconnected* | Powered by ST-LINK USB |

Internal onboard connections (no wiring needed): `SPI5` (`PF7/PF8/PF9`), L3GD20 CS (`PC1`), L3GD20 DRDY/INT2 (`PA2 / EXTI2`).

---

## Quick Start

### Prerequisites
- [GNU Arm Embedded Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (`13.3 rel1` default path in `firmware/CMakeLists.txt`, override with `-DARM_GNU_TOOLCHAIN_ROOT=...`)
- CMake `3.15+` & Ninja
- OpenOCD (`xpack-openocd`) for SWD flashing/debugging
- Python `3.10+` with `pyserial`, `numpy`, `matplotlib`

### Build & Run Full 5-Gate Verification

```powershell
# Full end-to-end 5-gate check: static -> build/.bss audit -> OpenOCD flash -> UART capture -> QA gate
python training/verify.py

# Build & ELF/.bss audit only (no hardware attached)
python training/verify.py --build-only

# Skip flashing, run calibration capture + QA on already-flashed board
python training/verify.py --no-flash

# Motion testing (disable stationary zero-bias/noise thresholds in Gate 5)
python training/verify.py --no-stationary
```

### Manual Firmware Build

```powershell
cd firmware
cmake --preset debug
cmake --build build/debug
```

### Interactive UART Commands (`115200 8N1`)
- `r`: Reset RAM buffer and restart a 1000-sample DRDY capture
- `c`: Re-run 200-sample stationary bias calibration, then start capture
- `f`: Toggle first-order low-pass filter (`alpha = 0.20`) ON/OFF
- `d`: Dump all 1000 RAM samples over UART as CSV
- `p`: Toggle live CSV streaming ON/OFF
