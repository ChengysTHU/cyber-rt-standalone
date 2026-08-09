cmake_minimum_required(VERSION 3.16)

project(cyberrt VERSION 1.0.0 LANGUAGES C CXX ASM)

include(GNUInstallDirs)

# ---------------------------------------------------------------------------
# CyberRT standalone build
# Extracted from Apollo (v11.0.0) cyber/, converted from Bazel to CMake.
# Targets Linux x86_64 / aarch64 with C++17.
# ---------------------------------------------------------------------------

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(CYBERRT_BUILD_EXAMPLES "Build CyberRT examples" ON)
option(CYBERRT_BUILD_TOOLS
       "Build CyberRT tools (cyberidl and future Apollo tool imports)" ON)
option(CYBERRT_USE_REAL_BVAR
       "Link real brpc bvar instead of the no-op shim (requires external bvar)" OFF)
set(CYBERRT_DEFAULT_WORK_ROOT "" CACHE STRING
    "Compile-time fallback work root, e.g. /opt/cyberrt/cyber. Empty uses dladdr discovery from libcyber.so.")
set(CYBERRT_THREAD_STACK_SIZE "8388608" CACHE STRING
    "Default worker thread stack size in bytes (musl's default is only 128 KiB)")

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------
# protoc is a HOST tool: it runs on the build machine and emits target-
# agnostic C++ sources that are later compiled by the target compiler.
# Always look it up on the host, never inside the cross sysroot (same rule
# as the CycloneDDS idlc lookup), even when a cross toolchain sets
# CMAKE_FIND_ROOT_PATH_MODE_PROGRAM to ONLY.
# NO_CMAKE_PATH: in cross builds CMAKE_PREFIX_PATH usually points at the
# target sysroot, whose protoc (if present) cannot run on the host.  Restrict
# the search to the host PATH; override with -DProtobuf_PROTOC_EXECUTABLE=...
find_program(Protobuf_PROTOC_EXECUTABLE NAMES protoc
             NO_CMAKE_FIND_ROOT_PATH NO_CMAKE_PATH)
if(NOT Protobuf_PROTOC_EXECUTABLE)
  message(FATAL_ERROR
          "protoc not found on the build host. Install protobuf-compiler "
          "(Ubuntu: sudo apt-get install -y protobuf-compiler).")
endif()

# Prefer the protobuf CONFIG package: on protobuf >= 24 (e.g. Alpine) it
# propagates the absl dependencies that newer protobuf headers reference;
# the FindProtobuf module (used on Ubuntu, which ships no config) does not.
find_package(Protobuf CONFIG QUIET)
if(NOT Protobuf_FOUND AND NOT protobuf_FOUND)
  find_package(Protobuf REQUIRED)
endif()

find_package(gflags REQUIRED)

find_library(UUID_LIBRARY NAMES uuid REQUIRED)
find_path(UUID_INCLUDE_DIR NAMES uuid/uuid.h REQUIRED)

# nlohmann_json: header-only; some distros (e.g. Alpine) ship no CMake config.
find_package(nlohmann_json QUIET)
if(nlohmann_json_FOUND)
  set(CYBERRT_NLOHMANN_JSON_TARGET nlohmann_json::nlohmann_json)
else()
  find_path(NLOHMANN_JSON_INCLUDE_DIR NAMES nlohmann/json.hpp REQUIRED)
  add_library(cyberrt_nlohmann_json INTERFACE)
  target_include_directories(cyberrt_nlohmann_json INTERFACE
    "${NLOHMANN_JSON_INCLUDE_DIR}")
  set(CYBERRT_NLOHMANN_JSON_TARGET cyberrt_nlohmann_json)
endif()

# TinyXML2: CMake config on Ubuntu, plain library on Alpine.
find_package(TinyXML2 QUIET)
if(TinyXML2_FOUND)
  set(CYBERRT_TINYXML2_TARGET tinyxml2::tinyxml2)
else()
  find_library(TINYXML2_LIBRARY NAMES tinyxml2 REQUIRED)
  find_path(TINYXML2_INCLUDE_DIR NAMES tinyxml2.h REQUIRED)
  add_library(cyberrt_tinyxml2 UNKNOWN IMPORTED)
  set_target_properties(cyberrt_tinyxml2 PROPERTIES
    IMPORTED_LOCATION "${TINYXML2_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${TINYXML2_INCLUDE_DIR}")
  set(CYBERRT_TINYXML2_TARGET cyberrt_tinyxml2)
