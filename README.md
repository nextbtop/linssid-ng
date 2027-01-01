# LinSSID-NG

> A modern, clean-slate C++20 and Qt6 Wi-Fi spectrum and channel analyzer for Linux.

![LinSSID-NG Screenshot](docs/screenshots/linssid-ng.png)

## About

**LinSSID-NG** is a modern, clean-slate C++20 and Qt6 Wi-Fi spectrum and channel analyzer for Linux — a spiritual successor inspired by Warren Severin's original **LinSSID** and **`chunmeng/linssid-ex`**, built from scratch without legacy Qt5, Qwt, or Boost dependencies.

- **Version:** `1.0.3`
- **License:** `GPL-3.0-or-later`
- **Repository:** https://github.com/nextbtop/linssid-ng

## Highlights

- **Tri-band spectrum coverage:** Interactive `2.4 GHz`, `5 GHz` (with **DFS** zone shading), and `6 GHz` (with **PSC** markers) `QPainter` overlap graphs covering **20 / 40 / 80 / 160 / 80+80 / 320 MHz** channel widths.
- **Direct 802.11 IE decoding:** Parses binary Information Elements directly from kernel `nl80211` scan data — **Wi-Fi 4 / 5 / 6 / 6E / 7**, **WPA3-SAE / SAE-EXT-KEY / OWE / OWE Transition / PMF / H2E**, **Country**, **BSS Load** (station count & channel utilization), and **Router Model / Router Name** (from **WPS** and **Cisco CCX1** IEs).
- **Wayland-safe hybrid scanning:** The GUI never runs as root. Reads scan dumps unprivileged via `nl80211` `GET_SCAN`, triggers scans via **NetworkManager** or **`iwd`** D-Bus, and offers an optional tiny Polkit helper (`linssid-ng-scan-helper`) for rapid 1–2 s active scans or non-NM setups.
- **Pure Qt6 Widgets UI:** Crisp HiDPI rendering, pill-style **START / STOP** toggle with tinted vector icons, filterable AP table with inline signal bars, embedded **IEEE OUI vendor database** (~40.6k entries), saved filter presets, and a collapsible **AP Inspector** drawer with a raw 802.11 IE tree.
- **Signal-over-Time chart:** Configurable `2 / 5 / 15 min` rolling history with missed-beacon gap handling, right-gutter ESSID labels, hover crosshair, and bidirectional table/chart/Inspector click sync.
- **Export & Diagnostics:** Atomic **CSV**, **JSON**, and rolling **Replay Session** recording (with optional OUI-preserving BSSID anonymization for bug reports), sysfs `rfkill` detection, live interface hotplug handling, and **System / Light / Dark** themes.

## AP Inspector & 6 GHz Wi-Fi 7

Click any access point in the table or on a spectrum graph (or press `Ctrl+I`) to open the **AP Inspector** drawer for decoded PHY capabilities, cipher/AKM security details, BSS Load utilization, and the raw 802.11 Information Element tree:

![LinSSID-NG AP Inspector and 6 GHz Wi-Fi 7 Screenshot](docs/screenshots/linssid-ng-inspector.png)

## Installation

### Portable AppImage (Linux x86_64)

