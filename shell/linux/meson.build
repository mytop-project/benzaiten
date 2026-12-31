qt6 = import('qt6')
qt_dep = dependency('qt6', modules: ['Core', 'Gui', 'Qml', 'Quick'])
moc = qt6.compile_moc(headers: ['browserview.h', 'enginehost.h'], dependencies: [qt_dep, core_dep])
rcc = qt6.compile_resources(sources: 'shell.qrc')
executable('benzaiten',
  'main.cpp', 'browserview.cpp', 'enginehost.cpp', 'testlog.cpp', moc, rcc,
  cpp_args: ['-DBENZAITEN_VERSION="' + meson.project_version() + '"', '-DQT_NO_KEYWORDS'],
  dependencies: [qt_dep, core_dep],
  install: true)
install_data('com.oniimediaworks.benzaiten.desktop', install_dir: get_option('datadir') / 'applications')
