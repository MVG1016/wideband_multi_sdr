# Wideband Multi-SDR

A cross-platform C++ / Qt desktop application for wideband spectrum visualization, signal transmission, I/Q recording, frequency scanning, and FM demodulation across multiple Software Defined Radio (SDR) platforms.

So far has been tested on:
   - Nuand bladeRF 2.0
   - Ettus Research USRP B205mini
   - HackRF One

Built around a unified hardware abstraction layer (`SdrDevice`), this tool lets you seamlessly switch between **Nuand bladeRF 2.0**, **Ettus Research USRP B205mini**, and **HackRF One** without changing your workflow.

---

## Features

- **Unified Multi-SDR Backend (`SdrDevice`)**
  - **bladeRF 2.0** (`BladeRfDevice`) via `libbladeRF`
  - **USRP B205mini** (`UsrpDevice`) via `UHD` (USRP Hardware Driver)
  - **HackRF One** (`HackRfDevice`) via `libhackrf`
- **Wideband Spectrum & Waterfall (`Spectrum`, `SpectrumWidget`)**
  - Real-time FFT computation and interactive spectrum/waterfall display
  - Frequency tuning, span/zoom controls, and visual signal inspection
- **Wideband Scanner (`Scanner`)**
  - Automated frequency sweeping beyond the instantaneous bandwidth of a single SDR
- **Signal Transmission (`Transmitter`, `TxPanel`)**
  - Dedicated transmit control panel for signal generation and TX playback
- **I/Q Recording (`Recorder`)**
  - Capture raw baseband I/Q streams to disk for offline analysis or replay
- **FM Radio & Demodulation (`FmRadio`, `Demodulator`)**
  - Built-in FM demodulation and audio playback support

---

## Project Structure

```text
├── CMakeLists.txt
└── src/
    ├── main.cpp
    ├── MainWindow.h / .cpp        # Main application GUI
    ├── SdrDevice.h / .cpp         # Abstract base interface for SDR hardware
    ├── BladeRfDevice.h / .cpp     # bladeRF 2.0 backend
    ├── UsrpDevice.h / .cpp        # USRP B205mini backend
    ├── HackRfDevice.h / .cpp      # HackRF One backend
    ├── Spectrum.h / .cpp          # FFT and spectrum processing
    ├── SpectrumWidget.h           # Interactive spectrum/waterfall widget
    ├── Scanner.h / .cpp           # Wideband frequency scanner
    ├── Transmitter.h / .cpp       # Signal transmission logic
    ├── TxPanel.h                  # TX control UI panel
    ├── Recorder.h / .cpp          # I/Q stream recorder
    ├── Demodulator.h              # Demodulation pipeline
    └── FmRadio.h / .cpp           # FM radio receiver module
```

---

## Prerequisites & Preparation

Before building the project, install the core build tools, Qt, FFT libraries (if required by your `CMakeLists.txt`), and the host drivers for the SDR devices you plan to use.

### Linux (Ubuntu / Debian)

1. **Install build tools & Qt dependencies:**
   ```bash
   sudo apt update
   sudo apt install -y build-essential cmake git pkg-config \
       qtbase5-dev qtmultimedia5-dev libfftw3-dev
   ```
   *(If your `CMakeLists.txt` targets Qt6 instead of Qt5, replace the Qt5 packages with `qt6-base-dev qt6-multimedia-dev`.)*

2. **Install SDR drivers & development headers:**
   ```bash
   # HackRF One
   sudo apt install -y hackrf libhackrf-dev

   # bladeRF 2.0
   sudo apt install -y bladerf libbladerf-dev

   # USRP B205mini (UHD)
   sudo apt install -y uhd-host libuhd-dev
   ```

3. **Download FPGA images / firmware (required for USRP & recommended for bladeRF):**
   ```bash
   # USRP FPGA images
   sudo uhd_images_downloader

   # Verify connected devices
   hackrf_info
   bladeRF-cli -p
   uhd_find_devices
   ```

