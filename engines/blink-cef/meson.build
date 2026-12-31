# Blink core through CEF. cef_root is an extracted CEF "minimal" binary
# distribution whose libcef_dll_wrapper has been built into cef_root/build
# (CI does this), with its Resources merged into Release.
cef_root = get_option('cef_root')
cxx = meson.get_compiler('cpp')
cef_release = cef_root / 'Release'
cef_lib = cxx.find_library('cef', dirs: [cef_release])
cef_wrapper = cxx.find_library('cef_dll_wrapper', dirs: [cef_root / 'build' / 'libcef_dll_wrapper'], static: true)
cef_inc = include_directories(cef_root, is_system: true)
glib_dep = dependency('glib-2.0')
cef_deps = [cef_lib, cef_wrapper, glib_dep, dependency('threads'), cxx.find_library('dl', required: false)]

blink_engine = shared_module('benzaiten-engine-blink-cef', 'engine.cc',
  include_directories: [rei_inc, cef_inc],
  dependencies: cef_deps,
  cpp_args: ['-Wno-unused-parameter'],
  gnu_symbol_visibility: 'hidden',
  build_rpath: cef_release,
  install_rpath: '$ORIGIN/blink-cef',
  install: true,
  install_dir: engine_dir)

executable('benzaiten-cef-helper', 'helper.cc',
  include_directories: cef_inc,
  dependencies: cef_deps,
  cpp_args: ['-Wno-unused-parameter'],
  build_rpath: cef_release,
  install_rpath: '$ORIGIN/blink-cef',
  install: true,
  install_dir: engine_dir)

blink_conf = configuration_data()
blink_conf.set('ENGINE_VERSION', get_option('cef_version'))
blink_conf.set('LIBRARY', 'libbenzaiten-engine-blink-cef.so')
configure_file(input: 'blink-cef.rei-module.in', output: 'blink-cef.rei-module',
  configuration: blink_conf, install: true, install_dir: engine_dir)
