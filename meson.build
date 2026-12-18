project('pizarra', 'c',
  version: '0.9.20',
  meson_version: '>= 0.59.0',
)

gnome = import('gnome')
i18n = import('i18n')

datadir = get_option('datadir')
icondir = join_paths(datadir, 'icons')

config_h = configuration_data()
config_h.set_quoted('PACKAGE_VERSION', meson.project_version())
config_h.set_quoted('GETTEXT_PACKAGE', 'gnome-network-displays')
config_h.set_quoted('LOCALEDIR', join_paths(get_option('prefix'), get_option('localedir')))

if get_option('systemd_resolved')
  config_h.set('HAVE_SYSTEMD_RESOLVED', 1)
else
  config_h.set('HAVE_AVAHI', 1)
endif

configure_file(
  output: 'gnome-network-displays-config.h',
  configuration: config_h,
)
add_project_arguments([
  '-I' + meson.current_build_dir(),
  '-DG_LOG_DOMAIN="Gnd"',
], language: 'c')

subdir('data')
subdir('src')

install_data('docs/USO.md', 'docs/guide.md', install_dir: join_paths(datadir, 'doc', 'pizarra'))
install_data('COPYING', install_dir: join_paths(datadir, 'licenses', 'pizarra'))