core_inc = include_directories('include')
dl_dep = dependency('dl', required: false)
libbenzaiten_core = static_library('benzaiten-core',
  'src/policy.c', 'src/input.c', 'src/modules.c',
  include_directories: [core_inc, rei_inc],
  c_args: ['-DBZ_DEFAULT_ENGINE_DIR="' + engine_dir + '"'],
  dependencies: [dl_dep],
  pic: true)
core_dep = declare_dependency(link_with: libbenzaiten_core,
  include_directories: [core_inc, rei_inc], dependencies: [dl_dep])
