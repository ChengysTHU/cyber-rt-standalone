# ===========================================================================
# CyberRT message library generator (cyberidl tooling)
#
# cyberrt_add_message_library() wraps protoc + packaging so dependent
# packages can define and share their own topic message types:
#
#   find_package(cyberrt REQUIRED)      # makes this function available
#   cyberrt_add_message_library(
#     TARGET demo_msgs
#     PROTOS demo.proto                 # relative to PROTO_DIR
#     PROTO_DIR proto                   # optional, default CMAKE_CURRENT_SOURCE_DIR
#     VERSION 1.0.0                     # optional, default 1.0.0
#     NO_INSTALL                        # optional: skip install/export rules
#   )
#
# Design notes (see docs/packaging_and_visibility.md section 9):
#   - generated code is compiled into a SHARED library: one process-wide copy
#     of each proto type, avoiding typeid/dynamic_cast/descriptor identity
#     splits when several packages share the type;
#   - the library PUBLIC-links cyberrt::proto (in-tree: cyber_proto), so the
#     generated types interoperate with the linked libcyber;
#   - generated headers are exposed as "<target>/<name>.pb.h"; consumers
#     include them through the <target> prefix and link <target>::<target>;
#   - installed layout:
#       lib/lib<target>.so
#       include/<target>/*.pb.h
#       lib/cmake/<target>/<target>Config.cmake (+Targets, +Version)
#     Package A defines the types, package B does find_package(<target>)
#     and reuses them; both processes must link the same message library.
#
# Cross-package proto imports (protoc -I beyond PROTO_DIR) are not handled
# yet; keep imported .proto files inside PROTO_DIR or the same library.
# ===========================================================================

