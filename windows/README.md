# Emite · Windows 10/11 x64

[English](#english) · [Español](#español) · [GitHub Actions](https://github.com/LucasLG92/Emite/actions/workflows/windows.yml)

## English

[Install Emite for Windows x64](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64-Setup.exe) and open it from Start.

[Download the portable ZIP](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64.zip). Extract the entire ZIP and open **Emite.exe**. Keep the runtime folder and QRCoder.dll next to the executable.

1. Choose **Share by link** or a wireless destination. Selecting Google Cast or AirPlay starts discovery. Use **Add by IP** to enter an address directly.
2. Select **One window** or **Full screen** and decide whether to share system audio. Check the summary at the bottom.
3. Click **Start sharing**, select the specific window or monitor and confirm with **Share**. Cancelling leaves capture off. During a session, use **Copy link** or open **Mini**.

**Settings** lets you change the language and local IPv4 address. Pick the network your audience can reach. Use 127.0.0.1 only for a test on the same PC.

| Destination | Steps |
|---|---|
| Share by link | Start sharing. Scan the code or copy the link. Viewers can unmute the player if system audio was enabled. |
| Google Cast | Select **Discover** or enter the receiver's private IPv4 address, optionally with a port. The default is 8009. The receiver must support live HLS with H.264. |
| AirPlay | Select **Discover** or enter an IPv4 address. The default port is 7000. This uses classic AirPlay video. Receivers requiring pairing, a PIN or AirPlay 2 mirroring are unsupported. |
| Miracast | Click **Win + K**, pick a wireless display and use **Extend** in Windows. Click **Refresh**, then choose the secondary display. Use a different monitor or window as the source. Stop Emite and disconnect in Windows when finished. |

**System audio** is off by default. It shares all sound from the default Windows output via WASAPI, including notifications. Choose the output before starting. Freeze and Privacy mute the encoded audio. On Miracast the physical audio route is controlled by Windows independently. The checkbox controls the web stream in this mode. Windows may continue playing system audio on the wireless display even during a pause.

**Switch sources (development build)** · Click **Change window** or **Change screen**, or press `Ctrl + Shift + W` in Emite or Mini. Privacy starts before the picker opens. Select another source of the same type, check its name and press **Show**. Cancelling leaves the previous source hidden. The link, QR code and receiver stay connected. If a capture blocks for 2.5 seconds, Emite also turns on Privacy. Wait for the source to respond or change it before resuming. Receivers may still play buffered content briefly.

Zoom, Freeze, Privacy, Stop and Mini use Ctrl + Shift + Z, F, P, S and M respectively in both the main window and Mini. Closing Mini restores the controls. Minimized windows pause capture. Some protected or accelerated windows can appear black.

Use a trusted private network. The invitation grants access to unencrypted HTTP. Keep the QR and URL private. If you share a whole monitor, move Emite off it. HLS uses temporary video segments and can lag by several seconds. Check the actual display before opening sensitive information. Stop ends the invitation. If a receiver cannot connect, check local network isolation, the selected interface and private network permissions.

## Español

[Instala Emite para Windows x64](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64-Setup.exe) y ábrelo desde Inicio.

[Descarga el ZIP portátil](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64.zip). Extrae todo el ZIP y abre **Emite.exe**. Conserva la carpeta runtime y QRCoder.dll junto al ejecutable.

1. Elige **Compartir por enlace** o un destino inalámbrico. Google Cast y AirPlay inician la búsqueda al seleccionarlos. Usa **Añadir por IP** para indicar una dirección directamente.
2. Elige **Una ventana** o **Pantalla completa** y decide si quieres compartir el audio. Comprueba el resumen inferior.
3. Pulsa **Empezar a compartir**, selecciona la ventana o pantalla concreta y confirma con **Compartir**. Si cancelas, la captura queda desactivada. Durante la emisión puedes **Copiar enlace** o abrir **Mini**.

En **Ajustes** puedes cambiar el idioma y la IPv4 local. Elige la red en la que esté el alumnado. Usa 127.0.0.1 solo para probar en el mismo PC.

| Destino | Pasos |
|---|---|
| Compartir por enlace | Empieza a compartir. Escanea el QR o copia el enlace. Si activaste el audio, cada espectador puede quitar el silencio del reproductor. |
| Google Cast | Pulsa **Buscar** o introduce la IPv4 privada del receptor con el puerto opcional. Se usa 8009 por defecto. El receptor debe admitir HLS en directo con H.264. |
| AirPlay | Pulsa **Buscar** o indica la IPv4. El puerto predeterminado es 7000. Se usa AirPlay de vídeo clásico. Los receptores que exigen vinculación, PIN o duplicación AirPlay 2 quedan fuera de esta edición. |
| Miracast | Pulsa **Win + K**, elige una pantalla inalámbrica y selecciona **Extender** en Windows. Pulsa **Actualizar** y selecciona la pantalla secundaria. Comparte otro monitor o una ventana. Al terminar, detén Emite y desconecta la pantalla en Windows. |

**Audio del sistema** empieza desactivado. Comparte todo el sonido de la salida predeterminada de Windows mediante WASAPI, incluidas las notificaciones. Elige la salida antes de empezar. Congelar y Privacidad silencian el audio codificado. En Miracast, Windows gestiona por separado el sonido de la pantalla física. La casilla controla el enlace web en ese modo. El audio del sistema puede seguir sonando en la pantalla inalámbrica durante la pausa.

**Cambiar de fuente (versión en desarrollo)** · Pulsa **Cambiar de ventana** o **Cambiar de pantalla**, o usa `Ctrl + Mayús + W` en Emite o Mini. La privacidad se activa antes de abrir el selector. Elige otra fuente del mismo tipo, revisa su nombre y pulsa **Mostrar**. Si cancelas, la fuente anterior queda oculta. Se conservan el enlace, el QR y la conexión al receptor. Si la captura se bloquea durante 2,5 segundos, Emite también activa Privacidad. Espera a que la fuente responda o cámbiala antes de reanudar. El receptor puede reproducir unos segundos de contenido ya enviado.

En la ventana principal y en Mini, Ctrl + Mayús + Z, F, P, S y M controlan Zoom, Congelar, Privacidad, Detener y Mini. Cierra Mini para restaurar la ventana. Minimizar la ventana compartida pausa la captura. Algunas ventanas protegidas o con aceleración gráfica pueden verse negras.

Usa una red privada de confianza. La invitación permite acceder a la emisión por HTTP sin cifrar. Protege el enlace y el QR. Si compartes un monitor entero, mueve Emite fuera de él. HLS usa segmentos temporales y puede acumular varios segundos de retraso. Comprueba la pantalla antes de abrir información sensible. Detener caduca la invitación. Si falla la conexión, revisa el aislamiento de la red, la interfaz elegida y los permisos de red privada.

![Mini · Emite para Windows](https://raw.githubusercontent.com/LucasLG92/Emite/main/docs/img/windows-mini.png)

## Build / Compilación

Windows x64 · .NET Framework 4.8 · Python 3.12 x64 with pip / con pip

```powershell
./windows/build.ps1
```

[Source / Código fuente](https://github.com/LucasLG92/Emite/tree/main/windows) · [GPL](https://github.com/LucasLG92/Emite/blob/main/COPYING) · [QRCoder](QRCoder-LICENSE.txt) · [Python](https://www.python.org/downloads/release/python-31210/) · [PyAV / FFmpeg](https://github.com/PyAV-Org/PyAV) · [PyAudioWPatch](https://github.com/s0d3s/PyAudioWPatch) · [PyChromecast](https://github.com/home-assistant-libs/pychromecast) · [hls.js](https://github.com/video-dev/hls.js)

The package includes the runtime and dependency notices. El paquete incluye el entorno de ejecución y los avisos de las dependencias.
