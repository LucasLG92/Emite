[Emite](../README.md) · **English** / [Español](USO.md)

# Emite user guide

[Install Emite](../README.md#installation) on Arch Linux or CachyOS. Open **Emite** from the app menu or run `emite`. The labels below match the Spanish controls in the screenshots.

## Share a window or screen

On `main`, the stable **Empezar a compartir** button reads **Elegir ventana** or **Elegir pantalla**. In a narrow window, **Revisar fuente** scrolls to the source and audio options first. Confirm the capture in your desktop portal.

1. Enable screen sharing on the board or TV. For Miracast over Wi-Fi Direct, keep Wi-Fi on. For network receivers, connect both devices to the same LAN.
2. Select the receiver under **Dispositivos cercanos**. Open **Ajustes** to change the video profile or frame rate before starting.
3. Choose **Una ventana** for a window or **Pantalla completa** for the whole screen. **Compartir audio del sistema** includes sound from all apps.
4. Click **Empezar a compartir**. Confirm the source in the desktop picker and accept any connection prompt on the display.
5. Click **Detener emisión** to end both projection and browser access.

Plasma also offers virtual screens in the full-screen picker. A 3840 × 2160 capture scales to 1080p for normal Google Cast playback or 720p in compatibility mode.

## Invite students by QR code

For browser-only sessions, select **Compartir por enlace** instead of a display. For a live board session, turn on **Acceso para el alumnado** before or during projection.

- Connect viewers to the same trusted IPv4 network. Use **Copiar enlace corto** or scan the QR code. The main entry page asks for the four-digit PIN. Use the address Emite shows, usually `pz.local:8787` where supported.
- Select **Mostrar QR en la pantalla** to put the invitation on the board. **Volver al contenido** restores the presentation. Connected browsers keep showing the content while the board displays the QR code.
- In the development build, opening the invitation page alone leaves the link encoder idle. Press **Reproducir** to start video and allow a few seconds for playback. After 30 seconds without video requests, Emite releases the link encoder. Viewers can reconnect with the same QR code while access remains active.
- In the development build, if playback stalls for 15 seconds, the player clears the image. Select **Volver a intentar** to reconnect. If the presenter ended the session, ask for a new invitation.
- Use **Copiar para VLC** to open the stream in VLC. For UFW, **Permitir acceso en esta red** requests a temporary exception for the interface, subnet and port.
- Switch off student access to continue on the board alone. Stopping the session expires the link, QR code and PIN and removes the temporary exception.

## Present from the mini toolbar

Press `Ctrl + Shift + M` to open **Mini**. Closing the toolbar restores the main window. The [keyboard shortcuts](../README.md#classroom-controls) work when an Emite window has focus.

- **Zoom 2×** enlarges the center without changing desktop resolution. Middle-click over Emite to toggle it. In builds from `main`, open the grid beside Zoom to choose a different area. Move with `Ctrl + Shift + arrows` or recenter with `Ctrl + Shift + Home`. Zoom is unavailable while paused or showing the QR code.
- **Congelar** holds the last available frame and mutes audio. If a frame cannot be held, the output shows a neutral card. Temporary HLS segments can contain the frozen frame. Choose **Reanudar** to resume or **Ocultar** to hide the frame.
- **Privacidad** shows a neutral card and mutes audio. Capture continues and buffered frames may still play. Verify the output before opening private material. Stop sharing if the AirPlay engine cannot hide the output.
- **Cambiar de ventana** is available for single-window Miracast and native Google Cast sessions without secondary viewers. Choose the new window in the portal and resume manually. Cancelling leaves the previous window paused. With multiple outputs, stop and start again.

Star a display to recognize it later. The star neither authenticates the receiver nor connects automatically. Emite stores preferences in `~/.config/emite/aula.ini` by default. Audio preferences are opt-in. Capture permissions, PINs and links are never saved there.

## Apple TV and AirPlay

Enable AirPlay and select **AirPlay · Red local** on the same IPv4 network. Confirm the capture source first, then enter the TV code in Emite if prompted. For UFW, the optional helper can request a temporary UDP exception for ports 60000–60010 scoped to the TV address.

Some boards use **AirPlay · Vídeo en directo**. Emite tries continuous video first and falls back to one-second segments. Check [Doubletake compatibility](https://github.com/omarroth/doubletake/blob/v0.6.0/docs/compatibility.md) for model-specific details.

## Troubleshooting

| Symptom | What to check |
|---|---|
| A network display is missing | Check that Avahi is running and the LAN allows mDNS and communication between clients. For Cast or AirPlay, try **Añadir por IP** with the address shown on the receiver. |
| Wi-Fi Direct fails | Check for a `wifi-p2p` device in `nmcli device status`. Use a compatible adapter with NetworkManager and `wpa_supplicant`. Check the board for a pending prompt. |
| A SMART board only shows a session code | Enable Miracast or Cast in the [SMART Mirror settings](https://support.smarttech.com/docs/software/smart-mirror/en/settings/default.cshtml). |
| Google Cast rejects the video | Try **Probar WebM a 720p** for VP8 at 30 fps. For Chrome fallback, install Google Chrome and python-gobject. Use **Abrir el vídeo en Chrome** to select a receiver manually when names overlap or discovery fails. |
| A browser lags behind the board | HLS buffers several seconds. The automatic link profile targets 4 Mb/s. Choose another bitrate before starting if needed. |

### Performance and logs

Open **Diagnóstico en directo** to inspect capture, encoding, CPU and memory. Video bitrate excludes audio and network overhead. The **Docente** battery option adapts the next session when unplugged. For NVIDIA, run `G_MESSAGES_DEBUG=Gnd emite` and look for `NVIDIA CUDA` and `nvh264enc`. CPU scaling can still feed NVENC when CUDA scaling is unavailable.

If a moving image stalls, click **Registrar un fallo de imagen** at that moment. Open **Ajustes de emisión → Diagnóstico → Abrir carpeta de registros**. The last ten attempts are kept under `$XDG_STATE_HOME/emite/emisiones`, normally `~/.local/state/emite/emisiones`, with samples every five seconds.

For direct Cast, compare `captura`, `codificados` and `bytes_socket`. For Chrome, inspect `CHROME` entries. For AirPlay, compare `enviados` with `feedback`. A value of `-1` means a measurement is unavailable. A static slide can stop producing capture buffers. Change slides and check the receiver directly to confirm playback.

Review logs and remove personal data, network addresses, links and codes before [reporting an issue](https://github.com/LucasLG92/Emite/issues).