set(_CYBERRT_MESSAGE_MODULE_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(cyberrt_add_message_library)
  set(options NO_INSTALL)
  set(oneValueArgs TARGET PROTO_DIR VERSION)
  set(multiValueArgs PROTOS)
  cmake_parse_arguments(MSG "${options}" "${oneValueArgs}"
                        "${multiValueArgs}" ${ARGN})

  if(NOT MSG_TARGET)
    message(FATAL_ERROR
            "cyberrt_add_message_library: TARGET is required")
  endif()
  if(NOT MSG_PROTOS)
    message(FATAL_ERROR
            "cyberrt_add_message_library: at least one PROTOS file is required")
  endif()
  if(NOT MSG_PROTO_DIR)
    set(MSG_PROTO_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
  elseif(NOT IS_ABSOLUTE "${MSG_PROTO_DIR}")
    set(MSG_PROTO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/${MSG_PROTO_DIR}")
  endif()
  if(NOT MSG_VERSION)
    set(MSG_VERSION "1.0.0")
  endif()

  include(GNUInstallDirs)
  include(CMakePackageConfigHelpers)
  # protoc is a HOST tool (same rule as the cyberrt build): force the host
  # lookup so a cross sysroot protoc is never picked up.
  find_program(Protobuf_PROTOC_EXECUTABLE NAMES protoc
               NO_CMAKE_FIND_ROOT_PATH NO_CMAKE_PATH)
  if(NOT Protobuf_PROTOC_EXECUTABLE)
    message(FATAL_ERROR
            "cyberrt_add_message_library: protoc not found on the build "
            "host. Install protobuf-compiler (Ubuntu: sudo apt-get install "
            "-y protobuf-compiler).")
  endif()
  find_package(Protobuf REQUIRED)

  # Absolute proto file list for protoc.
  set(MSG_PROTOS_ABS "")
  foreach(proto ${MSG_PROTOS})
    if(NOT IS_ABSOLUTE "${proto}")
      set(proto "${MSG_PROTO_DIR}/${proto}")
    endif()
    list(APPEND MSG_PROTOS_ABS "${proto}")
  endforeach()

  set(_gen "${CMAKE_CURRENT_BINARY_DIR}/generated/${MSG_TARGET}")
  set(_desc "${_gen}/${MSG_TARGET}.desc.pb")
  set(_srcs "")
  set(_hdrs "")
  foreach(proto ${MSG_PROTOS_ABS})
    file(RELATIVE_PATH _rel "${MSG_PROTO_DIR}" "${proto}")
    string(REGEX REPLACE "\\.proto$" ".pb.cc" _cc "${_rel}")
    string(REGEX REPLACE "\\.proto$" ".pb.h" _h "${_rel}")
    list(APPEND _srcs "${_gen}/${MSG_TARGET}/${_cc}")
    list(APPEND _hdrs "${_gen}/${MSG_TARGET}/${_h}")
  endforeach()

  add_custom_command(
    OUTPUT ${_srcs} ${_hdrs} ${_desc}
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_gen}/${MSG_TARGET}"
    COMMAND protobuf::protoc
            --proto_path=${MSG_PROTO_DIR}
            --cpp_out=${_gen}/${MSG_TARGET}
            --descriptor_set_out=${_desc}
            ${MSG_PROTOS_ABS}
    DEPENDS ${MSG_PROTOS_ABS} protobuf::protoc
    COMMENT "Generating CyberRT message library ${MSG_TARGET} (with .desc.pb)"
    VERBATIM)

  set_source_files_properties(${_srcs} PROPERTIES GENERATED TRUE)

  add_library(${MSG_TARGET} SHARED ${_srcs})

  target_include_directories(${MSG_TARGET} PUBLIC
    $<BUILD_INTERFACE:${_gen}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

  if(TARGET cyberrt::proto)
    set(_proto_dep cyberrt::proto)
  elseif(TARGET cyber_proto)
    # In-tree consumer (add_subdirectory of cyberrt).
    set(_proto_dep cyber_proto)
  else()
    set(_proto_dep protobuf::libprotobuf)
  endif()

  target_link_libraries(${MSG_TARGET} PUBLIC ${_proto_dep})
  target_compile_features(${MSG_TARGET} PUBLIC cxx_std_14)

  string(REPLACE "." ";" _version_parts "${MSG_VERSION}")
  list(GET _version_parts 0 _version_major)
  set_target_properties(${MSG_TARGET} PROPERTIES
    VERSION ${MSG_VERSION}
    SOVERSION ${_version_major})

  # Locate the cyberidl checker:
  #  - cross build: the build-time check runs on the HOST, so a host
  #    cyberidl is required; the target-built binary cannot run here.  If no
  #    host cyberidl is found the consistency check is skipped with a warning
  #    (put a host cyberidl on PATH to enable it).
  #  - native build: in-tree target first, then the path exported by the
  #    installed cyberrtConfig.cmake, then PATH.
  if(CMAKE_CROSSCOMPILING)
    if(CYBERRT_HOST_CYBERIDL)
      set(_cyberidl_exe "${CYBERRT_HOST_CYBERIDL}")
    else()
      # PATH only: CMAKE_PREFIX_PATH usually points at the target sysroot in
      # cross builds, whose cyberidl cannot run on the host.  Override with
      # -DCYBERRT_HOST_CYBERIDL=/host/path/cyberidl.
      find_program(_cyberidl_exe NAMES cyberidl
                   NO_CMAKE_FIND_ROOT_PATH NO_CMAKE_PATH)
    endif()
    if(NOT _cyberidl_exe)
      message(WARNING
              "cyberrt_add_message_library(${MSG_TARGET}): host cyberidl not "
              "found; skipping the workspace message consistency check for "
              "this cross build. Add a host-installed cyberidl to PATH to "
              "enable it.")
      return()
    endif()
  elseif(TARGET cyberidl)
    set(_cyberidl_exe "$<TARGET_FILE:cyberidl>")
  elseif(CYBERRT_CYBERIDL_EXECUTABLE)
    set(_cyberidl_exe "${CYBERRT_CYBERIDL_EXECUTABLE}")
  else()
    find_program(_cyberidl_exe NAMES cyberidl NO_CMAKE_FIND_ROOT_PATH)
    if(NOT _cyberidl_exe)
      message(WARNING
              "cyberrt_add_message_library(${MSG_TARGET}): cyberidl not "
              "found; skipping the workspace message consistency check. "
              "Install cyberrt with the cyberidl tool (CYBERRT_BUILD_TOOLS=ON) "
              "or put it on PATH to enable it.")
      return()
    endif()
  endif()

  if(NOT MSG_NO_INSTALL)
    set(_cmakedir
        "${CMAKE_INSTALL_LIBDIR}/cmake/${MSG_TARGET}")

    install(TARGETS ${MSG_TARGET}
            EXPORT ${MSG_TARGET}Targets
            LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

    install(DIRECTORY "${_gen}/${MSG_TARGET}/"
            DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/${MSG_TARGET}"
            FILES_MATCHING PATTERN "*.h")

    install(EXPORT ${MSG_TARGET}Targets
            FILE ${MSG_TARGET}Targets.cmake
            NAMESPACE ${MSG_TARGET}::
            DESTINATION "${_cmakedir}")

    configure_package_config_file(
      "${_CYBERRT_MESSAGE_MODULE_DIR}/cyberrtMessageConfig.cmake.in"
      "${CMAKE_CURRENT_BINARY_DIR}/${MSG_TARGET}Config.cmake"
      INSTALL_DESTINATION "${_cmakedir}")

    write_basic_package_version_file(
      "${CMAKE_CURRENT_BINARY_DIR}/${MSG_TARGET}ConfigVersion.cmake"
      VERSION ${MSG_VERSION}
      COMPATIBILITY SameMajorVersion)

    install(FILES
            "${CMAKE_CURRENT_BINARY_DIR}/${MSG_TARGET}Config.cmake"
            "${CMAKE_CURRENT_BINARY_DIR}/${MSG_TARGET}ConfigVersion.cmake"
            DESTINATION "${_cmakedir}")
  endif()

  # -----------------------------------------------------------------------
  # Workspace-wide message type consistency check
  #
  # Each message library copies its descriptor set into a single workspace
  # directory under the root build tree.  A single ALL check target runs
  # `cyberidl check` over every descriptor set: two packages defining the
  # same fully-qualified message/enum/service name with different layouts
  # fail the build (inconsistent duplicate), identical duplicates produce a
  # warning.  Scope: one CMake build tree (workspace); packages built in
  # separate configure trees cannot see each other.
  # -----------------------------------------------------------------------
  set(_desc_dir "${CMAKE_BINARY_DIR}/generated/message_descs")
  add_custom_command(TARGET ${MSG_TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${_desc_dir}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_desc}" "${_desc_dir}/${MSG_TARGET}.desc.pb"
    COMMENT "Registering ${MSG_TARGET} descriptor set for type check")

  if(NOT TARGET cyberrt_msg_check)
    add_custom_target(cyberrt_msg_check ALL
      COMMAND ${CMAKE_COMMAND}
              "-DCYBERRT_CYBERIDL=${_cyberidl_exe}"
              "-DDESC_DIR=${_desc_dir}"
              -P "${_CYBERRT_MESSAGE_MODULE_DIR}/cyberrtMsgCheck.cmake"
      COMMENT "Checking CyberRT message type consistency across the workspace")
  endif()
  add_dependencies(cyberrt_msg_check ${MSG_TARGET})
endfunction()
