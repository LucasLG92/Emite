<p align="center"><strong>English</strong> &nbsp; / &nbsp; <a href="docs/README.es.md">Español</a></p>

<p align="center"><img src="docs/img/emite-en.svg" width="100%" alt="Emite for Windows and Arch Linux · Share a window with a classroom display and a phone"></p>

<p align="center"><a href="https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64-Setup.exe"><strong>Download Windows x64 (.exe)</strong></a> &nbsp; · &nbsp; <a href="https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-x86_64.pkg.tar.zst"><strong>Download Arch Linux</strong></a> &nbsp; · &nbsp; <a href="https://github.com/LucasLG92/Emite/releases/tag/v0.9.20">Release notes</a></p>

# Emite · Screen sharing for Linux and Windows

Cast a single window to a classroom display over **Miracast, Google Cast or AirPlay**. Students can scan a QR code to follow along in their browsers without installing an app. No display in the room? Share directly over the local network.

| [Arch Linux and CachyOS](#installation) | [Windows 10 and 11 x64](windows/README.md#english) |
|:---:|:---:|
| ![Emite on Arch with simulated receivers](docs/img/inicio.png) | ![Emite on Windows with One window selected and system audio off](docs/img/windows-en.png) |
| [**Download · .pkg.tar.zst**](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-x86_64.pkg.tar.zst) | [**Installer · EXE**](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64-Setup.exe) · [Portable ZIP](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64.zip) |

[SHA-256 · Arch](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-SHA256SUMS?download=1) · [SHA-256 · ZIP](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/SHA256SUMS) · [SHA-256 · EXE](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64-Setup.exe.sha256) · [Arch source](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-source.tar.gz) · [Linux guide](docs/guide.md)

**Windows** · Run the installer and open Emite from the Start menu. For the portable version, extract the entire ZIP and open `Emite.exe`. Pick a destination and source side by side, then review the summary before sharing. During a session you can copy the link, show the QR code and switch to Mini. [Windows guide and compatibility limits](windows/README.md#english).

## Start a lesson on Linux

1. **Pick a destination.** Select a nearby display or choose **Compartir por enlace** for browser-only sharing.
2. **Choose what to show.** Select one window to keep your notes off the board. Confirm the capture in your desktop portal. If you enable audio, listeners hear sound from the entire computer.
3. **Invite the class.** Enable **Acceso para el alumnado** to show the QR code or share the address and four-digit PIN. You can close browser access while keeping the board live.

### Classroom controls

<p align="center"><img src="docs/img/mini.png" width="570" alt="Compact toolbar with zoom, freeze, privacy, stop and restore controls"></p>

| During a lesson | Control | Shortcut in Emite |
|---|---|---|
| Enlarge a formula | **Zoom 2×** magnifies the center. Click again to reset. | Middle-click or `Ctrl + Shift + Z` |
| Leave an exercise on screen | **Congelar** freezes the frame and mutes audio. | `Ctrl + Shift + F` |
| Hide the presentation | **Privacidad** shows a neutral card and mutes audio. | `Ctrl + Shift + P` |
| Keep controls within reach | **Mini** opens the compact toolbar. | `Ctrl + Shift + M` |
| End the session | **Detener** stops sharing. | `Ctrl + Shift + S` |

> [!IMPORTANT]
> Capture continues during a pause. Receivers may play buffered video for a few seconds. **Check the display before opening sensitive material.** Shortcuts work inside Emite and its mini toolbar. Available controls depend on the capture format and receiver.

## Compatibility

| Destination | What you need |
|---|---|
| **Miracast** | A Wi-Fi Direct adapter managed by NetworkManager, or a receiver that supports Miracast over LAN. |
| **Google Cast** | A shared local network. The tab mirroring fallback requires Google Chrome. |
| **AirPlay** | A compatible receiver on the local network. Authentication, audio and controls vary by model. |
| **Web browser** | An IPv4 LAN for HLS video over HTTP. In link-only mode, encoding starts when the first viewer connects. |

Use a trusted network. Keep the link and QR code within the class and keep the server off the public internet. Test your display before the lesson.

<details>
<summary><strong>Video profiles, performance and diagnostics</strong></summary>

Open settings with `Ctrl + ,`. The **Docente** profile reduces repeated frames where supported. Other options include power saving, video, low latency and manual settings. Diagnostics show process and encoder data when available.

<p align="center"><img src="docs/img/ajustes.png" width="760" alt="Video profile, frame rate, reconnection, battery and audio settings"></p>

Emite uses GTK 4, Libadwaita, PipeWire and GStreamer. Rust code controls frame pacing and bitrate. Depending on the hardware and negotiated format, Emite can use VA-API, NVENC or software encoding.

</details>

## Installation

**Arch Linux and CachyOS · x86_64 · Wayland**

You need PipeWire and a desktop portal. Use `xdg-desktop-portal-kde` on Plasma or `xdg-desktop-portal-gnome` on GNOME.

Save the [Emite 0.9.20 package](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-x86_64.pkg.tar.zst) and [emite-0.9.20-2-SHA256SUMS](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-SHA256SUMS?download=1) in the same folder. Open a terminal there and run

```bash
grep -F '  emite-0.9.20-2-x86_64.pkg.tar.zst' emite-0.9.20-2-SHA256SUMS | sha256sum -c - &&
  sudo pacman -U ./emite-0.9.20-2-x86_64.pkg.tar.zst
```

Open **Emite** from the app menu or run `emite`. The optional [network helper](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-network-helper-0.9.20-2-x86_64.pkg.tar.zst) handles temporary UFW exceptions. [Download the source archive](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-source.tar.gz).

If you already use the optional helper, upgrade both packages together with `sudo pacman -U ./emite-0.9.20-2-x86_64.pkg.tar.zst ./emite-network-helper-0.9.20-2-x86_64.pkg.tar.zst`. Confirm replacement of the previous packages.

## Build

On Arch Linux or CachyOS, install Git and `base-devel`, then run as a regular user.

```bash
git clone https://github.com/LucasLG92/Emite.git
cd Emite/packaging/arch
makepkg -s
```

The [Arch package recipe](packaging/arch/PKGBUILD) lists dependencies and runs the tests. To build just the core with those dependencies installed, run these commands from the repository root.

```bash
meson setup build --prefix=/usr --buildtype=release
meson compile -C build
meson test -C build --print-errorlogs
```

The core build leaves out the external AirPlay engine. Tests use synthetic sources and local connections. Check hardware compatibility on a real receiver.

## Contributing

Read the [troubleshooting guide](docs/guide.md#troubleshooting) before [opening an issue](https://github.com/LucasLG92/Emite/issues). Include your distribution, desktop, protocol, receiver model, steps and expected result. Remove access codes, network addresses and student information from logs and screenshots.

## Credits and licensing

Emite is an independent adaptation of [GNOME Network Displays 0.99.0](https://gitlab.gnome.org/GNOME/gnome-network-displays/-/commit/eba3ce5dada5f6065e77041c973e73e3c2886bfd). It retains the original author notices and [GPL license](COPYING). It is unaffiliated with the GNOME project.

- AirPlay uses [Doubletake 0.6.0](https://github.com/omarroth/doubletake) with [Emite patches](data/doubletake-0.6.0-emite-airplay.patch). Its licenses are in the [source archive](packaging/arch/doubletake-0.6.0.tar.gz).
- Browser playback uses [hls.js](https://github.com/video-dev/hls.js). See the [license notices](data/lan/LICENSE.hls.js).
- Product and protocol names belong to their respective owners.

[Third-party sources, credits and licenses (Spanish)](third_party/README.md)
