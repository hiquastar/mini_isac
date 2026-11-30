project('isac_chat', 'c',
  version : '0.1.0',
  default_options : ['c_std=c17', 'warning_level=2'])

# Pass the project version into the code so both programs can print it.
add_project_arguments('-DISAC_VERSION="@0@"'.format(meson.project_version()),
  language : 'c')

# CZMQ pulls in libzmq too. Found through pkg-config on Ubuntu and macOS.
czmq_dep = dependency('libczmq')

common_inc = include_directories('src/common')

executable('isac_server',
  'src/server/main.c',
  include_directories : common_inc,
  dependencies : czmq_dep)

executable('isac_client',
  'src/client/main.c',
  include_directories : common_inc,
  dependencies : czmq_dep)
