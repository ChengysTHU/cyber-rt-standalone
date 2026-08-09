# ---------------------------------------------------------------------------
# CyberRT tools
#
# Each tool is a separate subdirectory (mirrors the Apollo layout under
# cyber/tools/).  C++ tools are built and installed to bin/; the Python tools
# (cyber_channel, cyber_launch, cyber_node, cyber_performance, cyber_service)
# depend on the cyber.python bindings (cyber_py3), which are not ported yet,
# so their sources are kept here as-is and installed once the bindings land.
# ---------------------------------------------------------------------------
add_subdirectory(cyberidl)
add_subdirectory(cyber_monitor)
add_subdirectory(cyber_recorder)

install(PROGRAMS
  cyber_channel/cyber_channel.py
  cyber_launch/cyber_launch.py
  cyber_node/cyber_node.py
  cyber_performance/cyber_performance.py
  cyber_service/cyber_service.py
  DESTINATION "${CMAKE_INSTALL_BINDIR}")
