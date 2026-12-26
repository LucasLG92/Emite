<p align="center"><strong>English</strong> &nbsp; / &nbsp; <a href="docs/README.es.md">Español</a> &nbsp; · &nbsp; <a href="https://github.com/LucasLG92/Emite/actions/workflows/arch.yml"><img src="https://github.com/LucasLG92/Emite/actions/workflows/arch.yml/badge.svg?branch=main" alt="Arch Linux"></a> <a href="https://github.com/LucasLG92/Emite/actions/workflows/windows.yml"><img src="https://github.com/LucasLG92/Emite/actions/workflows/windows.yml/badge.svg?branch=main" alt="Windows"></a></p>

<p align="center"><img src="docs/img/emite-en.svg" width="100%" alt="Emite for Windows and Arch Linux · One presentation on a laptop, display and phone"></p>

# Emite · Screen sharing for Windows and Arch Linux

Show one window on the classroom display and keep your notes on your laptop. Emite works with **Miracast, Google Cast and AirPlay** receivers. No projector? Students can scan a **QR code** and follow along in a browser on the same network.

## Stable downloads · [v0.9.20](https://github.com/LucasLG92/Emite/releases/tag/v0.9.20)

| [Arch Linux and CachyOS](#installation) | [Windows 10 and 11 x64](windows/README.md#english) |
|:---:|:---:|
| [**Download · .pkg.tar.zst**](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-x86_64.pkg.tar.zst) | [**Installer · EXE**](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64-Setup.exe) · [Portable ZIP](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64.zip) |

[Linux guide](docs/guide.md) · [Windows guide](windows/README.md#english) · [Compatibility](#compatibility)

<details>
<summary>Verify downloads and get the source code</summary>

[SHA-256 · Arch](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-SHA256SUMS?download=1) · [SHA-256 · ZIP](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/SHA256SUMS) · [SHA-256 · EXE](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64-Setup.exe.sha256) · [Arch source](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-source.tar.gz)

</details>

## Obsidian · Preview from `main`

Use the sun and moon to switch themes without interrupting a session. Emite remembers your choice. These screenshots show the development build with simulated receivers. **Stable v0.9.20 does not include this redesign.**

| Windows · Dark | Arch Linux · Light |
|:---:|:---:|
| ![Window and destination picker on Windows with dark Obsidian](docs/img/windows-en.png) | ![Emite on Arch Linux with light Obsidian and simulated receivers](docs/img/inicio.png) |

- **Pick a window.** On Windows, type part of a title to find it and confirm with **Share**. Use the arrow keys to change the theme or source type and press `F1` for shortcuts. In narrow Arch windows, **Revisar fuente** brings the source options into view.
- **Highlight a detail.** Choose one of nine zoom areas. With Emite in focus, use `Ctrl + Shift + arrows` to move and `Ctrl + Shift + Home` to recenter. Use **Privacy** to hide sensitive content.
- **Control the presentation.** **Freeze** holds the last frame and pauses stream audio. On Windows, the zoom, pause and privacy icons change with the available action. A check mark confirms that you copied the link.
- **Watch in a browser.** **Take a break** stops downloads on your device. **Rejoin live** returns to the session. If the video falls behind, **Go live** reconnects to the latest feed.

<details>
<summary>Try the development build and check resource usage</summary>

Open the latest successful [Windows](https://github.com/LucasLG92/Emite/actions/workflows/windows.yml?query=branch%3Amain) or [Arch Linux](https://github.com/LucasLG92/Emite/actions/workflows/arch.yml?query=branch%3Amain) run. Under **Artifacts**, look for `Emite-Windows-x64` or `Emite-Arch-x86_64`. To compile from source, see [Build](#build).

Windows shows CPU and RAM below the QR code. On Arch Linux, diagnostics indicate when the link encoder is asleep. Muted video in a hidden browser tab sleeps after 15 seconds and resumes when you return. A manual pause waits for you to rejoin.

</details>

## Start sharing on Windows

1. Run the installer and open **Emite** from Start. For the portable edition, extract the full ZIP and run `Emite.exe`.
2. Select **Share by link** or a receiver, then **One window** or **Full screen**. Optional system audio includes notifications.
3. Click **Start sharing** in the stable release or **Choose window** / **Choose screen** on `main`. Select the source and confirm. Show the QR code or use **Copy link**.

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

| Destination | Arch Linux / CachyOS | Windows 10 / 11 |
|---|---|---|
| **Miracast** | NetworkManager with Wi-Fi Direct or a compatible LAN receiver | Connect with `Win + K`, select **Extend**, then refresh displays in Emite |
| **Google Cast** | Local network. Tab mirroring fallback requires Chrome | Discover or enter an IP address. Requires H.264 over HLS |
| **AirPlay** | Features and authentication depend on the receiver | Classic video only. No pairing, PIN or AirPlay 2 mirroring |
| **Browser** | QR or link with a four-digit PIN | QR or direct link. Unmute in the player for audio |

**Miracast audio on Windows** follows the Windows audio output. Muting the web stream may leave the wireless display audible.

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
