wpe_webkit = dependency('wpe-webkit-2.0')
wpe_platform = dependency('wpe-platform-2.0')
wpe_headless = dependency('wpe-platform-headless-2.0')
webkit_engine = shared_module('benzaiten-engine-webkit-wpe', 'engine.c',
  include_directories: rei_inc,
  c_args: ['-DBZ_WEBKIT_VERSION_STRING="' + wpe_webkit.version() + '"'],
  dependencies: [wpe_webkit, wpe_platform, wpe_headless],
  gnu_symbol_visibility: 'hidden',
  install: true,
  install_dir: engine_dir)

manifest_conf = configuration_data()
manifest_conf.set('ENGINE_VERSION', wpe_webkit.version())
manifest_conf.set('LIBRARY', 'libbenzaiten-engine-webkit-wpe.so')
# Installed manifest.
configure_file(input: 'webkit-wpe.rei-module.in', output: 'webkit-wpe.rei-module',
  configuration: manifest_conf, install: true, install_dir: engine_dir)
