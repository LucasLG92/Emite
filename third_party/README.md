# Procedencia y componentes de terceros

Emite adapta GNOME Network Displays 0.99.0, commit [`eba3ce5dada5f6065e77041c973e73e3c2886bfd`](https://gitlab.gnome.org/GNOME/gnome-network-displays/-/commit/eba3ce5dada5f6065e77041c973e73e3c2886bfd). El [README original](../docs/upstream/README.md) y [NEWS](../docs/upstream/NEWS) son referencias históricas, no instrucciones para instalar Emite. Se han adaptado la interfaz, los controles de emisión, la gestión de red, las pruebas y el empaquetado. Se conservan los avisos individuales y [COPYING](../COPYING).

- Los iconos de GNOME Network Displays en `data/icons/` proceden del proyecto original. Atribución: GNOME Design Team y colaboradores de GNOME Network Displays, [CC BY-SA 4.0](../LICENSES/CC-BY-SA-4.0.txt). La portada de Emite y las capturas de prueba de esta edición están en `docs/img/`.
- `src/org.freedesktop.systemd1.Manager.xml` contiene declaraciones procedentes de Flatpak (Red Hat, Inc., 2015, LGPL-2.1-or-later) y libsystemd-qt (Andrea Scarpino, 2014). Véanse los avisos del archivo y [LICENSES](../LICENSES/).
- El reproductor web usa [hls.js 1.7.4](https://github.com/video-dev/hls.js/tree/v1.7.4), [Apache-2.0](../LICENSES/Apache-2.0.txt) y [otros avisos](../data/lan/LICENSE.hls.js). `data/lan/hls.min.js` es idéntico a `package/dist/hls.light.min.js` del [paquete npm original](https://registry.npmjs.org/hls.js/-/hls.js-1.7.4.tgz), incluido con sus fuentes TypeScript en `third_party/hls.js-1.7.4.tgz`.
- [Doubletake 0.6.0](https://github.com/omarroth/doubletake/releases/tag/v0.6.0) se distribuye como fuente original en `packaging/arch/doubletake-0.6.0.tar.gz` (LGPL-3.0-or-later; `LICENSE` y `COPYING.GPL` dentro del archivo). Emite aplica `data/doubletake-0.6.0-emite-airplay.patch`. El archivo `third_party/doubletake-go-vendor.tar.gz` contiene las dependencias de Go generadas mediante `go mod vendor` a partir del módulo parcheado, con sus avisos y `modules.txt`. Para compilar sin descargar esos módulos, extrae `go-vendor` como `vendor` en el módulo parcheado y usa `go build -mod=vendor` con las opciones del PKGBUILD.
- El paquete necesita bibliotecas del sistema, entre ellas `libfdk-aac` para el motor de AirPlay. No se incluyen controladores gráficos, Chrome, firmware ni bibliotecas de sistema en estos archivos fuente. Consulta las condiciones de distribución aplicables a los códecs antes de redistribuir paquetes.

## Verificar los orígenes

```sh
sha256sum packaging/arch/doubletake-0.6.0.tar.gz third_party/*.tar.gz third_party/*.tgz
tar -xOf third_party/hls.js-1.7.4.tgz package/dist/hls.light.min.js | cmp - data/lan/hls.min.js
```

| Archivo | SHA-256 |
|---|---|
| doubletake-0.6.0.tar.gz | `a1f878000075259ca467c7a49cad3968b31d99798ab6748164cc9beb3ed78928` |
| doubletake-go-vendor.tar.gz | `592bf031875a517dd5efcad17e4e7ce5152f67a481d489c342db1f4a65971a27` |
| hls.js-1.7.4.tgz | `e4ab3d5d13f7cca9ef241d098f39686e19fd451831ba07dc9943482fd5ff75c7` |
