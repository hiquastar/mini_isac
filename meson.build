project('mini_isac', 'c',
  version : '0.5.0',
  default_options : ['c_std=c17', 'warning_level=2'])

# Pass the project version into the code so both programs can print it.
add_project_arguments('-DISAC_VERSION="@0@"'.format(meson.project_version()),
  language : 'c')

# Plain C17 hides POSIX functions such as popen() and localtime_r() on
# Linux. This turns them back on. macOS shows them anyway.
add_project_arguments('-D_DEFAULT_SOURCE', language : 'c')

# CZMQ for sockets, libzmq because we also call zmq_poll() and
# zmq_version() directly. Found through pkg-config on Ubuntu and macOS.
# 'system' keeps warnings from the library headers out of our build.
czmq_dep = [
  dependency('libczmq', include_type : 'system'),
  dependency('libzmq', include_type : 'system'),
  # sqrt() for the RSSI standard deviation.
  meson.get_compiler('c').find_library('m', required : false),
]

inc = include_directories('src/common', 'src/server', 'src/client')

common_src = files(
  'src/common/protocol.c',
  'src/common/log.c',
)

server_src = files(
  'src/server/main.c',
  'src/server/net.c',
  'src/server/state.c',
  'src/server/voice_relay.c',
  'src/server/sensing.c',
)

client_src = files(
  'src/client/main.c',
  'src/client/chat.c',
  'src/client/voice.c',
)

executable('isac_server', common_src + server_src,
  include_directories : inc,
  dependencies : czmq_dep)

executable('isac_client', common_src + client_src,
  include_directories : inc,
  dependencies : czmq_dep)
