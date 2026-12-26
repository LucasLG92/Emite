
subdir('wfd')
subdir('cc')

gnome_nd_common_sources = [
  'nd-lan-share.c',
  'nd-encoder-scan.c',
  'nd-classroom.c',
  'nd-tray.c',
  'nd-scale-cache.c',
  'nd-projection-card.c',
  'nd-video-stats.c',
  'nd-session-log.c',
  'nd-bitrate-monitor.c',
  'nd-firewalld.c',
  'nd-sink.c',
  'nd-provider.c',
  'nd-meta-sink.c',
  'nd-meta-provider.c',
  'nd-wfd-mice-sink.c',
  'nd-cc-sink.c',
  'nd-wfd-p2p-sink.c',
  'nd-wfd-p2p-provider.c',
  'nd-nm-device-registry.c',
  'nd-dummy-provider.c',
  'nd-dummy-wfd-sink.c',
  'nd-dummy-cc-sink.c',
  'nd-uri-helpers.c',
]

systemd_sources = [
  'nd-sd-wfd-mice-provider.c',
  'nd-sd-cc-provider.c',
]

avahi_sources = [
  'nd-wfd-mice-provider.c',
  'nd-cc-provider.c',
]

if get_option('systemd_resolved')
  gnome_nd_common_sources += systemd_sources
else
  gnome_nd_common_sources += avahi_sources
endif

enum_headers = files('nd-sink.h')

gnome_nd_common_sources += gnome.mkenums_simple(
  'nd-enum-types',
  sources: enum_headers,
)

gnome_nd_common_deps = [
  dependency('gio-2.0', version: '>= 2.50'),
  dependency('libsoup-3.0'),
  dependency('libqrencode'),
  dependency('gstreamer-1.0', version: '>= 1.14'),
  dependency('gstreamer-pbutils-1.0', version: '>= 1.14'),
  dependency('gstreamer-app-1.0', version: '>= 1.20'),
  dependency('gstreamer-rtp-1.0', version: '>= 1.14'),
  dependency('gstreamer-plugins-base-1.0'),
  dependency('gstreamer-rtsp-server-1.0'),
  dependency('gtk4', version: '>= 4.13.0'),
  dependency('libnm', version: '>= 1.15'),
  dependency('libportal-gtk4', version: '>= 0.7'),
  dependency('libadwaita-1', version: '>= 1.6.0'),
]

if get_option('systemd_resolved')
  gnome_nd_common_deps += [
    dependency('libsystemd', version: '>=259')
  ]
else
  gnome_nd_common_deps += [
    dependency('avahi-client'),
    dependency('avahi-gobject'),
  ]
endif

gnome_nd_common_deps += wfd_server_deps
gnome_nd_common_deps += cc_deps

sharing_sources = gnome.gdbus_codegen(
  'nd-sharing',
  sources: 'app/sharing.xml',
  interface_prefix: 'local.emite.Emite.',
  namespace: 'Nd',
)

pacing = custom_target('emite-pacing', input: 'nd-pacing.rs', output: 'nd-pacing.o',
  command: [find_program('rustc'), '--edition=2021', '--crate-type=lib', '--emit=obj',
            '-C', 'panic=abort', '-C', 'relocation-model=pic', '-O', '@INPUT@', '-o', '@OUTPUT@'])

test('Preferencias, consumo y batería', executable('test-classroom',
  ['tests/test-classroom.c', 'nd-classroom.c', pacing], dependencies: dependency('glib-2.0')))

test('Enlace bajo demanda', executable('test-lan-demand',
  ['tests/test-lan-demand.c', 'nd-projection-card.c', 'nd-lan-share.c', 'nd-video-stats.c', 'nd-scale-cache.c', 'nd-encoder-scan.c', pacing] + emite_lan_resources,
  dependencies: [dependency('libsoup-3.0'), dependency('avahi-client'), dependency('libnm'), dependency('gstreamer-1.0'),
                 dependency('pangocairo'), dependency('libqrencode')]))

test('Cambio de captura', executable('test-switch', 'tests/test-switch.c',
  dependencies: dependency('gstreamer-app-1.0')))
test('Bandeja de Plasma', executable('test-tray', ['tests/test-tray.c', 'nd-tray.c'],
  dependencies: dependency('gio-2.0')))

test('Cadencia y contenido', executable('test-pacing',
  ['tests/test-pacing.c', 'nd-video-stats.c', 'nd-scale-cache.c', pacing],
  dependencies: dependency('gstreamer-app-1.0')))

executable('emite', pacing,
  ['app/main.c', 'app/nd-sink-list-model.c', 'app/nd-window.c'] + gnome_nd_common_sources + emite_lan_resources + sharing_sources,
  dependencies: gnome_nd_common_deps,
  install: true,
  link_with: [wfd_server, cc_cast_channel],
)

test('Codificador y colas', executable('test-encoder-choice', ['tests/test-encoder-choice.c', 'nd-encoder-scan.c'],
  dependencies: [dependency('gstreamer-1.0'), dependency('gio-2.0')]))

test('Perfiles H.264 Miracast', executable('test-wfd-profile',
  ['tests/test-wfd-profile.c', 'wfd/wfd-video-codec.c', 'wfd/wfd-resolution.c'],
  dependencies: dependency('gobject-2.0')))

test('Caché de lista HLS', executable('test-playlist-cache', 'tests/test-playlist-cache.c',
  dependencies: dependency('glib-2.0')))

test('Control de bitrate',
  executable('test-bitrate-policy', 'tests/test-bitrate-policy.c',
    dependencies: dependency('glib-2.0')))

test('Registro de emisión',
  executable('test-session-log', ['tests/test-session-log.c', 'nd-session-log.c'],
    dependencies: dependency('glib-2.0')))

test('QR en la proyección',
  executable('test-projection-card', ['tests/test-projection-card.c', 'nd-projection-card.c', 'nd-scale-cache.c'],
    dependencies: [dependency('gstreamer-app-1.0'), dependency('pangocairo'), dependency('libqrencode')]))

test('Reutilización de fotogramas', executable('test-scale-cache',
  ['tests/test-scale-cache.c', 'nd-scale-cache.c'], dependencies: dependency('gstreamer-app-1.0')))

test('Sesión de vídeo AirPlay', find_program('python3'),
  args: files('tests/test-airplay-video.py'))

test('Plazos de espera de Cast', find_program('python3'),
  args: files('tests/test-cast-tab.py'))
