install_data('local.emite.Emite.desktop',
  install_dir: join_paths(get_option('datadir'), 'applications'))
emite_lan_resources = gnome.compile_resources('emite-lan', 'lan.gresource.xml',
  source_dir: meson.current_source_dir(), c_name: 'emite_lan')
install_data('lan/LICENSE.hls.js', install_dir: join_paths(get_option('datadir'), 'licenses', 'emite'))
desktop_file_validate = find_program('desktop-file-validate', required: false)
if desktop_file_validate.found()
  test('Validar el lanzador', desktop_file_validate,
    args: [files('local.emite.Emite.desktop')])
endif
install_data('cast-tab', 'airplay-video', install_dir: join_paths(get_option('libdir'), 'emite'),
  install_mode: 'rwxr-xr-x')
