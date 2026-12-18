# Emite for Windows · Emite para Windows

**Preview · Windows 10/11 x64 · .NET Framework 4.8**

## English

Extract the ZIP and open **Emite.exe** next to QRCoder.dll. Choose a screen or a visible window, select the PC's private IPv4 address on the same network as the viewers, then click **Start sharing**. Use **Refresh** to list newly opened windows. Use 127.0.0.1 for a local test on the same computer.

Scan the QR code or copy the link. Click the image in the browser for full screen. Minimize Emite when sharing a whole monitor to keep the invitation off screen. Freeze holds the last frame. Privacy replaces it with a pause card. Stop closes the invitation. Viewers may still see a previous frame during a delay or disconnect.

Use a trusted private network only. The link gives access to unencrypted HTTP images. If Windows requests network access, restrict it to private networks. Some networks isolate clients. Do not expose the port to the internet.

This edition sends JPEG images up to 1280 × 800 at about five frames per second without audio. Minimized windows pause. Protected or GPU-rendered windows may appear black. Windows + K opens the system wireless display picker independently. Native AirPlay, Google Cast and Miracast engines are not included.

## Español

Extrae el ZIP y abre **Emite.exe** junto a QRCoder.dll. Escoge una pantalla o una ventana visible y la IPv4 privada del PC en la misma red que los espectadores. Pulsa **Empezar a compartir**. Usa **Actualizar** si acabas de abrir una ventana. Para probar en el mismo PC elige 127.0.0.1.

Escanea el QR o copia el enlace. Pulsa la imagen del navegador para verla a pantalla completa. Si compartes el monitor entero, minimiza Emite para ocultar la invitación. **Congelar** mantiene la última imagen. **Privacidad** muestra una tarjeta de pausa. **Detener emisión** cierra el acceso. Si hay retrasos o una desconexión, los espectadores pueden seguir viendo una imagen anterior.

Usa solo una red privada de confianza. El enlace da acceso a imágenes por HTTP sin cifrar. Si Windows solicita permiso de red, limítalo a redes privadas. Algunas redes aíslan los dispositivos. Evita exponer el puerto a Internet.

Esta edición envía imágenes JPEG de hasta 1280 × 800 a unos cinco fotogramas por segundo sin audio. La captura se pausa si minimizas la ventana elegida. Las ventanas protegidas o aceleradas por GPU pueden verse negras. Windows + K abre el selector inalámbrico del sistema de forma independiente. La aplicación no incorpora motores propios de AirPlay, Google Cast ni Miracast.

## Build / Compilación

From the repository root in PowerShell / Desde la raíz del repositorio en PowerShell

```powershell
./windows/build.ps1
```

[Source / Código fuente](https://github.com/LucasLG92/Emite/tree/main/windows) · [GPL](https://github.com/LucasLG92/Emite/blob/main/COPYING) · [QRCoder 1.6.0 · MIT](QRCoder-LICENSE.txt)
