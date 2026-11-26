# CoffeeBreak V1.0 Telemetry Workstation (`CB26c`)

**CoffeeBreak** is a real-time C++23 / Qt 6 gameplay telemetry, computer vision, and endurance session planning workstation. Built with an embedded zero-dependency Convolutional Neural Network (**EagleEye AI**), live HUD optical character recognition, 3-band acoustic stinger detection, bimodal High-Round ETA modeling, and a local **SQLite Run Vault**, it tracks high-round endurance runs from live OBS Virtual Camera streams or pre-recorded gameplay videos.

---

## Key Features

### 1. EagleEye AI Computer Vision (`EagleEyeClassifier`)
- **Pure C++23 CNN Inference:** Embedded forward-pass implementation (`Conv2D ➔ MaxPool ➔ Conv2D ➔ MaxPool ➔ FC1 ➔ FC2`) with zero external Python or ONNX/PyTorch runtime dependencies.
- **Native `.pth` & `.bin` Loader:** Loads PyTorch `.pth` archives or flat binary weights (`eagle_eye_weights.bin`) directly in memory.
- **Adaptive Round Detection:** Interactive 8-handle draggable Region of Interest (ROI) overlay supporting `Auto`, `1-Digit`, `2-Digit`, and `3-Digit` modes (Rounds 6–999) with Rec.601 luminance conversion and 2-pass tent bilinear resampling.

### 2. Live Capture, Video Analysis & Phase-2 HUD / Audio Telemetry (`VideoFeedWidget`)
- **Cross-Platform Capture:** Low-latency **V4L2 `mmap`** capture on Linux and **DirectShow `ISampleGrabber`** capture on Windows (auto-detecting `OBS Virtual Camera`), with Qt Multimedia fallback.
- **Turbo Replay Analysis:** Inspect pre-recorded `.mp4` / `.mkv` runs at `1.0x`, `1.5x`, `2.0x`, or `4.0x` playback speeds with timeline seeking.
- **Secondary HUD Micro-OCR:** Reads live **Essence** and **LMG Magazine Ammo** directly from 1080p frames to compute Essence-verified kill deltas and low-magazine warnings.
- **3-Band Acoustic Stinger Engine:** Real-time IIR filterbank (`30–150 Hz` sub-bass, `150–500 Hz` low-mid, `500–2500 Hz` combat band) detecting Special Round pre-spawn audio stingers.

### 3. High-Round Target ETA & Sleep-Guard Planner (`SignalChart`)
- **Bimodal Pace Engine:** Separates standard `~1,200` spawn-cap horde rounds from faster Special Rad-Hound waves using EWMA smoothing and automatic special-cadence estimation.
- **3-Tier Target Projections:** Displays **Expected ETA**, **Recent Rolling Pace**, and **Conservative (+Drift) ETA** to any target milestone (`R150`–`R1000`).
- **Sleep-Guard Stint Grid:** Projects `+15`, `+30`, `+50`, and `+100` round completion clock times alongside `1h / 2h / 3h` round projections.

### 4. Tactical Rad-Hound Radar & Audio Cues (`WavepacketChart`)
- **12s Kazimir Pre-Spawn Window:** Automatic and manual countdown alerts for Special Rad-Hound rounds so operators can craft Kazimir devices and reload before pack spawn.
- **Synthesized PCM Audio Cues:** Generates crisp round-flip bips (`988 / 1319 Hz`) and urgent 4-pulse radar alarms (`880 / 1760 Hz`) in memory, with optional TTS callouts.
- **Live Combat Scope & Fatigue Guard:** Plots real-time kill-feed intensity, ammo/fog signatures, and acoustic stinger probability while monitoring session pace drift.

### 5. SQLite Run Vault & CoffeeBreak Stint Checkpoints (`DatabaseManager`)
- **Live Telemetry Ledger:** Automatically persists sessions (`app_sessions`), detailed per-round metrics (`roundsTable`), hardware snapshots (`gpu_telemetry_log`), and audit events in WAL-mode SQLite (`coffeebreak.db`).
- **Interactive Vault Views:** Filter by *Recent Rounds*, *Active Session*, *Personal Best Laps*, *Special Rad-Hound Waves*, *Saved Run Sessions*, or *CoffeeBreak Checkpoints*.
- **Multi-Stint `Replay ➔ Charts`:** Double-click any historical session or click **Replay ➔ Charts** to restore multi-day Save & Quit runs directly into the Lap Time and High-Round ETA engines.
- **`☕ Log Break` Checkpoints:** Bookmark your current round, Essence, LMG ammo, GPU thermals, and R1000 ETA with custom notes before taking a break.
- **Authenticated Access & Encryption:** Salted SHA-256 user authentication (`users` + `auth_audit_log`) and AES-256 / HMAC-SHA256 data encryption helpers. Includes a standby **PostgreSQL** tab reserved for future multi-rig cloud sync.

### 6. Hardware & Network Link Diagnostics (`TelemetryManager`)
- **GPU Monitoring:** Polls GPU temperature, fan speed, utilization, and VRAM usage via `nvidia-smi`.
- **Compact `SYS LINK` Strip:** Resolves LAN IPv4 and WAN connectivity status alongside stream and account controls.

---

## System Requirements

