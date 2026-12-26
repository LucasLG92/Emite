[Emite](README.es.md) · [English](guide.md) / **Español**

# Guía de Emite

Emite comparte una pantalla o una ventana desde CachyOS. Detecta receptores Miracast, Google Cast y AirPlay, y puede crear una invitación para ver la emisión en un navegador.

En algunas pizarras, Emite selecciona **AirPlay · Vídeo en directo**. Elige la ventana y confirma el permiso temporal de red si KDE lo solicita. Emite intenta primero enviar vídeo continuo para reducir el retraso. Si la pizarra no empieza a reproducirlo, utiliza fragmentos de un segundo. La indicación «Reproduciendo en la pantalla» combina el estado del reproductor con la entrega de vídeo. El registro recoge los bytes enviados en modo continuo o los fragmentos servidos en el modo de respaldo. La opción **Acceso para el alumnado** habilita el acceso por QR y código para otros equipos.

## Controles de aula

- Marca la estrella junto a la pantalla para reconocerla al volver a detectarla. Es un distintivo, no autentica al receptor ni inicia conexiones. Los identificadores se almacenan como huellas en `$XDG_CONFIG_HOME/emite/aula.ini` (normalmente `~/.config/emite/aula.ini`). También se guardan perfil, calidad y fps. El audio solo se recuerda si se activa esa preferencia. No se guardan permisos de captura, PIN ni enlaces.
- **Ahorro con batería** adapta el perfil Docente al iniciar si el portátil se está descargando. Al volver a enchufarlo, la siguiente emisión recupera el perfil Docente. El resto de perfiles no cambian. La búsqueda de pantallas se pausa al minimizar el selector inicial.
- **Zoom 2×**: durante una emisión compatible, pulsa la rueda del ratón sobre la ventana de Emite o sobre la barra mini. El receptor verá el centro ampliado. En las compilaciones de `main`, usa la cuadrícula junto a Zoom para elegir otra zona. Muévete con `Ctrl + Mayús + flechas` y vuelve al centro con `Ctrl + Mayús + Inicio`. Otro clic central restablece la vista completa. También sirven el botón de zoom y `Ctrl+Mayús+Z`. No se cambia la resolución del escritorio ni se capturan clics de otras aplicaciones. El zoom se bloquea mientras hay una pausa o se proyecta el QR.
- **Congelar** (`Ctrl+Mayús+F`) mantiene la última imagen disponible y silencia el audio sin cerrar la conexión. Pulsa **Reanudar** o repite el atajo para volver al directo. **Ocultar** sustituye la imagen fija por la tarjeta de privacidad. Congelar no crea una captura independiente en disco. El vídeo HLS puede incluir la imagen fija en segmentos temporales almacenados en disco. Si aún no hay imagen en una salida o no es seguro conservarla, esa salida muestra la tarjeta neutra. Esto no bloquea el portátil. El zoom y la imagen fija requieren vídeo bruto en memoria de sistema; no se fuerzan copias de superficies gráficas opacas.
- **Privacidad** (`Ctrl+Mayús+P`) sustituye la imagen por una tarjeta neutra y silencia la salida de audio de Emite. El portal sigue capturando. El receptor puede reproducir unos segundos ya almacenados: comprueba la tarjeta antes de abrir material privado. La misma tecla reanuda. Si el motor externo de AirPlay no permite esta protección, utiliza **Detener**. La pausa no retira datos enviados antes ni sustituye a detener la emisión.
- **Mini** (`Ctrl+Mayús+M`) abre una barra compacta. El botón de restaurar o cerrar la barra vuelve a la ventana principal sin cortar. `Ctrl+Mayús+S` detiene. Los atajos son locales a las ventanas de Emite, no globales. En Plasma, el icono de bandeja durante la sesión permite abrir, entrar en mini, pausar o detener; solo la interfaz permite reanudar.
- **Cambiar de ventana** se ofrece al compartir una ventana por Miracast o Cast nativo sin espectadores secundarios. Emite pausa, vuelve a pedir autorización al portal y cambia la rama de vídeo sin reiniciar el receptor. Reanuda explícitamente. Si cancelas, la ventana anterior sigue en pausa. Si no se puede cambiar con seguridad, la emisión se detiene. Si hay otra salida, detén la emisión y elige otra fuente.
- Abre **Diagnóstico en directo** en la sesión para ver consumo del proceso (CPU respecto de un núcleo y RAM residente, no PSS ni memoria de GPU), captura y codificación, repeticiones detectadas, omisiones de la política de cadencia y calidad de red cuando hay datos. El motor externo puede no informar. En una invitación sin espectadores no se prepara el codificador hasta la primera solicitud autorizada de la lista de vídeo.

