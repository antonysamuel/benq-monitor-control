# BenQ Monitor Control

BenQ Monitor Control is a native Qt 6 application for controlling BenQ monitors from Linux with DDC/CI and `ddcutil`. It is designed for CachyOS and Arch Linux, and provides a desktop interface, system-tray controls, and local monitor profiles.

> **Hardware support:** This application has been tested only with a **BenQ EW270Q** on CachyOS. Other BenQ monitors may work with the common DDC/CI controls, but have not been hardware-tested. EW270Q-specific controls are enabled only for the EW270Q; do not assume every feature works on every model.

![BenQ Monitor Control running on a BenQ EW270Q, showing picture controls and the monitor's Visual Optimizer](assets/images/Screenshot_20261231_163811.png)

## Features

- Adjust monitor brightness, contrast, gamma, sharpness, color saturation, and display scaling.
- Change EW270Q color temperature (5000 K, 6500 K, 9300 K, or User 1) and RGB gain in User 1 mode.
- Control the EW270Q's built-in Visual Optimizer: Off, Brightness, or Brightness + Color. This uses the monitor's own sensor and does not require a Linux ambient-light sensor.
- Control supported monitor speaker volume and mute; choose advertised input, OSD, language, and display/audio modes where available.
- Save and apply local profiles for supported monitor controls.
- Use quick controls from the system tray, optionally keep the app running in the background, and optionally launch it at login.
- Toggle KDE Plasma HDR and wide-color-gamut output state on a compatible display while running Plasma on Wayland.
- Optionally automate brightness from a Linux IIO ambient-light sensor when one is available.

### EW270Q notes and limitations

The EW270Q's verified Visual Optimizer control uses DDC/CI VCP `0x81`: `0` means Off, `2` means Brightness, and `1` means Brightness + Color. The monitor's changing VCP `0xE1` sensor telemetry is read-only and displayed as raw hexadecimal because its units are undocumented. Host-side automatic brightness is separate and requires a Linux IIO sensor.

EW270Q color-temperature presets are verified, but monitor display-mode and audio-processing codes without confirmed names are shown as raw codes rather than guessed labels such as Rec.709, sRGB, Game, or HDRi. The KDE HDR toggle changes desktop HDR/WCG state; it does not select an HDRi mode in the monitor OSD. Unverified vendor features such as scenario switching, audio equalizer, cloud sync, and timers are not exposed. Selecting an input that is not connected may blank the display.

Common brightness, contrast, volume, and mute controls are queried on detected BenQ displays when their DDC/CI responses expose those features. Model-specific mappings remain isolated to the EW270Q until tested on other hardware.

## Install on CachyOS or Arch Linux

Enable DDC/CI in the monitor's on-screen display (OSD), then install the runtime dependencies and download the latest package from GitHub Releases:

```sh
sudo pacman -S --needed qt6-base ddcutil
curl -fLO https://github.com/antonysamuel/benq-monitor-control/releases/latest/download/benq-monitor-control-0.5.0-1-x86_64.pkg.tar.zst
sudo pacman -U ./benq-monitor-control-0.5.0-1-x86_64.pkg.tar.zst
```

See [GitHub Releases](https://github.com/antonysamuel/benq-monitor-control/releases) for the package and release notes. Launch **BenQ Monitor Control** from your application menu or run:

```sh
benq-monitor-control
```

Run the app as your regular user, not as root. If the monitor is not detected, check `ddcutil detect`, confirm DDC/CI is enabled in the OSD, and verify your account can access the Linux I²C device. The legacy `ew270q-control` command remains available as a compatibility alias when installed from the package.

## Build from source

Install the build tools and dependencies, clone the repository, and build with qmake:

```sh
sudo pacman -S --needed base-devel qt6-base ddcutil
git clone https://github.com/antonysamuel/benq-monitor-control.git
cd benq-monitor-control
qmake6 benq-monitor-control.pro
make -j"$(nproc)"
./benq-monitor-control
```

To build and install the Arch package from source instead:

```sh
cd packaging
makepkg -si
```

## DDC/CI, privacy, and desktop integration

Monitor communication is local through `ddcutil`; the application does not send monitor data over the network. Opening the app and refreshing only read monitor values. A monitor setting is written only when you change a control or apply a profile. Saved profiles are stored locally in the Qt application configuration directory as `profiles.json`.

The tray and launch-at-login options are in **Desktop integration**. The tray option requires a desktop environment with a system tray and is off by default. KDE HDR/WCG controls require a compatible display, KDE Plasma on Wayland, and `kscreen-doctor`.

## Uninstall

Remove the package and dependencies that Pacman no longer needs:

```sh
sudo pacman -Rns benq-monitor-control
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