| Component | Requirement |
|---|---|
| **OS** | Linux (64-bit, X11/Wayland, V4L2) or Windows 10 / 11 (64-bit) |
| **Qt Framework** | Qt `6.5+` (tested with Qt `6.8` – `6.12`) |
| **Qt Modules** | `core`, `gui`, `widgets`, `sql`, `network`, `concurrent`, `multimedia` |
| **Compiler** | C++23 capable (`GCC 13+`, `Clang 17+`, or `MSVC 2022`) |
| **Optional Runtime Tools** | `ffmpeg` (for video-file 3-band audio indexing), `nvidia-smi` (for GPU stats), `OBS Studio` |

---

## Building from Source

### Clone the Repository

```bash
git clone https://github.com/rolandihasz/CB26c_pub.git
cd CB26c_pub
```

### Linux (Ubuntu / Debian)

```bash
# Install Qt 6 development packages (if using system Qt)
sudo apt update
sudo apt install -y build-essential qmake6 qt6-base-dev qt6-multimedia-dev \
                    libqt6sql6-sqlite ffmpeg

# Build Release binary out-of-source
mkdir -p build/release && cd build/release
qmake6 ../../cb26.pro CONFIG+=release
make -j"$(nproc)"
```

### Windows (Qt 6 MinGW or MSVC)

Open a **Qt 6 Developer Command Prompt** (or **Qt Creator** with `cb26.pro`):

```powershell
mkdir build\release
cd build\release
qmake ..\..\cb26.pro CONFIG+=release
mingw32-make -j8        # or nmake / jom when using MSVC
windeployqt cb26.exe
```

Ensure `eagle_eye_model.pth` (or `eagle_eye_weights.bin`) and `coffeebreak.db` are placed next to the executable (the packaging scripts in `scripts/` automate this).

---

## Running & Default Login

Launch the workstation:

```bash
./cb26
```

CoffeeBreak enforces database-backed login against `coffeebreak.db`:
- **Default Username:** `admin`
- **Default Password:** `admin`

*(For automated headless/CI smoke checks, pass `--skip-login`.)*

---

## Running Unit Tests

The repository includes a **GoogleTest** suite (`tests/tests.pro`) covering `DatabaseManager` (authentication, encryption, schema migrations, Run Vault queries, and CoffeeBreak checkpoints), `EagleEyeClassifier` (`.pth`/`.bin` parity and ROI digit modes), and `TelemetryManager`:

```bash
mkdir -p build/tests && cd build/tests
qmake6 ../../tests/tests.pro
make -j"$(nproc)"
./cb26_tests
```

---

## Releases & Packaging

- **Local Linux Portable Tarball:** Run `./scripts/package_linux.sh` to compile a clean Release build, seed a fresh `coffeebreak.db` (with zero personal/session history), bundle model weights, and produce `releases/CoffeeBreak-v1.0.0-linux-x86_64.tar.gz`.
- **Local Windows Portable Zip:** Run `.\scripts\package_windows.ps1` on Windows with Qt 6 in `PATH` to bundle `cb26.exe`, Qt runtime DLLs/plugins via `windeployqt`, model weights, and a clean `coffeebreak.db`.
- **Automated GitHub Releases (Linux + Windows):** Pushing a version tag (e.g. `git tag v1.0.0 && git push origin v1.0.0`) or triggering the **Build & Release** workflow in `.github/workflows/release.yml` automatically builds, tests, and publishes both **Linux x64** and **Windows x64** release archives on GitHub.

---

## Project Structure

```text
CB26c/
├── cb26.pro                      # qmake application project file (C++23 / Qt 6)
├── main.cpp                      # Entry point & strict SQLite login gate
├── mainwindow.h / .cpp / .ui     # Telemetry workstation UI & SQLite Run Vault
├── logindialog.h / .cpp / .ui    # Startup authentication dialog
├── databasemanager.h / .cpp      # SQLite Vault, checkpoints, SHA-256 auth & AES-256
├── eagleeye_classifier.h / .cpp  # Pure C++23 CNN forward pass & .pth/.bin loader
├── eagle_eye_model.pth           # Pre-trained EagleEye CNN weights (PyTorch archive)
├── eagle_eye_weights.bin         # Pre-trained EagleEye CNN weights (raw float32)
├── videofeedwidget.h / .cpp      # Live stream/video player, HUD OCR & audio indexer
├── dshow_capture.h / .cpp        # Native Linux V4L2 & Windows DirectShow capture
├── signalchart.h / .cpp          # High-Round Target ETA & Sleep-Guard planner
├── wavepacketchart.h / .cpp      # Tactical Rad-Hound radar & synthesized audio cues
├── laptimechart.h / .cpp         # Round lap time expansion chart
├── telemetrymanager.h / .cpp     # GPU (nvidia-smi) & network IP diagnostics
├── export_weights.py             # PyTorch state_dict -> binary weights exporter
├── scripts/                      # Linux (.sh) & Windows (.ps1) release bundlers
├── .github/workflows/release.yml # Automated Linux & Windows GitHub Release CI
└── tests/                        # GoogleTest unit test suite
```

---

## License

Released under the [MIT License](LICENSE).  
Copyright © 2019–2026 Roland Ihasz / [LnRSoft](https://lnrsoft.com).
