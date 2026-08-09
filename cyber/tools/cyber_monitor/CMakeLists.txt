# ---------------------------------------------------------------------------
# cyber_monitor: terminal-based CyberRT topology/channel monitor
#
# Ported from Apollo (cyber/tools/cyber_monitor); requires ncurses.
# ---------------------------------------------------------------------------
find_package(Curses REQUIRED)

add_executable(cyber_monitor
  cyber_topology_message.cc
  general_channel_message.cc
  general_message.cc
  general_message_base.cc
  main.cc
  renderable_message.cc
  screen.cc)

target_link_libraries(cyber_monitor PRIVATE
  cyber
  ${CURSES_LIBRARIES})

target_include_directories(cyber_monitor PRIVATE
  "${CURSES_INCLUDE_PATH}")

install(TARGETS cyber_monitor
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
