<p align="center"><a href="../README.md">English</a> &nbsp; / &nbsp; <strong>Español</strong> &nbsp; · &nbsp; <a href="https://github.com/LucasLG92/Emite/releases/tag/v0.9.20">v0.9.20</a></p>

<p align="center"><img src="img/emite.svg" width="100%" alt="Emite para Windows y Arch Linux · Comparte una ventana con la pizarra y el móvil"></p>

<p align="center"><a href="https://github.com/LucasLG92/Emite/actions/workflows/arch.yml"><img src="https://github.com/LucasLG92/Emite/actions/workflows/arch.yml/badge.svg?branch=main" alt="Arch Linux"></a> <a href="https://github.com/LucasLG92/Emite/actions/workflows/windows.yml"><img src="https://github.com/LucasLG92/Emite/actions/workflows/windows.yml/badge.svg?branch=main" alt="Windows"></a></p>

# Emite · Compartir pantalla en el aula con Windows y Linux

Proyecta una ventana y deja tus notas en el portátil. El alumnado puede escanear un **código QR** y seguir la clase desde el navegador en la misma red, incluso en aulas sin proyector.

| [Arch Linux y CachyOS](#instalación) | [Windows 10 y 11 x64](../windows/README.md#español) |
|:---:|:---:|
| ![Emite en Arch con receptores de prueba](img/inicio.png) | ![Emite en Windows con Una ventana seleccionada y el audio apagado](img/windows-es.png) |
| [**Descargar · .pkg.tar.zst**](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-x86_64.pkg.tar.zst) | [**Instalador · EXE**](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64-Setup.exe) · [ZIP portátil](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64.zip) |

[Guía de Linux](USO.md) · [Guía de Windows](../windows/README.md#español) · [Compatibilidad](#compatibilidad)

<details>
<summary>Verificar descargas y obtener el código fuente</summary>

[SHA-256 · Arch](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-SHA256SUMS?download=1) · [SHA-256 · ZIP](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/SHA256SUMS) · [SHA-256 · EXE](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/Emite-0.9.20-Windows-x64-Setup.exe.sha256) · [Código fuente de Arch](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-source.tar.gz)

</details>

## Novedades en `main` · Windows y Arch Linux

**Obsidian claro y oscuro.** Usa el sol o la luna junto a Emite para cambiar de tema. Emite recuerda tu elección. En Windows, pulsa **Elegir ventana**, escribe parte del título, selecciona el resultado y pulsa **Compartir**. Al actualizar la lista o cambiar la búsqueda se borra la selección.

**Elige qué verá el alumnado.** Emite empieza con un enlace local y una sola ventana seleccionada. Al compartir toda la pantalla se ven las notificaciones. Comprueba el audio y pulsa **Elegir ventana** o **Elegir pantalla**. En ventanas estrechas de Arch Linux, **Revisar fuente** muestra las opciones antes de capturar. En Windows, **F1** abre los atajos. Durante la emisión, **Privacidad** oculta la imagen y **Congelar** mantiene visible el último fotograma.

**Amplía cualquiera de las nueve zonas** con la cuadrícula junto a Zoom. Con Emite en primer plano, usa `Ctrl + Mayús + flechas` para desplazarte y `Ctrl + Mayús + Inicio` para volver al centro. El zoom cambia el encuadre. Para ocultar contenido sensible usa **Privacidad**.

En el navegador, **Descansar** detiene las descargas en tu dispositivo. **Volver al directo** te devuelve a la sesión. Si el vídeo lleva retraso, **Ir al directo** recarga la emisión. El vídeo silenciado se desconecta tras 15 segundos en una pestaña oculta y vuelve al mostrarla. Si lo habías pausado, tú decides cuándo volver.

En Windows verás la CPU y la RAM bajo el QR. En Arch Linux, el diagnóstico indica cuándo está apagado el codificador del enlace. Estas mejoras están en desarrollo y aún no forman parte de las descargas estables.

## Empezar en Windows

1. Ejecuta el instalador y abre **Emite** desde Inicio. Si usas la edición portátil, extrae el ZIP completo y abre `Emite.exe`.
2. Selecciona **Compartir por enlace** o un receptor y elige **Una ventana** o **Pantalla completa**. El audio del sistema es opcional e incluye las notificaciones.
3. Pulsa **Empezar a compartir** en la versión estable o **Elegir ventana** / **Elegir pantalla** en `main`. Elige la fuente y confirma. Muestra el QR o usa **Copiar enlace**.

## Una clase con Emite en Linux

1. **Elige el destino.** Selecciona una pizarra o un televisor cercano. Si solo necesitas el navegador, pulsa **Compartir por enlace**.
2. **Elige la fuente.** Comparte una ventana para dejar el resto del escritorio fuera de la proyección. Activa el audio solo si quieres transmitir el sonido de todo el equipo. Confirma la selección en el portal de tu escritorio.
3. **Invita a la clase.** Muestra el QR o comparte la dirección y el código de cuatro cifras. Puedes cerrar el acceso del alumnado sin detener la proyección principal.

### Controles de aula

<p align="center"><img src="img/mini.png" width="570" alt="Barra mini: Zoom 2×, Congelar, Privacidad, Detener y volver a la ventana principal"></p>

| Si necesitas… | Usa | Atajo en Emite |
|---|---|---|
| Mostrar una línea de código más grande | **Zoom 2×** amplía el centro. Otro clic restaura la vista. | Clic en la rueda o `Ctrl + Mayús + Z` |
| Dejar un ejercicio visible mientras preparas el siguiente | **Congelar** fija la última imagen disponible y silencia el audio. | `Ctrl + Mayús + F` |
| Consultar información privada | **Privacidad** sustituye la imagen por una tarjeta neutra y silencia el audio. | `Ctrl + Mayús + P` |
| Recuperar espacio en el escritorio | **Mini** deja los controles esenciales a mano. | `Ctrl + Mayús + M` |
| Finalizar la sesión | **Detener** cierra la emisión. | `Ctrl + Mayús + S` |

> [!IMPORTANT]
> Congelar y ocultar no bloquean el ordenador. El receptor puede seguir reproduciendo unos segundos de vídeo almacenado. **Comprueba la pantalla antes de abrir información sensible.** El clic central funciona sobre Emite o su barra mini, no sobre otras aplicaciones. Las funciones disponibles dependen del motor y del formato de captura.

## Compatibilidad

| Destino | Arch Linux / CachyOS | Windows 10 / 11 |
|---|---|---|
| **Miracast** | NetworkManager con Wi-Fi Direct o un receptor compatible por red local | Conecta con `Win + K`, elige **Extender** y actualiza las pantallas en Emite |
| **Google Cast** | Red local. La alternativa de duplicar una pestaña requiere Chrome | Busca el receptor o introduce su IP. Requiere H.264 sobre HLS |
| **AirPlay** | Las funciones y la autenticación dependen del receptor | Solo vídeo clásico. Sin emparejamiento, PIN ni duplicación AirPlay 2 |
| **Navegador** | QR o enlace con PIN de cuatro cifras | QR o enlace directo. Activa el sonido en el reproductor |

**El audio de Miracast en Windows** depende de la salida de sonido del sistema. Aunque silencies la emisión web, la pantalla inalámbrica puede seguir sonando.

El enlace está pensado para **redes de confianza**, no para exponer el servidor a Internet. El QR y el enlace dan acceso a la sesión: compártelos solo con los destinatarios previstos. La compatibilidad con receptores físicos debe comprobarse en cada entorno.

<details>
<summary><strong>Perfiles, consumo y diagnóstico</strong></summary>

Abre **Ajustes** con `Ctrl + ,`. El perfil **Docente** reduce las imágenes repetidas si el receptor lo permite. También hay perfiles de ahorro, vídeo, baja latencia y configuración manual. El diagnóstico muestra datos del proceso y del codificador cuando están disponibles.

<p align="center"><img src="img/ajustes.png" width="760" alt="Preferencias de vídeo, fotogramas, reconexión, batería y audio"></p>

Emite usa GTK 4, Libadwaita, PipeWire y GStreamer. Una pequeña política en Rust regula la cadencia y el bitrate. Puede utilizar VA-API, NVENC o codificación por software según el equipo y el formato negociado.

</details>

## Instalación

**Arch Linux y CachyOS · x86_64 · Wayland**

Necesitas PipeWire y el portal de tu escritorio. En Plasma usa `xdg-desktop-portal-kde` y en GNOME, `xdg-desktop-portal-gnome`.

Descarga el [paquete de Emite 0.9.20](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-x86_64.pkg.tar.zst) y [emite-0.9.20-2-SHA256SUMS](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-SHA256SUMS?download=1) en la misma carpeta. Abre allí una terminal y ejecuta

```bash
grep -F '  emite-0.9.20-2-x86_64.pkg.tar.zst' emite-0.9.20-2-SHA256SUMS | sha256sum -c - &&
  sudo pacman -U ./emite-0.9.20-2-x86_64.pkg.tar.zst
```

Abre **Emite** desde el menú o ejecuta `emite`. El [asistente de red](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-network-helper-0.9.20-2-x86_64.pkg.tar.zst) es opcional. Solo hace falta para las excepciones temporales de UFW. [Código fuente de la versión](https://github.com/LucasLG92/Emite/releases/download/v0.9.20/emite-0.9.20-2-source.tar.gz).

Si ya usas el asistente opcional, actualiza ambos paquetes juntos con `sudo pacman -U ./emite-0.9.20-2-x86_64.pkg.tar.zst ./emite-network-helper-0.9.20-2-x86_64.pkg.tar.zst`. Confirma la sustitución de los paquetes anteriores.

## Compilar

En Arch o CachyOS, con `base-devel` y Git disponibles, ejecuta como usuario normal:

```bash
git clone https://github.com/LucasLG92/Emite.git
cd Emite/packaging/arch
makepkg -s
```

La [receta de compilación](../packaging/arch/PKGBUILD) incluye las dependencias y ejecuta las pruebas. Para trabajar solo con el núcleo, desde la raíz del repositorio y con las dependencias instaladas:

```bash
meson setup build --prefix=/usr --buildtype=release
meson compile -C build
meson test -C build --print-errorlogs
```

Este segundo método no empaqueta por sí solo el motor externo de AirPlay. Las pruebas usan fuentes sintéticas y conexiones locales; no sustituyen la validación en una pizarra real.

## Contribuir

Si algo falla, indica la distribución, el escritorio, el protocolo y el modelo del receptor. Añade los pasos para reproducirlo y qué esperabas ver. **No adjuntes códigos de acceso, direcciones de red ni datos del alumnado.** Consulta la [guía de diagnóstico](USO.md) antes de compartir registros.

## Origen y licencias

Emite es una adaptación independiente de [GNOME Network Displays 0.99.0](https://gitlab.gnome.org/GNOME/gnome-network-displays/-/commit/eba3ce5dada5f6065e77041c973e73e3c2886bfd). Conserva los avisos de autoría y la [licencia GPL](../COPYING). No es una versión oficial del proyecto GNOME.

- **AirPlay:** [Doubletake 0.6.0](https://github.com/omarroth/doubletake) con [cambios para Emite](../data/doubletake-0.6.0-emite-airplay.patch). El [archivo fuente](../packaging/arch/doubletake-0.6.0.tar.gz) incluye sus licencias.
- **Reproducción web:** [hls.js](https://github.com/video-dev/hls.js) y [avisos de licencia](../data/lan/LICENSE.hls.js).
- Los nombres de productos y protocolos pertenecen a sus respectivos titulares.

[Fuentes, atribuciones y licencias de terceros](../third_party/README.md)
