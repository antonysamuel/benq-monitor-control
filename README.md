# BenQ Monitor Control

BenQ Monitor Control is a native Qt 6 application for controlling BenQ monitors from Linux with DDC/CI and `ddcutil`. It provides a desktop interface, system-tray controls, and local monitor profiles, with release packages for Arch/CachyOS, Debian/Ubuntu, and Fedora.

> **Hardware support:** This application has been tested only with a **BenQ EW270Q** on CachyOS. Other BenQ monitors may work with the common DDC/CI controls, but have not been hardware-tested. EW270Q-specific controls are enabled only for the EW270Q; do not assume every feature works on every model.

![BenQ Monitor Control running on a BenQ EW270Q, showing picture controls and the monitor's Visual Optimizer](assets/images/Screenshot_20261231_163811.png)

## Features

- Adjust monitor brightness, contrast, gamma, sharpness, color saturation, and display scaling.
- Change EW270Q color temperature (5000 K, 6500 K, 9300 K, or User 1) and RGB gain in User 1 mode.
- Control the EW270Q's built-in Visual Optimizer: Off, Brightness, or Brightness + Color. This uses the monitor's own sensor and does not require a Linux ambient-light sensor.
- Apply EW270Q picture starting points for neutral SDR, warm low-light viewing, or a more colorful preference; each preset is editable through the individual controls afterward.
- Control supported monitor speaker volume and mute; choose advertised input, OSD, language, and display/audio modes where available.
- Save and apply local profiles for supported monitor controls.
- Use quick controls from the system tray, optionally keep the app running in the background, and optionally launch it at login.
- Toggle KDE Plasma HDR and wide-color-gamut output state on a compatible display while running Plasma on Wayland.
- Optionally automate brightness from a Linux IIO ambient-light sensor when one is available.

### EW270Q notes and limitations

The EW270Q exposes Visual Optimizer values through DDC/CI VCP `0x81`: `0` means Off, `2` means Brightness, and `1` means Brightness + Color, based on OSD comparisons on the tested monitor. After an app or profile change, the app reads VCP `0x81` back and shows the monitor's actual mode; if the monitor keeps the previous value, the app reports that instead of claiming the requested change succeeded. This vendor-specific feature remains hardware-validated only on the EW270Q. The monitor's changing VCP `0xE1` sensor telemetry is read-only and displayed as raw hexadecimal because its units are undocumented. Host-side automatic brightness is separate and requires a Linux IIO sensor.

### EW270Q picture profiles

The app includes three EW270Q-only picture starting points. **Neutral SDR (recommended)** selects 6500 K and gamma 2.2 and centers the monitor-reported contrast, sharpness, and saturation ranges; it preserves brightness, RGB gains, Visual Optimizer, and display mode. **Warm low-light** selects 5000 K, gamma 2.2, and about 25% brightness for a dim-room starting point. **Punchy SDR (preference)** selects 6500 K and gamma 2.0 with moderately increased contrast and saturation. Slider values are scaled to the ranges reported by the monitor.

These are not colorimeter measurements or a guarantee of an objectively best image: viewing distance, room lighting, panel variation, and personal preference matter. Use Neutral SDR as a restrained SDR baseline, then adjust brightness for your room; use an ICC profile and a colorimeter for color-critical work. The presets do not change RGB gains or undocumented display modes. They are only offered for the EW270Q because other BenQ models have not been hardware-tested.

EW270Q color-temperature presets are verified. The display-mode names below were mapped by selecting each mode in the EW270Q OSD and reading VCP `0xDC`; repeated selections/readbacks were used to confirm the values where noted during testing:

| EW270Q OSD mode | VCP `0xDC` |
| --- | ---: |
| Standard | `0x00` |
| sRGB | `0x0A` |
| Rec.709 | `0x0C` |
| User | `0x12` |
| Game | `0x28` |
| HDR | `0x41` |
| Game HDRi | `0x42` |
| Cinema HDRi | `0x43` |

The monitor’s OSD confirmed `0x0A` as sRGB even though the generic MCCS decoder calls that value Demonstration; the EW270Q-specific label is used only for this model. sRGB, HDR, User, Game, Cinema HDRi, and Game HDRi each produced the same code across two consecutive reads. Standard and Rec.709 were observed once during this session. Other advertised values `0x1C`, `0x1D`, and `0x23` remain raw codes because their names have not been confirmed. Other BenQ models also retain raw display-mode codes until individually validated. The KDE HDR toggle changes desktop HDR/WCG state; it does not select an HDR or HDRi mode in the monitor OSD. Unverified vendor features such as scenario switching, audio equalizer, cloud sync, and timers are not exposed. Selecting an input that is not connected may blank the display.

Common brightness, contrast, volume, and mute controls are queried on detected BenQ displays when their DDC/CI responses expose those features. Model-specific mappings remain isolated to the EW270Q until tested on other hardware.

## Install on CachyOS or Arch Linux

Enable DDC/CI in the monitor's on-screen display (OSD), then install the runtime dependencies and download the latest package from GitHub Releases:

```sh
sudo pacman -S --needed qt6-base ddcutil
curl -fLO https://github.com/antonysamuel/benq-monitor-control/releases/latest/download/benq-monitor-control-0.6.0-1-x86_64.pkg.tar.zst
sudo pacman -U ./benq-monitor-control-0.6.0-1-x86_64.pkg.tar.zst
```

## Install on Ubuntu or Debian

Download `benq-monitor-control_0.6.0_amd64.deb` from [GitHub Releases](https://github.com/antonysamuel/benq-monitor-control/releases/latest), then install it with APT so dependencies are resolved:

```sh
sudo apt install ./benq-monitor-control_0.6.0_amd64.deb
```

The release package targets 64-bit (`amd64`) Debian/Ubuntu systems with Qt 6 packages available from the enabled repositories.

## Install on Fedora

Download `benq-monitor-control-0.6.0-1-x86_64.rpm` from [GitHub Releases](https://github.com/antonysamuel/benq-monitor-control/releases/latest), then install it with DNF:

```sh
sudo dnf install ./benq-monitor-control-0.6.0-1-x86_64.rpm
```

The RPM is built on Fedora and targets 64-bit Fedora systems. openSUSE and other RPM-based distributions are not separately validated; use the source-build instructions below if the Fedora RPM's dependencies do not match your distribution.

See [GitHub Releases](https://github.com/antonysamuel/benq-monitor-control/releases) for the latest packages and release notes. Launch **BenQ Monitor Control** from your application menu or run:

```sh
benq-monitor-control
```

Run the app as your regular user, not as root. If the monitor is not detected, check `ddcutil detect`, confirm DDC/CI is enabled in the OSD, and verify your account can access the Linux I²C device. The legacy `ew270q-control` command remains available as a compatibility alias when installed from the package.

## Build from source

For Ubuntu or Debian, install the build tools and dependencies, clone the repository, and build with qmake:

```sh
sudo apt install build-essential qt6-base-dev qt6-base-dev-tools ddcutil
git clone https://github.com/antonysamuel/benq-monitor-control.git
cd benq-monitor-control
qmake6 benq-monitor-control.pro
make -j"$(nproc)"
./benq-monitor-control
```

On CachyOS/Arch, install `base-devel`, `qt6-base`, and `ddcutil`; on Fedora, install `gcc-c++`, `make`, `qt6-qtbase-devel`, and `ddcutil`. Then use the same qmake and make commands above. A Fedora qmake executable may be named `qmake-qt6` instead of `qmake6`.

To build and install the Arch package from source instead:

```sh
cd packaging
makepkg -si
```

## DDC/CI, privacy, and desktop integration

Monitor communication is local through `ddcutil`; the application does not send monitor data over the network. Opening the app and refreshing only read monitor values. A monitor setting is written only when you change a control or apply a profile. Saved profiles are stored locally in the Qt application configuration directory as `profiles.json`.

The tray and launch-at-login options are in **Desktop integration**. The tray option requires a desktop environment with a system tray and is off by default. KDE HDR/WCG controls require a compatible display, KDE Plasma on Wayland, and `kscreen-doctor`.

## Uninstall

Remove the application with the package manager used to install it:

```sh
# CachyOS / Arch Linux
sudo pacman -Rns benq-monitor-control

# Ubuntu / Debian
sudo apt remove benq-monitor-control

# Fedora
sudo dnf remove benq-monitor-control
```

Saved profiles are kept. To permanently remove the current and legacy app settings as well, run:

```sh
rm -r -- "$HOME/.config/BenQ Linux Tools/BenQ Monitor Control" \
  "$HOME/.config/BenQ Linux Tools/EW270Q Control"
```

Uninstalling the application or deleting its local profiles does not change the monitor's current settings.

## Tests

Run the monitor data tests:

```sh
mkdir -p build-tests
cd build-tests
qmake6 ../tests/test_monitor.pro
make
./test-monitor
```

The monitor integration test expects an attached EW270Q and reads DDC/CI values without changing monitor settings. Other models have not been integration-tested. Build and run the window test with:

```sh
mkdir -p build-integration
cd build-integration
qmake6 ../tests/test_window.pro
make
QT_QPA_PLATFORM=offscreen ./test-window
```

KScreen has no live output list in offscreen mode, so use a Plasma Wayland session to exercise desktop HDR output discovery.

## License

This project is released under the [MIT License](LICENSE).