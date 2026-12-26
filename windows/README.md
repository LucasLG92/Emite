# Emite · Windows 10/11 x64

[English](#english) · [Español](#español) · [GitHub Actions](https://github.com/LucasLG92/Emite/actions/workflows/windows.yml)

## English

### In development on main

- Use the sun and moon next to Emite to switch between light and dark Obsidian, even during a session. The choice is saved on this PC. Use Tab to focus the selected theme or source, then use the arrow keys to change it. Choosing a source type leaves capture off until you confirm.
- **Choose window** or **Choose screen** opens the picker. For windows, type part of the title to filter. Press ↓ to select the first match. Changing the query clears your selection. Select the exact source to enable **Share**. Refreshing clears the selection. **F1** opens the shortcut guide.
- **Privacy** hides your screen. **Freeze** holds the last frame. Both pause stream audio and preserve your mute preference. Windows manages Miracast sound separately.

- **Zoom area** opens a 3 × 3 grid. Choose a tile to magnify that area. The highlighted square shows your current position. In the main window or Mini, use `Ctrl + Shift + arrows` to move, `Ctrl + Shift + Home` to center and `Ctrl + Shift + Z` to toggle zoom. Freeze and Privacy lock the area. A new source starts at 1×.
- **Screen zoom** reads only the selected rectangle. Window sharing still captures the selected window alone. Emite checks for viewers four times per second while waiting and twice a second during freeze or privacy.

- **Live usage** below the QR shows Emite and its active encoder together. CPU is a share of the whole computer. RAM adds the working sets of both processes, which can count shared pages twice.
- **Take a break** stops downloads on this device. **Rejoin live** reconnects while the invitation remains valid. With video, **Go live** reloads the live feed after a delay.

- **Manage access** (`Ctrl + Shift + L`) enlarges the invitation. **Renew link** replaces the QR and invalidates the old link. **Close access** disconnects browser viewers while keeping a connected display active. Use **Create new link** to invite another group. Previously delivered video may still play briefly. Use Privacy before displaying sensitive content.
- **Still slides** that require resizing or zoom can reuse the last JPEG. Emite checks the complete image before skipping conversion. Moving content automatically returns to normal processing.
- **Exercise timer** (`Ctrl + Shift + T`) displays a countdown of 1–90 minutes in place of your screen. The encoded stream stays muted. When time runs out, press **Show** to resume. **End timer** returns to the privacy card. Allow for playback delay on receivers. Windows still routes Miracast audio independently.
- **Share by link with audio** starts the encoder when the first player requests video. After 30 seconds without media requests, Emite releases the encoder and audio input. The same invitation works again while the session is open. The next viewer may wait a few seconds. A muted or paused video in a hidden tab disconnects after 15 seconds. Background listening and picture-in-picture stay active.
- **Eco mode** limits capture to 5 fps for slides and text. Toggle it before or during a presentation with the button, or press `Ctrl + Shift + E` while presenting. Both modes reduce the capture rate on still images. The rate next to the timer measures successful captures on your PC. Receiver playback may differ.
- **Mute stream** or `Ctrl + Shift + A` silences encoded audio without hiding video if you started with system audio. The mute setting survives Freeze and Privacy. Windows controls Miracast audio separately.
- **Share by link without audio** waits for the first viewer. Capture pauses after five seconds without frame requests and resumes on demand. A background tab stops requesting frames. Anyone with the link can restart viewing until you stop the session. Use Privacy for sensitive material.

### Stable downloads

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

### En desarrollo en main

- Usa el sol y la luna junto a Emite para elegir Obsidian claro u oscuro, incluso durante la emisión. El tema se guarda en este equipo. Pulsa Tab para llegar al tema o al tipo de fuente seleccionado y usa las flechas para cambiarlo. La captura sigue desactivada hasta que confirmes la fuente.
- **Elegir ventana** o **Elegir pantalla** abre el selector. Para buscar una ventana, escribe parte del título y pulsa ↓ para seleccionar el primer resultado. Cambiar la búsqueda borra la selección. Selecciona la fuente exacta para habilitar **Compartir**. Al actualizar la lista se borra la selección. **F1** abre la guía de atajos.
- **Privacidad** oculta la pantalla. **Congelar** mantiene la última imagen. Las dos opciones pausan el audio de la emisión y conservan tu ajuste de silencio. Windows gestiona por separado el sonido de Miracast.

- **Zona de zoom** abre una cuadrícula de 3 × 3. Elige la zona que quieres ampliar. El cuadrado iluminado indica la posición actual. En la ventana principal o en Mini usa `Ctrl + Mayús + flechas` para moverte, `Ctrl + Mayús + Inicio` para centrar y `Ctrl + Mayús + Z` para activar o desactivar el zoom. Congelar y Privacidad bloquean el encuadre. Una fuente nueva empieza a 1×.
- **Zoom de pantalla** lee solo el rectángulo seleccionado. Al compartir una ventana se sigue capturando únicamente esa ventana. Emite comprueba la actividad cuatro veces por segundo en espera y dos al congelar o activar Privacidad.

- **Consumo en directo** bajo el QR suma la actividad de Emite y del codificador activo. La CPU se expresa sobre el total del equipo. La RAM suma la memoria residente de los dos procesos y puede contar dos veces algunas páginas compartidas.
- **Descansar** detiene las descargas en este dispositivo. **Volver al directo** reconecta si la invitación sigue vigente. En vídeo, **Ir al directo** recarga la emisión si te has quedado atrás.

- **Gestionar acceso** (`Ctrl + Mayús + L`) amplía la invitación. **Renovar enlace** sustituye el QR e invalida el enlace anterior. **Cerrar acceso** desconecta a los espectadores web y mantiene la proyección en la pantalla conectada. Usa **Crear enlace nuevo** para invitar a otro grupo. El vídeo ya enviado puede seguir reproduciéndose unos segundos. Activa Privacidad antes de abrir información sensible.
- **Diapositivas estáticas**. Si hay que reducir la imagen o aplicar zoom, Emite comprueba todos los píxeles antes de reutilizar el último JPEG. Al detectar movimiento vuelve al procesamiento normal.
- **Temporizador de ejercicio** (`Ctrl + Mayús + T`) muestra una cuenta atrás de 1 a 90 minutos en lugar de la pantalla y silencia el audio de la emisión. Al terminar, pulsa **Mostrar** para reanudar. **Quitar temporizador** vuelve a la tarjeta de privacidad. Puede haber unos segundos de retraso en los receptores. Windows sigue gestionando el sonido de Miracast por separado.
- **Compartir por enlace con audio** inicia el codificador cuando el primer reproductor solicita vídeo. Tras 30 segundos sin solicitudes multimedia, Emite libera el codificador y la captura de audio. El enlace sigue funcionando mientras la sesión esté abierta. Al volver, el vídeo puede tardar unos segundos en arrancar. El vídeo silenciado o en pausa se desconecta tras 15 segundos en una pestaña oculta. La escucha en segundo plano y el vídeo flotante siguen activos.
- **Modo Eco** limita la captura a 5 fps para diapositivas y texto. Usa el botón antes o durante la presentación, o pulsa `Ctrl + Mayús + E` mientras emites. Ambos modos reducen la frecuencia si la imagen no cambia. La cifra junto al temporizador indica las capturas por segundo en tu PC. La reproducción en el receptor puede variar.
- **Silenciar emisión** o `Ctrl + Mayús + A` silencia el audio codificado sin ocultar el vídeo si activaste el audio del sistema al empezar. Se conserva el silencio al congelar o usar Privacidad. Windows controla por separado el sonido de Miracast.
- **Compartir por enlace sin audio** espera al primer espectador. La captura se pausa tras cinco segundos sin peticiones de imagen y se reanuda al recibirlas. Una pestaña en segundo plano deja de solicitarlas. Cualquiera con el enlace puede volver a ver la emisión hasta que la detengas. Usa Privacidad para el contenido sensible.

### Descargas estables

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
