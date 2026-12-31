# SPDX-License-Identifier: GPL-3.0-or-later
project('benzaiten', ['c', 'cpp'],
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  meson_version: '>= 1.3',
  default_options: ['c_std=c11', 'cpp_std=c++17', 'warning_level=2', 'buildtype=debugoptimized'])

engine_dir = get_option('prefix') / get_option('libdir') / 'benzaiten' / 'engines'
rei_inc = include_directories('include')

subdir('core')
# M0 engine: Blink through CEF (spec 0.6 section 13). WebKit is M1.
have_blink = get_option('cef_root') != '' and not get_option('blink_engine').disabled()
if get_option('blink_engine').enabled() and not have_blink
  error('blink_engine is enabled but cef_root is not set')
endif
if have_blink
  subdir('engines/blink-cef')
endif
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