## Instalar en CachyOS

Descarga y verifica el paquete siguiendo las [instrucciones de instalación](README.es.md#instalación). Para instalarlo desde la carpeta de descarga, ejecuta

```bash
sudo pacman -U ./emite-0.9.20-2-x86_64.pkg.tar.zst
```

Abre **Emite** desde el menú de KDE. Si lo prefieres, ejecuta `emite` en una terminal.

## Compartir pantalla

En `main`, el botón **Empezar a compartir** de la versión estable se llama **Elegir ventana** o **Elegir pantalla**. Si falta espacio, **Revisar fuente** te lleva primero a las opciones de imagen y audio. Confirma la captura en el portal de tu escritorio.

1. Abre **Compartir pantalla** en la pizarra y comprueba que su receptor Miracast o Google Cast esté habilitado. En algunas SMART Board ese receptor está integrado en la aplicación de la propia pizarra.
2. Si usas Miracast por Wi‑Fi Direct, deja el Wi‑Fi del portátil encendido. Para Google Cast o Miracast por red local, conecta ambos equipos a la misma red.
3. Abre **Emite** y selecciona el destino en **Dispositivos cercanos**. Puedes cambiar la calidad de vídeo y los fotogramas en **Ajustes**.
4. Elige **Pantalla completa** o **Una ventana**. Si quieres incluir el sonido del equipo, activa **Compartir audio del sistema**. Pulsa **Empezar a compartir** y confirma la fuente en KDE. Si la pizarra muestra un aviso, acepta la conexión.
5. Pulsa **Detener emisión** para cerrar la sesión.

Con **Pantalla completa** también puedes crear una pantalla virtual en el selector de KDE, incluida la opción de 3840 × 2160. Google Cast reescala esa captura a 1080p en el perfil normal o a 720p en el perfil de compatibilidad.

Si la pizarra ofrece únicamente **un código de sesión de SMART Mirror**, tendrá que habilitar su receptor Miracast o Google Cast para aparecer. Consulta los [ajustes de SMART Mirror en la pizarra](https://support.smarttech.com/docs/software/smart-mirror/en/settings/default.cshtml).

## Apple TV y televisores con AirPlay

Activa AirPlay en el televisor y conéctalo a la misma red local IPv4 que el portátil. En Plasma (Wayland), abre Emite y selecciona su fila **AirPlay · Red local**. Elige **Pantalla completa** o **Una ventana** y pulsa **Empezar a compartir**. Confirma primero la ventana o pantalla en KDE. Si el televisor muestra un código, introdúcelo en Emite. El estado cambia a «Emisión en curso» cuando el motor empieza a enviar fotogramas. Puedes dejar una diapositiva quieta y pasar a la siguiente dentro de la misma sesión.

Si UFW está activo, instala `emite-network-helper` y autoriza la excepción que muestra KDE. El asistente abre temporalmente los puertos UDP 60000–60010 para la dirección del televisor mientras dure la sesión. La compatibilidad depende del receptor y de la versión de AirPlay. La [documentación de Doubletake](https://github.com/omarroth/doubletake/blob/v0.6.0/docs/compatibility.md) detalla los receptores probados por sus autores.

## Compartir por enlace

Conecta el portátil y los dispositivos que verán la emisión a la misma red local IPv4. Elige **Compartir por enlace**, selecciona la fuente y pulsa **Empezar a compartir**. Cuando la invitación esté activa, usa **Copiar enlace corto** o muestra el código QR para entrar directamente. La invitación usa `pz.local:8787` cuando la red admite ese nombre y el puerto está libre. Si abres la dirección principal, introduce el PIN de cuatro cifras que muestra Emite. El QR también funciona en dispositivos que necesitan conectarse por la IP local.

Para que otras personas puedan ver lo que proyectas en una pizarra o televisión, activa **Acceso para el alumnado** antes de empezar o durante la proyección. Emite muestra el QR, el código de cuatro cifras y el botón **Copiar enlace corto**. Quien esté en la misma red puede escanear el QR, abrir el enlace o introducir el código en la página de acceso. Puedes desactivar el interruptor en cualquier momento y seguir proyectando. En cada nueva emisión, tú decides cuándo abrir el acceso. Al detener la emisión se cierran ambos destinos. El enlace y el QR están disponibles desde el principio. En la versión en desarrollo, abrir la página no activa el codificador. Al pulsar **Reproducir**, el vídeo tarda unos segundos en prepararse. Si nadie solicita vídeo durante 30 segundos, Emite libera el codificador del enlace. Se puede volver a entrar con el mismo QR mientras el acceso siga activo.

Con el acceso activo, pulsa **Mostrar QR en la pantalla** para proyectar el QR, la dirección de entrada y el código de cuatro cifras en grande. Pulsa **Volver al contenido** para recuperar en directo la misma ventana o pantalla. Los navegadores que ya están conectados siguen viendo el contenido. Si desactivas **Acceso para el alumnado**, la proyección vuelve al contenido automáticamente.

Si usas UFW, pulsa **Permitir acceso en esta red** durante la emisión. La excepción está limitada a esa interfaz, subred y puerto. Al pulsar **Detener emisión** se retira la excepción y caducan el enlace, el código y el QR. Cada emisión genera su propia invitación. Para abrir el flujo de red en VLC, usa **Copiar para VLC**.

El reproductor usa HLS en la red local y acumula varios segundos de vídeo. En este modo, el perfil **Automático** usa un objetivo fijo de 4 Mb/s. Puedes elegir otro bitrate antes de iniciar la emisión.

En la versión en desarrollo, si la reproducción se atasca durante 15 segundos, el visor retira la imagen. Pulsa **Volver a intentar** para reconectar. Si se ha cerrado la sesión, pide una nueva invitación.

## Calidad de vídeo

Durante una emisión, Emite muestra el destino, la fuente y el protocolo. Las estadísticas se actualizan cada segundo e incluyen los FPS medidos, el bitrate de vídeo, la resolución codificada y el tiempo de emisión. El gráfico de bitrate muestra hasta 24 segundos. Las cifras proceden del emisor. El bitrate mide el vídeo y excluye el audio y la sobrecarga de red.

**Automático** empieza en 4 Mb/s y ajusta el objetivo durante la emisión. Reduce el bitrate cuando detecta congestión y lo recupera en pasos de 0,5 Mb/s tras varios segundos de tráfico estable. El intervalo habitual es de 1,5 a 8 Mb/s y se respeta el límite anunciado por el receptor Miracast.

Miracast usa los informes RTCP del receptor sobre pérdida y variación del retardo. Si dejan de llegar y se conoce la señal de la interfaz Wi-Fi, una señal débil puede provocar una reducción. Google Cast observa la cola de envío y las retransmisiones TCP. Solo aumenta el objetivo cuando hay suficientes datos para valorar el enlace y el codificador admite cambios durante la emisión.

Los perfiles de bitrate fijo siguen disponibles. **Estable** apunta a 4 Mb/s, **Equilibrada** a 6 Mb/s y **Alta** a 8 Mb/s. El caudal efectivo depende del codificador y de lo que se muestra en pantalla.

En **Ajustes → Vídeo → Perfil** (Ctrl+,) se elige y guarda el comportamiento para las siguientes emisiones:

- **Docente** (predeterminado): 30 fps de referencia; si se repite la misma captura reduce la cadencia de codificación a unos 15 fps y deja pasar inmediatamente una captura nueva.
- **Ahorro**: limita la codificación a unos 15 fps incluso con movimiento. Para diapositivas y lectura.
- **Equilibrado**: 30 fps, sin reducción de repeticiones.
- **Multimedia**: solicita 60 fps con mayor bitrate inicial.
- **Baja latencia**: solicita 60 fps y prioriza el fotograma más reciente antes de codificar si se acumula trabajo.
- **Personalizado**: muestra los ajustes manuales de calidad y fotogramas por segundo.

El filtrado adaptativo y la cola de baja latencia se aplican a Cast nativo y a Miracast si la pantalla permite omitir fotogramas. En caso contrario se respeta la cadencia fija del receptor. Los enlaces, AirPlay y el modo compatible conservan sus requisitos de cadencia. El modo automático se adapta al enlace cuando hay datos y el codificador permite cambiar el bitrate. Si faltan las etiquetas de captura, Docente no descarta fotogramas. Para receptores que necesiten cadencia fija, usa Equilibrado o Personalizado.

**Reintentar al perder la conexión** está desactivado inicialmente. Tras una desconexión de Miracast o Cast nativo durante la emisión, permite un único reintento tras cinco segundos si el receptor sigue siendo el mismo. Puedes cancelarlo. KDE vuelve a solicitar la captura; el enlace para el alumnado no se reactiva automáticamente.

Compilar desde las fuentes requiere `rustc` para la política de cadencia, sin dependencias Cargo.

En Personalizado, **Fotogramas por segundo** permite elegir 30 fps o 60 fps antes de conectar. En Miracast, 60 fps da prioridad al modo progresivo de 60 fps de mayor resolución hasta 1080p que anuncie la pizarra. Si el receptor carece de un modo compatible de 60 fps, Emite elige un modo progresivo de los anunciados, con preferencia por 30 fps o menos.

Emite prioriza la codificación H.264 con NVIDIA NVENC. Cuando GStreamer tiene disponible el escalador CUDA, la NVIDIA también cambia el tamaño y convierte el color. El vídeo conserva sus proporciones y pasa del escalador al codificador en memoria de GPU. El escalador requiere el componente [NVIDIA NVRTC](https://docs.nvidia.com/cuda/nvrtc/), que se puede instalar por separado.

Si el escalador CUDA no está disponible, Emite usa la CPU para preparar la imagen y conserva NVENC para codificarla. Para comprobar qué se está usando, ejecuta `G_MESSAGES_DEBUG=Gnd emite` y busca `NVIDIA CUDA` y `nvh264enc` al conectar.

## Si la pizarra no aparece o no conecta

- **Añadir por IP** permite elegir un receptor Google Cast o AirPlay en la red local IPv4 aunque falle la detección. Introduce la IP que muestra el dispositivo. Si utiliza un puerto distinto al habitual, puedes escribir la dirección como `192.168.1.40:8009`.
- **Miracast por Wi‑Fi Direct** usa un adaptador compatible gestionado por NetworkManager con `wpa_supplicant`. `nmcli device status` debe mostrar un dispositivo de tipo `wifi-p2p`.
- **Detección por red local** requiere `avahi-daemon` activo y una red que permita el descubrimiento mDNS entre los equipos. Algunas redes de invitados aíslan a sus clientes.
- **No se pudo establecer Wi-Fi Direct** indica que falló la negociación inicial de Miracast. Abre **Compartir pantalla** en la pizarra y revisa si muestra una solicitud de conexión.
- **Google Cast detrás de UFW**. Emite solicita autorización en KDE con el asistente `emite-network-helper`. La excepción se aplica temporalmente al único puerto de vídeo de la sesión, y el servidor HTTP solo entrega vídeo al receptor elegido.
- Google Cast envía H.264 en MP4 fragmentado. Si la pizarra rechaza el reproductor estándar, Emite conserva la fuente que ya elegiste en KDE y usa la duplicación de pestañas de Google Chrome. Chrome necesita estar instalado. Para los receptores descubiertos, Emite localiza el identificador del dispositivo e inicia la duplicación en un perfil temporal. Si hay dos dispositivos con el mismo nombre, la pizarra está ocupada o se añadió por IP, **Abrir el vídeo en Chrome** permite seleccionarla manualmente desde **Enviar pestaña**. El vídeo del perfil temporal permanece en el portátil hasta establecer la duplicación. El enlace para otros navegadores requiere activar **Acceso para el alumnado**. [Formatos admitidos por Google Cast](https://developers.google.com/cast/docs/media) · [Duplicación de pestañas en Chromium](https://chromedevtools.github.io/devtools-protocol/tot/Cast/#method-startTabMirroring)
- **Probar WebM a 720p** está disponible si Google Cast no puede preparar o reproducir el vídeo. Ese intento usa VP8 a 30 fps. **Reintentar** conserva el destino y vuelve a pedir la fuente en KDE. **Usar enlace** preselecciona la invitación para un navegador de la misma red. El usuario confirma el inicio en Emite.

## Registro de una emisión

Si la imagen se queda quieta cuando debería cambiar, pulsa **Registrar un fallo de imagen** en Emite. Puedes seguir proyectando y marcar otro momento si vuelve a pasar. Después, abre **Ajustes de emisión → Diagnóstico → Abrir carpeta de registros**. El archivo de la hora de la prueba contiene la marca y una muestra tomada en ese instante.

Emite guarda automáticamente los diez últimos intentos en `$XDG_STATE_HOME/emite/emisiones` (habitualmente `~/.local/state/emite/emisiones`). Cada archivo incluye la versión, el protocolo, los ajustes de vídeo, los cambios de estado y una muestra cada cinco segundos. Se escribe durante la emisión. Si la aplicación termina de golpe, las líneas anteriores siguen disponibles. Los archivos son privados para el usuario y contienen contadores y eventos técnicos. Se omiten el contenido de la pantalla, el audio, el título de la ventana, las direcciones de red, los enlaces y los códigos de acceso.

En **Google Cast directo**, compara `captura` (búferes de entrada antes de repetir imágenes), `codificados` y `bytes_socket`. También se anotan las peticiones de vídeo, los clientes conectados y el último estado de reproducción comunicado por la pizarra. El contador de bytes puede reiniciarse al reconectar. En **duplicación con Chrome**, las líneas `CHROME` muestran el avance del vídeo en la pestaña controlada por Emite y los fotogramas descartados.

En **AirPlay**, compara `captura`, `codificados` y `enviados` con los aciertos y errores de `feedback`. Un valor `-1` indica una medida no disponible. Una ventana inmóvil puede dejar de entregar búferes de captura mientras el codificador continúa repitiendo la última imagen. Si al pasar de página avanzan también los envíos, la marca permite contrastar ese momento con las respuestas del receptor. El protocolo no confirma qué imagen llegó a mostrarse físicamente.

## Código fuente

Miracast y Google Cast se basan en [GNOME Network Displays 0.99.0](https://gitlab.gnome.org/GNOME/gnome-network-displays/-/tags/0.99.0). AirPlay usa [Doubletake 0.6.0](https://github.com/omarroth/doubletake/releases/tag/v0.6.0) con un parche para elegir la fuente y el PIN desde Emite. Consulta `COPYING` y las licencias de Doubletake incluidas en el paquete.

Una vez descomprimido el código fuente, puedes construir el paquete desde `packaging/arch/` con `makepkg -s`.
