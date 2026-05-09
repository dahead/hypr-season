project('hypr-season', 'cpp',
  version : '0.1.0',
  default_options : [
    'cpp_std=c++26',
    'buildtype=release',
    'warning_level=2',
    'b_lto=false',
  ])

hyprland   = dependency('hyprland')
pangocairo = dependency('pangocairo')

add_project_arguments(
  [
    '-fPIC',
    '-Wno-unused-parameter',
    '-Wno-missing-field-initializers',
  ],
  language : 'cpp')

src = files(
  'src/main.cpp',
  'src/Log.cpp',
  'src/Season.cpp',
  'src/Particles.cpp',
  'src/PassElement.cpp',
  'src/Decoration.cpp',
  'src/Manager.cpp',
)

shared_library('hypr-season',
  sources      : src,
  dependencies : [hyprland, pangocairo],
  name_prefix  : 'lib',
  install      : false,
  cpp_args     : ['-fno-gnu-unique'],
  link_args    : ['-Wl,--unresolved-symbols=ignore-all'])
