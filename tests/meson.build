core_test = executable('core-test', 'core-test.c', dependencies: core_dep)
test('core', core_test, args: [meson.current_build_dir()])

if get_option('webkit_engine')
  gio_dep = dependency('gio-2.0')
  engine_test = executable('engine-test', 'engine-test.c', dependencies: [core_dep, gio_dep])
  # The build tree has the manifest beside the built module.
  test('engine-webkit', engine_test,
    args: [meson.current_source_dir() / 'fixtures'],
    env: ['BENZAITEN_ENGINE_DIR=' + meson.project_build_root() / 'engines' / 'webkit-wpe'],
    depends: webkit_engine,
    timeout: 300,
    is_parallel: false)
endif
