# SPDX-License-Identifier: GPL-3.0-or-later
project('benzaiten', ['c', 'cpp'],
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  meson_version: '>= 1.3',
  default_options: ['c_std=c11', 'cpp_std=c++17', 'warning_level=2', 'buildtype=debugoptimized'])

engine_dir = get_option('prefix') / get_option('libdir') / 'benzaiten' / 'engines'
rei_inc = include_directories('include')

subdir('core')
wpe_webkit = dependency('wpe-webkit-2.0', required: get_option('webkit_engine'))
have_webkit = wpe_webkit.found()
if have_webkit
  subdir('engines/webkit-wpe')
endif
if get_option('linux_shell')
  subdir('shell/linux')
endif
subdir('tests')

install_headers('include/rei/rei.h', subdir: 'rei')