Download `LinSSID-NG-1.0.3-x86_64.AppImage` from [GitHub Releases](https://github.com/nextbtop/linssid-ng/releases), make it executable, and run it:

```bash
chmod +x LinSSID-NG-1.0.3-x86_64.AppImage
./LinSSID-NG-1.0.3-x86_64.AppImage
```

*(Note: AppImages run completely unprivileged using `nl80211 GET_SCAN` + NetworkManager/`iwd` D-Bus; install the native package if you also want the optional Polkit fast-scan helper.)*

### Ubuntu / Linux Mint / Debian (`.deb`)

Download the single universal `linssid-ng_1.0.3_amd64.deb` package from [GitHub Releases](https://github.com/nextbtop/linssid-ng/releases). It is built on Debian 12 (Bookworm) for broad forward compatibility across modern 64-bit (`amd64`) distributions with Qt 6.4+:

- **Ubuntu 24.04 LTS, Ubuntu 26.04 LTS**, and derivatives (**Linux Mint 22.x / 23.x**, Pop!_OS 24.04+, Zorin OS, etc.)
- **Debian 12 (Bookworm), Debian 13 (Trixie)**, and derivatives (LMDE 6/7, MX Linux 23+, etc.)

Double-click the downloaded `.deb` to open it in your Software Manager (GDebi, Discover, or GNOME Software), or install it from a terminal:

```bash
sudo apt install ./linssid-ng_1.0.3_amd64.deb
```

Required Qt6 and `libnl` runtime libraries are installed automatically, along with the desktop menu icon and optional **Fast Active (Polkit)** helper.

> **Older releases:** Distributions such as **Ubuntu 22.04 LTS**, **Linux Mint 21.x**, or **Debian 11** ship Qt 6.2 or no Qt6 and cannot install this `.deb` — please use the [Portable AppImage](#portable-appimage-linux-x86_64) instead.

### Arch Linux / CachyOS

#### Pre-built native package (recommended — zero compiling)

Download `linssid-ng-1.0.3-1-x86_64.pkg.tar.zst` from [GitHub Releases](https://github.com/nextbtop/linssid-ng/releases) and install it with `pacman`:

```bash
sudo pacman -U linssid-ng-1.0.3-1-x86_64.pkg.tar.zst
```

This installs the native binary, desktop menu entry, icon, and optional **Fast Active (Polkit)** helper directly. An AUR-ready `linssid-ng-bin` recipe is also maintained in [packaging/arch-bin/PKGBUILD](packaging/arch-bin/PKGBUILD).

#### Build from source (`PKGBUILD`)

```bash
cd packaging/arch
makepkg -si
```

### Build from Source

#### Dependencies

- **Arch Linux / CachyOS:**
  ```bash
  sudo pacman -S --needed base-devel cmake ninja pkgconf qt6-base qt6-svg libnl
  ```
- **Ubuntu 24.04+:**
  ```bash
  sudo apt-get update && sudo apt-get install -y \
    build-essential cmake ninja-build pkg-config \
    qt6-base-dev qt6-base-dev-tools libqt6svg6-dev \
    libnl-3-dev libnl-genl-3-dev
  ```
- **Fedora:**
  ```bash
  sudo dnf install -y \
    gcc-c++ cmake ninja-build pkgconf-pkg-config \
    qt6-qtbase-devel qt6-qtsvg-devel libnl3-devel
  ```

#### Build & Test

```bash
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
```

For debug and sanitizer builds:

```bash
cmake --preset debug -DLINSSID_NG_WARNINGS_AS_ERRORS=ON
cmake --build --preset debug
ctest --preset debug --output-on-failure

cmake --preset asan -DLINSSID_NG_WARNINGS_AS_ERRORS=ON
cmake --build --preset asan
ctest --preset asan --output-on-failure
```

## Usage & CLI Options

```bash
linssid-ng                                                        # Launch GUI (live scanning)
linssid-ng --replay tests/fixtures/sample_triband_session.json    # Open sample tri-band Wi-Fi 7 capture
linssid-ng --list-interfaces                                      # List detected wireless interfaces (headless)
linssid-ng --scan-once [iface]                                    # Dump cached nl80211 scan results (headless)
linssid-ng --version                                              # Print version
linssid-ng --help                                                 # Show CLI help
```

### Keyboard Shortcuts

| Shortcut | Action |
|---|---|
| `F5` | Start / Stop live scanning |
| `Ctrl+R` | Trigger single scan |
| `Ctrl+F` | Focus search filter |
| `Ctrl+I` | Toggle AP Inspector drawer |
| `Ctrl+1..4` | Switch graph tabs (`2.4` / `5` / `6 GHz` / `Time`) |
| `Ctrl+O` | Open replay session JSON |
| `Ctrl+S` | Save replay session JSON |
| `Ctrl+Shift+C` | Export filtered table to CSV |
| `Ctrl+Shift+J` | Export snapshot to JSON |
| `Ctrl+L` | Clear AP table & history |
| `Esc` | Clear selection |
| `F1` | Keyboard shortcuts dialog |

## Architecture & Security

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the module diagram, privilege-separation design, frequency-first tri-band channel math, and binary 802.11 IE decoder overview.

## Credits & License

- Inspired by Warren Severin's original **LinSSID** and **`chunmeng/linssid-ex`**.
- Created with **Gemini Neon**.
- Licensed under the **GNU General Public License v3.0 or later** (`GPL-3.0-or-later`). See [LICENSE](LICENSE) for full terms.