4. **Set up USB permissions (udev rules):**
   Ensure your user can access the SDRs without `sudo`. Add yourself to `plugdev` if needed and reload udev rules:
   ```bash
   sudo usermod -aG plugdev $USER
   sudo udevadm control --reload-rules && sudo udevadm trigger
   ```
   *Log out and log back in for group changes to take effect.*

---

### Windows (10 / 11)

1. **Install core build tools:**
   - **Visual Studio 2022** (with the *Desktop development with C++* workload) or **MinGW-w64**
   - **CMake** (3.16+) — make sure to add CMake to your system `PATH`
   - **Qt** (Qt5 or Qt6, matching your `CMakeLists.txt`) via the Qt Online Installer, including the **Qt Multimedia** module

2. **Install SDR drivers & SDKs:**
   - **bladeRF 2.0:** Download and install the latest Windows installer from the official Nuand releases page. Ensure `bladeRF.dll` and the `include/` + `lib/` directories are available.
   - **USRP B205mini (UHD):** Download and install the Ettus UHD Windows installer. After installation, run `uhd_images_downloader.exe` from the UHD `bin` folder (or Command Prompt) to fetch the B205mini FPGA images.
   - **HackRF One:** Install the **WinUSB** driver for the HackRF using **Zadig**, and obtain `libhackrf` headers/libraries (e.g., via `vcpkg`, MSYS2, or building `hackrf/host` from source).

3. **Recommended (vcpkg) for easier C++ dependency management:**
   ```powershell
   git clone https://github.com/microsoft/vcpkg.git
   .\vcpkg\bootstrap-vcpkg.bat
   .\vcpkg\vcpkg install fftw3:x64-windows
   ```

---

## Building from Source

### Linux

```bash
git clone https://github.com/<your-username>/<your-repo-name>.git
cd <your-repo-name>

mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
cmake --build . -j$(nproc)
```

Run the application:
```bash
./wideband_multi_sdr
```
*(The exact executable name is defined in `CMakeLists.txt`.)*

### Windows (PowerShell / Developer Command Prompt)

```powershell
git clone https://github.com/<your-username>/<your-repo-name>.git
cd <your-repo-name>

mkdir build
cd build

cmake -DCMAKE_PREFIX_PATH="C:\Qt\<version>\msvc2019_64" ..
cmake --build . --config Release
```

> **Tip:** If CMake cannot locate `bladeRF`, `UHD`, or `libhackrf`, pass their installation paths explicitly using `-DCMAKE_PREFIX_PATH` or set the corresponding environment variables (`UHD_DIR`, `BLADERF_ROOT`, `HACKRF_ROOT`).

> **Runtime DLLs on Windows:** Make sure `windeployqt` is run against the built `.exe` and that `uhd.dll`, `bladeRF.dll`, and `hackrf.dll` (and their dependencies like `libusb-1.0.dll`) are in the same folder as the executable or in your system `PATH`.

---

## Usage Overview

1. **Connect Hardware:** Plug in your bladeRF 2.0, USRP B205mini, or HackRF One via a USB 3.0 port (USB 2.0 works for HackRF One).
2. **Select Device:** Launch the application and choose the connected SDR device from the main interface.
3. **Inspect Spectrum:** Start the stream to view the live spectrum and waterfall display. Adjust center frequency, sample rate, and gain as needed.
4. **Scan:** Use the scanner controls to sweep across wider frequency bands.
5. **Record I/Q:** Enable the recorder to save raw baseband I/Q samples to disk.
6. **Transmit:** Open the TX panel to configure and start signal transmission. *(Always ensure you have proper authorization/licensing and use an appropriate antenna or attenuator/dummy load when transmitting.)*
7. **FM Radio:** Switch to the FM demodulator mode to listen to broadcast FM signals.

---


![alt text](/pics/bladerf.png)

![alt text](/pics/hackrf.png)

![alt text](/pics/usrp_205b-mini.png)