endif()

# gflags target name differs across distros (gflags::gflags upstream,
# gflags::gflags_shared on Ubuntu); pick whatever the package provides.
if(TARGET gflags::gflags)
  set(CYBERRT_GFLAGS_TARGET gflags::gflags)
elseif(TARGET gflags::gflags_shared)
  set(CYBERRT_GFLAGS_TARGET gflags::gflags_shared)
else()
  set(CYBERRT_GFLAGS_TARGET gflags)
endif()

# ---------------------------------------------------------------------------
# DDS backend selection
#
# All find/import logic lives in cmake/CyberRTDdsBackend.cmake; third_party/
# only holds vendored third-party libraries and contains no build/find
# logic.  The selected backend exposes interface target cyberrt_dds::backend
# and exports CYBERRT_DDS_BACKEND_SOURCES / _EXTRA_SOURCES / RPATH vars.
# ---------------------------------------------------------------------------
include(cmake/CyberRTDdsBackend.cmake)
cyberrt_select_dds_backend()

include(cmake/CyberRTLoggerBackend.cmake)
cyberrt_select_logger_backend()

if(CYBERRT_USE_REAL_BVAR)
  find_path(BVAR_INCLUDE_DIR NAMES bvar/bvar.h REQUIRED)
endif()

# ---------------------------------------------------------------------------
# Protobuf code generation
# ---------------------------------------------------------------------------
set(CYBER_PROTO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/cyber/proto")
file(GLOB CYBER_PROTO_FILES "${CYBER_PROTO_DIR}/*.proto")
set(GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")

set(GENERATED_PROTO_SOURCES "")
set(GENERATED_PROTO_HEADERS "")
foreach(proto_file ${CYBER_PROTO_FILES})
  get_filename_component(proto_name "${proto_file}" NAME_WE)
  list(APPEND GENERATED_PROTO_SOURCES
       "${GENERATED_DIR}/cyber/proto/${proto_name}.pb.cc")
  list(APPEND GENERATED_PROTO_HEADERS
       "${GENERATED_DIR}/cyber/proto/${proto_name}.pb.h")
endforeach()

add_custom_command(
  OUTPUT ${GENERATED_PROTO_SOURCES} ${GENERATED_PROTO_HEADERS}
  COMMAND ${CMAKE_COMMAND} -E make_directory "${GENERATED_DIR}"
  COMMAND protobuf::protoc
          --proto_path=${CMAKE_CURRENT_SOURCE_DIR}
          --cpp_out=${GENERATED_DIR}
          ${CYBER_PROTO_FILES}
  DEPENDS ${CYBER_PROTO_FILES} protobuf::protoc
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
  COMMENT "Generating CyberRT protobuf C++ sources"
  VERBATIM)

# ---------------------------------------------------------------------------
# Core library
# ---------------------------------------------------------------------------
file(GLOB_RECURSE CYBER_CORE_SOURCES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/cyber/*.cc")
# Backend sources are selected by the backend's own CMakeLists; exclude the
# backend and tools directories from the recursive glob to avoid double
# compilation (tools are built as separate executables).
list(FILTER CYBER_CORE_SOURCES EXCLUDE REGEX
     ".*/cyber/transport/dds/backend/.*|.*/cyber/logger/backend/.*|.*/cyber/tools/.*")
# The DDS backend module hands in its source files and may also provide extra
# sources (e.g. the build-time generated CycloneDDS idlc type support).
# Extra sources are produced by build-time custom commands, so mark GENERATED.
if(CYBERRT_DDS_BACKEND_EXTRA_SOURCES)
  set_source_files_properties(${CYBERRT_DDS_BACKEND_EXTRA_SOURCES}
    PROPERTIES GENERATED TRUE)
endif()
list(APPEND CYBER_CORE_SOURCES
     ${CYBERRT_DDS_BACKEND_SOURCES}
     ${CYBERRT_DDS_BACKEND_EXTRA_SOURCES}
     ${CYBERRT_LOGGER_BACKEND_SOURCES})

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
  list(APPEND CYBER_CORE_SOURCES
       "${CMAKE_CURRENT_SOURCE_DIR}/cyber/croutine/detail/swap_x86_64.S")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  list(APPEND CYBER_CORE_SOURCES
       "${CMAKE_CURRENT_SOURCE_DIR}/cyber/croutine/detail/swap_aarch64.S")
else()
  message(FATAL_ERROR
          "Unsupported architecture: ${CMAKE_SYSTEM_PROCESSOR} "
          "(only x86_64 and aarch64 are supported)")
endif()

add_library(cyber_proto SHARED ${GENERATED_PROTO_SOURCES})

target_include_directories(cyber_proto PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<BUILD_INTERFACE:${GENERATED_DIR}>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

target_link_libraries(cyber_proto PUBLIC
  protobuf::libprotobuf
  protobuf::libprotoc)

set_target_properties(cyber_proto PROPERTIES
  VERSION ${PROJECT_VERSION}
  SOVERSION ${PROJECT_VERSION_MAJOR}
  EXPORT_NAME proto)

add_library(cyber SHARED ${CYBER_CORE_SOURCES})

target_include_directories(cyber PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<BUILD_INTERFACE:${GENERATED_DIR}>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

target_include_directories(cyber PRIVATE
  "${UUID_INCLUDE_DIR}")

if(CYBERRT_USE_REAL_BVAR)
  target_include_directories(cyber PRIVATE "${BVAR_INCLUDE_DIR}")
  target_compile_definitions(cyber PRIVATE CYBERRT_USE_REAL_BVAR)
endif()

if(CYBERRT_DEFAULT_WORK_ROOT)
  target_compile_definitions(cyber PRIVATE
    CYBERRT_DEFAULT_WORK_ROOT="${CYBERRT_DEFAULT_WORK_ROOT}")
endif()
target_compile_definitions(cyber PRIVATE
  CYBERRT_THREAD_STACK_SIZE=${CYBERRT_THREAD_STACK_SIZE})

target_compile_options(cyber PRIVATE
  -faligned-new
  -Wno-deprecated-declarations)

target_link_libraries(cyber PUBLIC
  cyber_proto)

# Everything except protobuf (via cyber_proto) is private to libcyber:
# it is an implementation detail and must not leak into the link interface
# of consumers that link libcyber.so.
target_link_libraries(cyber PRIVATE
  ${CYBERRT_GFLAGS_TARGET}
  ${CYBERRT_NLOHMANN_JSON_TARGET}
  ${CYBERRT_TINYXML2_TARGET}
  cyberrt_logger::backend
  cyberrt_dds::backend
  ${UUID_LIBRARY}
  pthread
  atomic
  rt)

set_target_properties(cyber PROPERTIES
  VERSION ${PROJECT_VERSION}
  SOVERSION ${PROJECT_VERSION_MAJOR}
  EXPORT_NAME cyberrt
  BUILD_RPATH "${CYBERRT_DDS_BUILD_RPATH}"
  INSTALL_RPATH "${CYBERRT_DDS_INSTALL_RPATH}")

# ---------------------------------------------------------------------------
# Install / packaging
#
# Public surface installed for consumers:
#   - libcyber.so / libcyber_proto.so (+ SOVERSION symlinks)
#   - cyber/**/*.h (backend implementation headers excluded)
#   - generated cyber/proto/*.pb.h
#   - CMake package (cyberrtConfig.cmake + cyberrtTargets.cmake) and
#     pkg-config file (cyberrt.pc)
#
# Private dependencies (glog/spdlog/dds/uuid/tinyxml2/nlohmann_json) are not
# part of the exported link interface: binary consumers never get dragged
# into them.  pkg-config carries them only in Requires.private/Libs.private
# for static-linking completeness.
# ---------------------------------------------------------------------------
include(CMakePackageConfigHelpers)

install(TARGETS cyber cyber_proto
        EXPORT cyberrtTargets
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/cyber/"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/cyber"
        FILES_MATCHING PATTERN "*.h"
        PATTERN "backend" EXCLUDE)

install(FILES ${GENERATED_PROTO_HEADERS}
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/cyber/proto")

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/cyber/conf/"
        DESTINATION "cyber/conf")

# Vendored Fast-RTPS 1.x runtime libraries (fastrtps1 backend only): libcyber
# loads them via its INSTALL_RPATH ($ORIGIN/../third_party/fastrtps/<arch>/lib).
if(CYBERRT_DDS_BACKEND STREQUAL "fastrtps1")
  file(GLOB _cyberrt_fastrtps_install_libs
       "${CYBERRT_DDS_VENDORED_LIB_DIR}/libfastrtps.so*"
       "${CYBERRT_DDS_VENDORED_LIB_DIR}/libfastcdr.so*")
  install(FILES ${_cyberrt_fastrtps_install_libs}
          DESTINATION "third_party/fastrtps/${CYBERRT_DDS_VENDORED_ARCH}/lib")
endif()

# CMake package: find_package(cyberrt)
set(CYBERRT_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/cyberrt")

configure_package_config_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cyberrtConfig.cmake.in"
  "${CMAKE_CURRENT_BINARY_DIR}/cyberrtConfig.cmake"
  INSTALL_DESTINATION "${CYBERRT_INSTALL_CMAKEDIR}")

write_basic_package_version_file(
  "${CMAKE_CURRENT_BINARY_DIR}/cyberrtConfigVersion.cmake"
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion)

install(EXPORT cyberrtTargets
        FILE cyberrtTargets.cmake
        NAMESPACE cyberrt::
        DESTINATION "${CYBERRT_INSTALL_CMAKEDIR}")

install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CyberRTMessage.cmake"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cyberrtMsgCheck.cmake"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cyberrtMessageConfig.cmake.in"
        DESTINATION "${CYBERRT_INSTALL_CMAKEDIR}")

install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/cyberrtConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/cyberrtConfigVersion.cmake"
        DESTINATION "${CYBERRT_INSTALL_CMAKEDIR}")

# pkg-config: pkg-config --cflags --libs cyberrt
#
# Public requirement is protobuf only (through cyber_proto).  Private
# dependencies are injected per selected backend below and only appear in
# Requires.private / Libs.private.
set(CYBERRT_PC_PRIVATE_REQUIRES "tinyxml2;uuid;nlohmann_json")
set(CYBERRT_PC_PRIVATE_LIBS "-pthread")

if(CYBERRT_LOGGER_BACKEND STREQUAL "glog")
  list(APPEND CYBERRT_PC_PRIVATE_REQUIRES "libglog")
elseif(CYBERRT_LOGGER_BACKEND STREQUAL "spdlog")
  list(APPEND CYBERRT_PC_PRIVATE_REQUIRES "spdlog")
endif()

if(CYBERRT_DDS_BACKEND STREQUAL "fastrtps1")
  list(APPEND CYBERRT_PC_PRIVATE_LIBS
       "-L\${prefix}/third_party/fastrtps/${CYBERRT_DDS_VENDORED_ARCH}/lib"
       "-lfastrtps"
       "-lfastcdr")
elseif(CYBERRT_DDS_BACKEND STREQUAL "fastdds2")
  list(APPEND CYBERRT_PC_PRIVATE_LIBS "-lfastrtps" "-lfastcdr")
elseif(CYBERRT_DDS_BACKEND STREQUAL "cyclonedds")
  list(APPEND CYBERRT_PC_PRIVATE_LIBS "-lddsc")
endif()

string(JOIN " " CYBERRT_PC_PRIVATE_REQUIRES ${CYBERRT_PC_PRIVATE_REQUIRES})
string(JOIN " " CYBERRT_PC_PRIVATE_LIBS ${CYBERRT_PC_PRIVATE_LIBS})

configure_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cyberrt.pc.in"
  "${CMAKE_CURRENT_BINARY_DIR}/cyberrt.pc"
  @ONLY)

install(FILES "${CMAKE_CURRENT_BINARY_DIR}/cyberrt.pc"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")

# ---------------------------------------------------------------------------
# Tools
#
# Each tool lives in cyber/tools/<name>/ with its own CMakeLists.txt
# (mirrors the Apollo layout); new tools are added there instead of growing
# the root file.
# ---------------------------------------------------------------------------
if(CYBERRT_BUILD_TOOLS)
  add_subdirectory(cyber/tools)
endif()

# Message library generator for in-tree consumers (examples/msgs).  The same
# module is installed with the package for external find_package users.
include(cmake/CyberRTMessage.cmake)

# ---------------------------------------------------------------------------
# Examples
# ---------------------------------------------------------------------------
if(CYBERRT_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
