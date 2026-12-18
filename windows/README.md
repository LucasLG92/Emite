# Emite · Windows 10/11 x64

[English](#english) · [Español](#español) · [GitHub Actions](https://github.com/LucasLG92/Emite/actions/workflows/windows.yml)

## English

Extract the entire ZIP and open **Emite.exe**. Keep the runtime folder and QRCoder.dll next to the executable. Pick a window or monitor, the local IPv4 address reachable by your audience and a destination. Use 127.0.0.1 only to test on the same PC.

| Destination | Steps |
|---|---|
| QR / Web | Start sharing. Scan the code or copy the link. Viewers can unmute the player if system audio was enabled. |
| Google Cast | Select **Discover** or enter the receiver's private IPv4 address, optionally with a port. The default is 8009. The receiver must support live HLS with H.264. |
| AirPlay | Select **Discover** or enter an IPv4 address. The default port is 7000. This uses classic AirPlay video. Receivers requiring pairing, a PIN or AirPlay 2 mirroring are unsupported. |
| Miracast | Click **Win + K**, pick a wireless display and use **Extend** in Windows. Click **Refresh**, then choose the secondary display. Use a different monitor or window as the source. Stop Emite and disconnect in Windows when finished. |

**System audio** is off by default. It shares all sound from the default Windows output via WASAPI, including notifications. Choose the output before starting. Freeze and Privacy mute the encoded audio. On Miracast the physical audio route is controlled by Windows independently. The checkbox controls the web stream in this mode. Windows may continue playing system audio on the wireless display even during a pause.

Zoom, Freeze, Privacy, Stop and Mini use Ctrl + Shift + Z, F, P, S and M respectively in the main window. Closing Mini restores the controls. Minimized windows pause capture. Some protected or accelerated windows can appear black.

Use a trusted private network. The invitation grants access to unencrypted HTTP. Keep the QR and URL private. If you share a whole monitor, move Emite off it. HLS uses temporary video segments and can lag by several seconds. Check the actual display before opening sensitive information. Stop ends the invitation. If a receiver cannot connect, check local network isolation, the selected interface and private network permissions.

## Español

Extrae todo el ZIP y abre **Emite.exe**. Conserva la carpeta runtime y QRCoder.dll junto al ejecutable. Elige la ventana o pantalla, la dirección IPv4 local que puedan alcanzar tus espectadores y un destino. Usa 127.0.0.1 solo para probar en el mismo PC.

| Destino | Pasos |
|---|---|
| QR / Web | Empieza a compartir. Escanea el QR o copia el enlace. Si activaste el audio, cada espectador puede quitar el silencio del reproductor. |
| Google Cast | Pulsa **Buscar** o introduce la IPv4 privada del receptor con el puerto opcional. Se usa 8009 por defecto. El receptor debe admitir HLS en directo con H.264. |
| AirPlay | Pulsa **Buscar** o indica la IPv4. El puerto predeterminado es 7000. Se usa AirPlay de vídeo clásico. Los receptores que exigen vinculación, PIN o duplicación AirPlay 2 quedan fuera de esta edición. |
| Miracast | Pulsa **Win + K**, elige una pantalla inalámbrica y selecciona **Extender** en Windows. Pulsa **Actualizar** y selecciona la pantalla secundaria. Comparte otro monitor o una ventana. Al terminar, detén Emite y desconecta la pantalla en Windows. |

**Audio del sistema** empieza desactivado. Comparte todo el sonido de la salida predeterminada de Windows mediante WASAPI, incluidas las notificaciones. Elige la salida antes de empezar. Congelar y Privacidad silencian el audio codificado. En Miracast, Windows gestiona por separado el sonido de la pantalla física. La casilla controla el enlace web en ese modo. El audio del sistema puede seguir sonando en la pantalla inalámbrica durante la pausa.

En la ventana principal, Ctrl + Mayús + Z, F, P, S y M controlan Zoom, Congelar, Privacidad, Detener y Mini. Cierra Mini para restaurar la ventana. Minimizar la ventana compartida pausa la captura. Algunas ventanas protegidas o con aceleración gráfica pueden verse negras.

Usa una red privada de confianza. La invitación permite acceder a la emisión por HTTP sin cifrar. Protege el enlace y el QR. Si compartes un monitor entero, mueve Emite fuera de él. HLS usa segmentos temporales y puede acumular varios segundos de retraso. Comprueba la pantalla antes de abrir información sensible. Detener caduca la invitación. Si falla la conexión, revisa el aislamiento de la red, la interfaz elegida y los permisos de red privada.

## Build / Compilación

Windows x64 · .NET Framework 4.8 · Python 3.12 x64 with pip / con pip

```powershell
./windows/build.ps1
```

[Source / Código fuente](https://github.com/LucasLG92/Emite/tree/main/windows) · [GPL](https://github.com/LucasLG92/Emite/blob/main/COPYING) · [QRCoder](QRCoder-LICENSE.txt) · [Python](https://www.python.org/downloads/release/python-31210/) · [PyAV / FFmpeg](https://github.com/PyAV-Org/PyAV) · [PyAudioWPatch](https://github.com/s0d3s/PyAudioWPatch) · [PyChromecast](https://github.com/home-assistant-libs/pychromecast) · [hls.js](https://github.com/video-dev/hls.js)

The package includes the runtime and dependency notices. El paquete incluye el entorno de ejecución y los avisos de las dependencias.
