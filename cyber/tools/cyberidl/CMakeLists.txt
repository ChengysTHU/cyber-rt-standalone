# ---------------------------------------------------------------------------
# cyberidl: CyberRT message type tooling
#
#   check - workspace message consistency check (built-in to the
#           cyberrt_msg_check target via cmake/CyberRTMessage.cmake)
#   gen   - protoc passthrough for one-off generation
#
# Built for the target; the build-time consistency check uses a HOST
# cyberidl in cross builds (see cmake/CyberRTMessage.cmake).
# ---------------------------------------------------------------------------
add_executable(cyberidl cyberidl.cc)
target_link_libraries(cyberidl PRIVATE protobuf::libprotobuf)
install(TARGETS cyberidl
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
