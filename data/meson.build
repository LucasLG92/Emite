install_data('local.pizarra.Pizarra.desktop',
  install_dir: join_paths(get_option('datadir'), 'applications'))
pizarra_lan_resources = gnome.compile_resources('pizarra-lan', 'lan.gresource.xml',
  source_dir: meson.current_source_dir(), c_name: 'pizarra_lan')
install_data('lan/LICENSE.hls.js', install_dir: join_paths(get_option('datadir'), 'licenses', 'pizarra'))
desktop_file_validate = find_program('desktop-file-validate', required: false)
if desktop_file_validate.found()
  test('Validar el lanzador', desktop_file_validate,
    args: [files('local.pizarra.Pizarra.desktop')])
endif
install_data('cast-tab', 'airplay-video', install_dir: join_paths(get_option('libdir'), 'pizarra'),
  install_mode: 'rwxr-xr-x')
