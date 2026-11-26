# CoffeeBreak V1.0 Telemetry Workstation (`CB26c`)

**CoffeeBreak** is a real-time **C++20/23 & Qt 6** gameplay telemetry, computer vision, and endurance session-planning workstation. Engineered for **Black Ops 7** high-round endurance runs—and easily adaptable to other releases or custom HUD layouts via its interactive Region-of-Interest (ROI) calibration—it combines a zero-dependency embedded Convolutional Neural Network (**EagleEye AI**), live HUD Micro-OCR, 3-band acoustic stinger detection, bimodal Round 1000 ETA modeling, and an encrypted local **SQLite Run Vault**.

> [!NOTE]
> **Pre-Built Binaries Available:** Ready-to-run **Windows x64 (`.zip`)** and **Linux x64 (`.tar.gz`)** packages are available on the [**GitHub Releases**](https://github.com/rolandihasz/CB26c_pub/releases) page.

---

## Functional Verification & Reproducible Test Gameplay

To validate and benchmark every subsystem deterministically without requiring a live capture card or virtual camera feed, CoffeeBreak can analyze pre-recorded 1080p gameplay video files.

### Download the Development Test Sample (`~2 GB`)
A 16-minute 1080p sample gameplay recording (**strictly for development testing, telemetry calibration, and functional verification**) is hosted on Google Drive:

- **Test Video Download Link:** [**Download Development Verification Gameplay (`~2 GB` MP4)**](https://drive.google.com/file/d/19U5fYBOrEOueZ_XyE3oEtLuXXMVXXx6P/view?usp=sharing) *(Unrestricted public link)*

> [!IMPORTANT]
> **Download / "Save As" Locally Before Loading:** Because the original uncompressed test recording is **~2 GB**, it exceeds Google Drive's in-browser streaming/virus-scan preview limit. Please click **Download** (*"Download anyway"* / **Save As**) to save the `.mp4` file locally to your drive (for example into `~/Videos/pre-recorded-gameplay_2026-09-05 _1.mp4`), then open it in CoffeeBreak via **Open Video** or **Load Test Gameplay**.

Loading and playing this verification file through CoffeeBreak reproduces the exact telemetry, round classifications, acoustic stinger locks, and SQLite Run Vault records shown below:

### 1. Completed Verification Run (`R112 ➔ R120`) & SQLite Run Vault
![Completed Development Test Run](docs/screenshots/01-completed-test-run.png)
*End-of-sample state (`16:12 / 16:12`): EagleEye AI tracks Rounds 112 through 120 at 93–99.9% confidence, separating Normal `~1,200` spawn-cap rounds (`~111s–159s`) from the fast Special Rad-Hound wave at `R115` (`54.8s`), updating the Bimodal Round 1000 ETA, Sleep-Guard stint planner, and the live **SQLite Run Vault** ledger.*

### 2. Special Round Transition & 12-Second Kazimir Pre-Spawn Alarm
![Special Round 115 Transition and 12s Kazimir Alarm](docs/screenshots/02-special-round-alarm.png)
*Special Round detection in action: As the round counter transitions to **`115`** on the top-left video feed, the **Tactical Rad-Hound Radar** (top-right) triggers the flashing crimson/amber **`🚨 RAD-HOUNDS INCOMING! PRE-SPAWN DELAY`** alarm and 12-second Kazimir craft & LMG reload countdown.*

### 3. Live 3-Band Acoustic Stinger & Multi-Channel Combat Scope
![Live Combat and Acoustic Stinger Scope](docs/screenshots/03-acoustic-stinger-scope.png)
*Multi-modal combat & audio telemetry (`05:45 / 16:12`): The **Live Combat & Acoustic Stinger Scope** plots real-time kill/Essence bursts (green), ammo/fog activity (amber), and the 3-band audio stinger spectrum (dashed lime) at 100% combat duty cycle, paired with live bottom-left **Essence (`1,084,254`)** and bottom-right **LMG Magazine (`838`)** HUD Micro-OCR.*

---

## Core Functionalities

### 1. EagleEye AI Computer Vision (`EagleEyeClassifier`)
- **Pure C++ CNN Inference:** Native forward-pass implementation (`Conv2D ➔ MaxPool ➔ Conv2D ➔ MaxPool ➔ FC1 ➔ FC2`) with zero external Python, ONNX, or PyTorch runtime dependencies.
- **Native `.pth` & `.bin` Weight Loader:** Parses PyTorch `.pth` ZIP archives or raw float32 weights (`eagle_eye_weights.bin`) directly in memory.
- **Interactive 8-Handle ROI & Multi-Release Adaptability:** Tuned by default for **Black Ops 7** `[1684, 29, 189, 130]` at `1920x1080`, with on-screen draggable resize handles and `Auto`, `1D`, `2D`, and `3D` digit modes (Rounds 6–999) so it can be adapted to other releases or HUD layouts in seconds.

### 2. Live Stream Capture, Turbo Video Replay & Phase-2 HUD / Audio Telemetry (`VideoFeedWidget`)
- **Cross-Platform Capture:** Low-latency **V4L2 `mmap`** streaming on Linux and **DirectShow `ISampleGrabber`** capture on Windows (auto-detecting `OBS Virtual Camera`), with Qt Multimedia fallback.
- **Variable-Speed Video Analysis:** Inspect pre-recorded `.mp4` / `.mkv` gameplay runs at `1.0x`, `1.5x`, `2.0x`, or `4.0x` turbo speeds with timeline scrubbing.
- **Secondary HUD Micro-OCR:** Sub-millisecond template OCR reading live **Essence** and **LMG Magazine Ammo** directly from video frames to track Essence-verified kill deltas (`ΔEss`) and low-magazine warnings.
- **3-Band Acoustic Stinger Engine:** Real-time IIR filterbank (`30–150 Hz` sub-bass drone, `150–500 Hz` transition band, `500–2500 Hz` combat gunfire band) that locks onto Special Round pre-spawn audio stingers within seconds of a round flip.

### 3. High-Round Target ETA & Sleep-Guard Session Planner (`SignalChart`)
- **Bimodal Pace Modeling:** Separates standard `~1,200` spawn-cap horde rounds from faster Special Rad-Hound waves using EWMA smoothing and automatic special-round cadence estimation (`1 Special / ~6 Rnds`).
- **3-Tier Target Projections:** Computes **Expected ETA**, **Recent Rolling Pace**, and **Conservative (+Drift) ETA** to any target milestone (`R150`–`R1000`).
- **Sleep-Guard Stint Grid:** Displays `+15`, `+30`, `+50`, and `+100` round milestone durations and wall-clock completion times alongside `1h / 2h / 3h` round projections.

### 4. Tactical Rad-Hound Radar & Synthesized Audio Cues (`WavepacketChart`)
- **12s Kazimir Craft & Reposition Window:** Automatic and manual countdown alerts for Special Rad-Hound rounds during the 10–12 second pre-spawn lull.
- **In-Memory PCM Audio Synthesizer:** Generates crisp round-flip bips (`988 / 1319 Hz`) and urgent 4-pulse radar alarms (`880 / 1760 Hz`) in memory, with optional voice callouts and 3 alert modes (*Beep + Voice*, *Special Alert Only*, *Muted*).
- **LMG Bullet Budget & Fatigue Guard:** Estimates per-wave Rad-Hound counts and LMG ammunition requirements while monitoring session pace drift to recommend optimal coffee/rest breaks.

### 5. SQLite Run Vault & CoffeeBreak Stint Checkpoints (`DatabaseManager`)
- **Live Telemetry Ledger:** Automatically persists gameplay sessions (`app_sessions`), per-round telemetry (`roundsTable`), hardware snapshots (`gpu_telemetry_log`), and security events in WAL-mode SQLite (`coffeebreak.db`).
- **4 Live Vault KPI Badges & 6 View Filters:** Tracks all-time `PEAK` round, fastest `NORM / SPEC PB`, total stored rounds & runs, and average `AI %` confidence across *Recent Rounds*, *Active Session*, *Personal Best Laps*, *Special Rad-Hound Waves*, *Saved Run Sessions*, and *☕ CoffeeBreak Checkpoints*.
- **Multi-Day `Replay ➔ Charts`:** Double-click any historical session row or click **Replay ➔ Charts** to restore prior Save & Quit runs directly into the Lap Time and High-Round ETA charts.
- **`☕ Log Break` Checkpoints:** Bookmark your current round, live Essence, LMG magazine ammo, GPU thermals, and R1000 ETA with custom notes before pausing a multi-hour endurance stint.
- **Database Security & Future Cloud Sync:** Enforces salted SHA-256 authentication (`users` + `auth_audit_log`) with HMAC-SHA256 / stream-cipher payload encryption helpers, plus a standby **PostgreSQL** tab reserved for future multi-rig cloud leaderboard synchronization.

### 6. Hardware & Network Link Diagnostics (`TelemetryManager`)
- **GPU Telemetry:** Polls GPU temperature, fan speed, utilization, and VRAM usage via `nvidia-smi`.
- **Compact `SYS LINK` Sidebar:** Displays LAN IPv4, WAN connectivity status, live stream toggle, account summary, and quick documentation access.

---

## System Requirements

| Component | Requirement |
|---|---|
| **Operating System** | Windows 10 / 11 (64-bit) or Linux (64-bit, X11/Wayland, V4L2) |
| **Qt Framework** | Qt `6.5+` (tested with Qt `6.8.2` – `6.12.1`) |
| **Qt Modules** | `core`, `gui`, `widgets`, `sql`, `network`, `concurrent`, `multimedia` |
| **Compiler** | C++20/23 capable (`MSVC 2022`, `GCC 13+`, or `Clang 17+`) |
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
sudo apt update
sudo apt install -y build-essential qmake6 qt6-base-dev qt6-multimedia-dev \
                    libqt6sql6-sqlite ffmpeg

mkdir -p build/release && cd build/release
qmake6 ../../cb26.pro "CONFIG+=release"
make -j"$(nproc)"
```

### Windows (MSVC 2022 or MinGW)

Run the included batch builder from a standard Command Prompt (with Visual Studio 2022 and Qt 6 installed):

```bat
scripts\build_windows.bat v1.0.0
```

Or build manually from a **Qt 6 Developer Command Prompt** (or **Qt Creator** using `cb26.pro`):

```bat
mkdir build\release && cd build\release
qmake ..\..\cb26.pro "CONFIG+=release" "CONFIG-=debug_and_release"
nmake
windeployqt --release --no-translations release\cb26.exe
```

---

## Launching & Default Login

CoffeeBreak enforces database-backed authentication against `coffeebreak.db` on startup:

- **Default Username:** `admin`
- **Default Password:** `admin`

*(For automated headless/CI testing, pass `--skip-login`.)*

---

## Running Unit Tests

The repository includes a **GoogleTest** suite (`tests/tests.pro`) validating `DatabaseManager` (authentication, encryption, schema migrations, Run Vault queries, and CoffeeBreak checkpoints), `EagleEyeClassifier` (`.pth`/`.bin` parity and 1D/2D/3D/Auto ROI digit modes), and `TelemetryManager`:

```bash
mkdir -p build/tests && cd build/tests
qmake6 ../../tests/tests.pro "CONFIG+=release"
make -j"$(nproc)"
QT_QPA_PLATFORM=offscreen ./cb26_tests
```

---

## Project Structure

```text
CB26c_pub/
├── cb26.pro                      # qmake application project file (Qt 6)
├── main.cpp                      # Entry point & strict SQLite login gate
├── mainwindow.h / .cpp / .ui     # Telemetry workstation UI & SQLite Run Vault
├── logindialog.h / .cpp / .ui    # Startup authentication dialog
├── databasemanager.h / .cpp      # SQLite Vault, checkpoints, SHA-256 auth & encryption
├── eagleeye_classifier.h / .cpp  # Pure C++ CNN forward pass & .pth/.bin weight loader
├── eagle_eye_model.pth           # Pre-trained EagleEye CNN weights (PyTorch archive)
├── eagle_eye_weights.bin         # Pre-trained EagleEye CNN weights (raw float32)
├── videofeedwidget.h / .cpp      # Live stream/video player, HUD Micro-OCR & audio indexer
├── dshow_capture.h / .cpp        # Native Linux V4L2 & Windows DirectShow capture
├── signalchart.h / .cpp          # High-Round Target ETA & Sleep-Guard planner
├── wavepacketchart.h / .cpp      # Tactical Rad-Hound radar & synthesized audio cues
├── laptimechart.h / .cpp         # Round lap time expansion chart
├── telemetrymanager.h / .cpp     # GPU (nvidia-smi) & network IP diagnostics
├── docs/screenshots/             # Verification run & subsystem screenshots
├── scripts/                      # Linux (.sh) & Windows (.bat/.ps1) release bundlers
├── .github/workflows/release.yml # Automated Linux & Windows GitHub Release CI
└── tests/                        # GoogleTest unit test suite
```

---

## Disclaimer & License

CoffeeBreak is an independent, non-commercial computer vision and telemetry research project. All sample gameplay imagery and test recordings are used strictly for software development, optical character recognition testing, and telemetry validation.

Released under the [MIT License](LICENSE).  
Copyright © 2019–2026 Roland Ihasz / [LnRSoft](https://lnrsoft.com).
