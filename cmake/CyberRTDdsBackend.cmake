# ===========================================================================
# CyberRT DDS backend selection
#
# All find/import logic for the DDS backends lives here.  third_party/ only
# holds vendored third-party libraries (e.g. the Fast-RTPS 1.5.0 prebuilt);
# it contains no build/find logic.  The main CMakeLists.txt simply does:
#
#   include(cmake/CyberRTDdsBackend.cmake)
#   cyberrt_select_dds_backend()
#
# The selected backend exposes interface target cyberrt_dds::backend and
# exports to the caller scope:
#   CYBERRT_DDS_BACKEND_SOURCES        - backend .cc sources
#   CYBERRT_DDS_BACKEND_EXTRA_SOURCES  - extra sources (e.g. generated)
#   CYBERRT_DDS_BUILD_RPATH            - build RPATH for vendored libs
#   CYBERRT_DDS_INSTALL_RPATH          - install RPATH for vendored libs
#
# This module is also the template for the upcoming logger-backend split:
# a future cmake/CyberRTLoggerBackend.cmake will follow the same pattern
# (option -> per-backend function -> interface target + source variables).
# ===========================================================================

# Captured at include time: inside functions CMAKE_CURRENT_LIST_DIR refers to
# the caller's list file, so pin the module directory here (CMake >= 3.16).
set(_CYBERRT_DDS_MODULE_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(cyberrt_select_dds_backend)
  set(CYBERRT_DDS_BACKEND "fastrtps1" CACHE STRING
      "DDS backend: fastrtps1 | fastdds2 | cyclonedds")
  set_property(CACHE CYBERRT_DDS_BACKEND PROPERTY STRINGS
               fastrtps1 fastdds2 cyclonedds)

  if(NOT CYBERRT_DDS_BACKEND MATCHES "^(fastrtps1|fastdds2|cyclonedds)$")
    message(FATAL_ERROR
            "Unknown CYBERRT_DDS_BACKEND '${CYBERRT_DDS_BACKEND}'. "
            "Valid values: fastrtps1, fastdds2, cyclonedds")
  endif()

  if(CYBERRT_DDS_BACKEND STREQUAL "fastrtps1")
    cyberrt_select_dds_fastrtps1()
  elseif(CYBERRT_DDS_BACKEND STREQUAL "fastdds2")
    cyberrt_select_dds_fastdds2()
  elseif(CYBERRT_DDS_BACKEND STREQUAL "cyclonedds")
    cyberrt_select_dds_cyclonedds()
  endif()

  if(NOT TARGET cyberrt_dds::backend)
    message(FATAL_ERROR
            "DDS backend '${CYBERRT_DDS_BACKEND}' did not provide target "
            "cyberrt_dds::backend (see cmake/CyberRTDdsBackend.cmake)")
  endif()

  # Re-export backend outputs to the caller (root) scope.
  set(CYBERRT_DDS_BACKEND_SOURCES
      "${CYBERRT_DDS_BACKEND_SOURCES}" PARENT_SCOPE)
  set(CYBERRT_DDS_BACKEND_EXTRA_SOURCES
      "${CYBERRT_DDS_BACKEND_EXTRA_SOURCES}" PARENT_SCOPE)
  set(CYBERRT_DDS_BUILD_RPATH
      "${CYBERRT_DDS_BUILD_RPATH}" PARENT_SCOPE)
  set(CYBERRT_DDS_INSTALL_RPATH
      "${CYBERRT_DDS_INSTALL_RPATH}" PARENT_SCOPE)
  set(CYBERRT_DDS_VENDORED_LIB_DIR
      "${CYBERRT_DDS_VENDORED_LIB_DIR}" PARENT_SCOPE)
  set(CYBERRT_DDS_VENDORED_ARCH
      "${CYBERRT_DDS_VENDORED_ARCH}" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------
# Backend: Fast-RTPS 1.x (vendored Apollo prebuilt binaries)
#
# Layout: third_party/fastrtps/<arch>/{include,lib}, <arch> = x86_64|aarch64.
# Source: fast-rtps-1.5.0-1.prebuilt.<arch>.tar.gz from
#   https://apollo-system.cdn.bcebos.com/archive/6.0/
# ---------------------------------------------------------------------------
function(cyberrt_select_dds_fastrtps1)
  if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
    set(_arch "x86_64")
  elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
    set(_arch "aarch64")
  else()
    message(FATAL_ERROR
            "Unsupported architecture: ${CMAKE_SYSTEM_PROCESSOR} "
            "(only x86_64 and aarch64 are supported)")
  endif()

  set(_prefix "${CMAKE_SOURCE_DIR}/third_party/fastrtps/${_arch}")
  if(NOT EXISTS "${_prefix}/lib/libfastrtps.so")
    message(FATAL_ERROR
            "Fast-RTPS 1.5.0 prebuilt not found for ${CMAKE_SYSTEM_PROCESSOR}. "
            "Download fast-rtps-1.5.0-1.prebuilt.<arch>.tar.gz from "
            "https://apollo-system.cdn.bcebos.com/archive/6.0/ and extract "
            "{include,lib} into third_party/fastrtps/<arch>/")
  endif()

  # Fast-RTPS 1.5 public headers include asio.hpp (header-only dependency).
  find_path(ASIO_INCLUDE_DIR NAMES asio.hpp REQUIRED)

  add_library(cyberrt_dds::fastrtps1 INTERFACE IMPORTED GLOBAL)
  set_target_properties(cyberrt_dds::fastrtps1 PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES
      "${_prefix}/include;${ASIO_INCLUDE_DIR}"
    INTERFACE_LINK_LIBRARIES
      "${_prefix}/lib/libfastrtps.so;${_prefix}/lib/libfastcdr.so")
  target_compile_definitions(cyberrt_dds::fastrtps1 INTERFACE
    CYBERRT_DDS_BACKEND_FASTRTPS1
    CYBERRT_FASTRTPS_MAJOR=1)
  add_library(cyberrt_dds::backend ALIAS cyberrt_dds::fastrtps1)

  file(GLOB _sources CONFIGURE_DEPENDS
       "${CMAKE_SOURCE_DIR}/cyber/transport/dds/backend/fastrtps/*.cc")

  set(CYBERRT_DDS_BACKEND_SOURCES "${_sources}" PARENT_SCOPE)
  set(CYBERRT_DDS_BACKEND_EXTRA_SOURCES "" PARENT_SCOPE)
  # The prebuilt .so files are loaded by name; make sure the loader finds
  # them (and their siblings) in the vendored lib dir.
  set(CYBERRT_DDS_BUILD_RPATH "${_prefix}/lib" PARENT_SCOPE)
  set(CYBERRT_DDS_INSTALL_RPATH
      "$ORIGIN/../third_party/fastrtps/${_arch}/lib" PARENT_SCOPE)
  set(CYBERRT_DDS_VENDORED_LIB_DIR "${_prefix}/lib" PARENT_SCOPE)
  set(CYBERRT_DDS_VENDORED_ARCH "${_arch}" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------
# Backend: FastDDS 2.x (system package, legacy fastrtps API)
#
# Requires Ubuntu packages: libfastrtps-dev libfastcdr-dev.
# ---------------------------------------------------------------------------
function(cyberrt_select_dds_fastdds2)
  find_package(fastrtps CONFIG REQUIRED)
  find_package(fastcdr CONFIG REQUIRED)

  add_library(cyberrt_dds::fastdds2 INTERFACE IMPORTED GLOBAL)
  set_target_properties(cyberrt_dds::fastdds2 PROPERTIES
    INTERFACE_LINK_LIBRARIES "fastrtps;fastcdr")
  target_compile_definitions(cyberrt_dds::fastdds2 INTERFACE
    CYBERRT_DDS_BACKEND_FASTDDS2
    CYBERRT_FASTRTPS_MAJOR=2)
  add_library(cyberrt_dds::backend ALIAS cyberrt_dds::fastdds2)

  # FastDDS 2.x shares the legacy-fastrtps backend sources with fastrtps1;
  # the API differences are handled by CYBERRT_FASTRTPS_MAJOR.
  file(GLOB _sources CONFIGURE_DEPENDS
       "${CMAKE_SOURCE_DIR}/cyber/transport/dds/backend/fastrtps/*.cc")

  set(CYBERRT_DDS_BACKEND_SOURCES "${_sources}" PARENT_SCOPE)
  set(CYBERRT_DDS_BACKEND_EXTRA_SOURCES "" PARENT_SCOPE)
  set(CYBERRT_DDS_BUILD_RPATH "" PARENT_SCOPE)
  set(CYBERRT_DDS_INSTALL_RPATH "" PARENT_SCOPE)
  set(CYBERRT_DDS_VENDORED_LIB_DIR "" PARENT_SCOPE)
  set(CYBERRT_DDS_VENDORED_ARCH "" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------
# Backend: CycloneDDS (system package)
#
# Requires Ubuntu packages: cyclonedds-dev cyclonedds-tools.
# Supported system versions (validated):
#   - Ubuntu 22.04 (jammy): CycloneDDS 0.8.2, iceoryx 1.x
#   - Ubuntu 24.04 (noble): CycloneDDS 0.10.4, iceoryx 2.x
#
# The underlay message type support is generated at build time with the
# system idlc from cmake/underlay_message.idl, so it always matches the
# installed ddsc version; nothing version-specific is stored in the repo.
# ---------------------------------------------------------------------------
function(cyberrt_select_dds_cyclonedds)
  find_package(CycloneDDS CONFIG REQUIRED)

  # idlc is a HOST tool: it runs on the build machine and emits target-
  # agnostic C sources, which are then compiled by the target compiler.
  # Always look it up on the host and never inside the cross sysroot, even
  # when a toolchain sets CMAKE_FIND_ROOT_PATH_MODE_PROGRAM to ONLY.
  find_program(CYCLONEDDS_IDLC_EXECUTABLE NAMES idlc
               NO_CMAKE_FIND_ROOT_PATH)
  if(NOT CYCLONEDDS_IDLC_EXECUTABLE)
    message(FATAL_ERROR
            "idlc not found. Install the CycloneDDS IDL compiler, e.g. "
            "Ubuntu: sudo apt-get install -y cyclonedds-tools")
  endif()

  set(_idl "${_CYBERRT_DDS_MODULE_DIR}/underlay_message.idl")
  set(_gen "${CMAKE_BINARY_DIR}/generated/cyclonedds/underlay")
  file(MAKE_DIRECTORY "${_gen}")

  # Both idlc 0.8.x and 0.10.x write the generated .c/.h next to the input
  # basename in the working directory when no -o/-b is given, so run it with
  # the working directory set to the build-tree output dir.
  add_custom_command(
    OUTPUT
      "${_gen}/underlay_message.c"
      "${_gen}/underlay_message.h"
    COMMAND "${CYCLONEDDS_IDLC_EXECUTABLE}" "${_idl}"
    WORKING_DIRECTORY "${_gen}"
    DEPENDS "${_idl}" "${CYCLONEDDS_IDLC_EXECUTABLE}"
    COMMENT "Generating CycloneDDS underlay message type support (idlc)"
    VERBATIM)

  add_custom_target(cyberrt_cyclonedds_generate ALL
    DEPENDS
      "${_gen}/underlay_message.c"
      "${_gen}/underlay_message.h")

  add_library(cyberrt_dds::cyclonedds INTERFACE IMPORTED GLOBAL)
  set_target_properties(cyberrt_dds::cyclonedds PROPERTIES
    INTERFACE_LINK_LIBRARIES "CycloneDDS::ddsc"
    INTERFACE_INCLUDE_DIRECTORIES "${_gen}")
  target_compile_definitions(cyberrt_dds::cyclonedds INTERFACE
    CYBERRT_DDS_BACKEND_CYCLONEDDS)
  add_library(cyberrt_dds::backend ALIAS cyberrt_dds::cyclonedds)

  file(GLOB _sources CONFIGURE_DEPENDS
       "${CMAKE_SOURCE_DIR}/cyber/transport/dds/backend/cyclonedds/*.cc")

  set(CYBERRT_DDS_BACKEND_SOURCES "${_sources}" PARENT_SCOPE)
  set(CYBERRT_DDS_BACKEND_EXTRA_SOURCES
      "${_gen}/underlay_message.c" PARENT_SCOPE)
  set(CYBERRT_DDS_BUILD_RPATH "" PARENT_SCOPE)
  set(CYBERRT_DDS_INSTALL_RPATH "" PARENT_SCOPE)
  set(CYBERRT_DDS_VENDORED_LIB_DIR "" PARENT_SCOPE)
  set(CYBERRT_DDS_VENDORED_ARCH "" PARENT_SCOPE)
endfunction()
