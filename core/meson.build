core_inc = include_directories('include')
dl_dep = dependency('dl', required: false)
# Dynamically linked; ABI described in spec/core-api.md.
libbenzaiten_core = shared_library('benzaiten-core',
  'src/policy.c', 'src/input.c', 'src/modules.c',
  include_directories: [core_inc, rei_inc],
  c_args: ['-DBZ_DEFAULT_ENGINE_DIR="' + engine_dir + '"'],
  dependencies: [dl_dep],
  version: '0.1.0',
  soversion: '0',
  install: true)
install_headers('include/benzaiten/core.h', subdir: 'benzaiten')
core_dep = declare_dependency(link_with: libbenzaiten_core,
  include_directories: [core_inc, rei_inc], dependencies: [dl_dep])
