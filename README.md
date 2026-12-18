<p align="center">
  <img src="docs/img/emite.svg" alt="Emite · Tu pantalla, en toda la clase. Linux y Wayland" width="100%">
</p>

<p align="center">
  <a href="https://github.com/LucasLG92/Emite/releases"><strong>Descargar Emite</strong></a> ·
  <a href="USO.md">Guía de uso</a> ·
  <a href="#instalación">Instalación</a> ·
  <a href="#compilar-desde-el-código-fuente">Compilar</a> ·
  <a href="https://github.com/LucasLG92/Emite/issues">Informar de un problema</a>
</p>

# Emite

**Comparte una ventana de Linux con la pizarra y deja que el alumnado la siga en su navegador.** Emite es una aplicación de escritorio para Wayland. Permite proyectar en una pantalla compatible, abrir una emisión en la red local o combinar ambas opciones. Los espectadores no tienen que instalar una aplicación.

<p align="center"><img src="docs/img/inicio.png" width="860" alt="Ventana de Emite con Compartir por enlace y Una ventana seleccionados, y el audio desactivado"></p>
<p align="center"><sub>Captura real del modo de prueba con receptores simulados.</sub></p>

## Una clase con Emite

1. **Elige el destino.** Selecciona una pizarra o un televisor cercano. Si solo necesitas el navegador, pulsa **Compartir por enlace**.
2. **Elige la fuente.** Comparte una ventana para dejar el resto del escritorio fuera de la proyección. Activa el audio solo si quieres transmitir el sonido de todo el equipo. Confirma la selección en el portal de tu escritorio.
3. **Invita a la clase.** Muestra el QR o comparte la dirección y el código de cuatro cifras. Puedes cerrar el acceso del alumnado sin detener la proyección principal.

### Una barra para explicar sin cambiar de ventana

<p align="center"><img src="docs/img/mini.png" width="570" alt="Barra mini: Zoom 2×, Congelar, Privacidad, Detener y volver a la ventana principal"></p>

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

| Destino | Conexión y requisitos |
|---|---|
| **Miracast** | Wi-Fi Direct con NetworkManager y adaptador compatible, o Miracast por red local cuando el receptor lo admite. |
| **Google Cast** | Red local. Incluye alternativas de reproducción para receptores con formatos limitados. La duplicación de pestaña necesita Chrome. |
| **AirPlay** | Red local y receptor compatible. La autenticación, el audio y los controles varían según el modelo. |
| **Navegador** | Vídeo HLS por HTTP en la red local IPv4. El codificador de una invitación independiente se prepara al entrar el primer espectador. |

El enlace está pensado para **redes de confianza**, no para exponer el servidor a Internet. El QR y el enlace dan acceso a la sesión: compártelos solo con los destinatarios previstos. La compatibilidad con receptores físicos debe comprobarse en cada entorno.

<details>
<summary><strong>Perfiles, consumo y diagnóstico</strong></summary>

Abre **Ajustes** con `Ctrl + ,`. El perfil **Docente** reduce las imágenes repetidas si el receptor lo permite. También hay perfiles de ahorro, vídeo, baja latencia y configuración manual. El diagnóstico muestra datos del proceso y del codificador cuando están disponibles.

<p align="center"><img src="docs/img/ajustes.png" width="760" alt="Preferencias de vídeo, fotogramas, reconexión, batería y audio"></p>

Emite usa GTK 4, Libadwaita, PipeWire y GStreamer. Una pequeña política en Rust regula la cadencia y el bitrate. Puede utilizar VA-API, NVENC o codificación por software según el equipo y el formato negociado.

</details>

## Instalación

Los paquetes de esta versión están destinados a **Arch Linux y CachyOS x86_64**. El nombre del paquete y del ejecutable es `pizarra`; en el menú del escritorio aparece como **Emite**.

1. Abre [Versiones y descargas](https://github.com/LucasLG92/Emite/releases) y descarga el paquete principal y las sumas SHA-256.
2. Desde la carpeta de descargas, verifica el archivo e instala el paquete:

```bash
sha256sum -c --ignore-missing SHA256SUMS
sudo pacman -U ./pizarra-0.9.20-1-x86_64.pkg.tar.zst
```

3. Abre **Emite** desde el menú. En Plasma necesitas el portal de KDE y una sesión Wayland con PipeWire.

El paquete `pizarra-miracast-helper` es **opcional**. Instálalo solo si necesitas las excepciones temporales de UFW. La edición pública no instala el asistente personalizado para una pizarra concreta. No desactives el cortafuegos para hacer pruebas.

## Compilar desde el código fuente

En Arch o CachyOS, con `base-devel` y Git disponibles, ejecuta como usuario normal:

```bash
git clone https://github.com/LucasLG92/Emite.git
cd Emite/packaging/arch
makepkg -s
```

La [receta de compilación](packaging/arch/PKGBUILD) incluye las dependencias y ejecuta las pruebas. Para trabajar solo con el núcleo, desde la raíz del repositorio y con las dependencias instaladas:

```bash
meson setup build --prefix=/usr --buildtype=release
meson compile -C build
meson test -C build --print-errorlogs
```

Este segundo método no empaqueta por sí solo el motor externo de AirPlay. Las pruebas usan fuentes sintéticas y conexiones locales; no sustituyen la validación en una pizarra real.

## Contribuir

Si algo falla, indica la distribución, el escritorio, el protocolo y el modelo del receptor. Añade los pasos para reproducirlo y qué esperabas ver. **No adjuntes códigos de acceso, direcciones de red ni datos del alumnado.** Consulta la [guía de diagnóstico](USO.md) antes de compartir registros.

## Origen y licencias

Emite es una adaptación independiente de [GNOME Network Displays 0.99.0](https://gitlab.gnome.org/GNOME/gnome-network-displays/-/commit/eba3ce5dada5f6065e77041c973e73e3c2886bfd). Conserva los avisos de autoría y la [licencia GPL](COPYING). No es una versión oficial del proyecto GNOME.

- **AirPlay:** [Doubletake 0.6.0](https://github.com/omarroth/doubletake) con [cambios para Emite](data/doubletake-0.6.0-pizarra.patch). El [archivo fuente](packaging/arch/doubletake-0.6.0.tar.gz) incluye sus licencias.
- **Reproducción web:** [hls.js](https://github.com/video-dev/hls.js) y [avisos de licencia](data/lan/LICENSE.hls.js).
- Los nombres de productos y protocolos pertenecen a sus respectivos titulares.
[Fuentes, atribuciones y licencias de terceros](THIRD_PARTY.md)
