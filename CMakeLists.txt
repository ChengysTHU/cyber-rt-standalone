cmake_minimum_required(VERSION 3.16)

project(cyberrt VERSION 1.0.0 LANGUAGES C CXX ASM)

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
option(CYBERRT_USE_REAL_BVAR
       "Link real brpc bvar instead of the no-op shim (requires external bvar)" OFF)

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------
find_package(Protobuf REQUIRED)
find_package(glog REQUIRED)
find_package(gflags REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(TinyXML2 REQUIRED)

find_library(UUID_LIBRARY NAMES uuid REQUIRED)
find_path(UUID_INCLUDE_DIR NAMES uuid/uuid.h REQUIRED)

# ---------------------------------------------------------------------------
# DDS backend selection
#
# Each backend owns its library import and source selection in
# third_party/<backend>/CMakeLists.txt and exposes an interface target
# aliased as cyberrt_dds::backend.  The root only maps the option to the
# third_party subdirectory, imports it, and validates the exposed target.
# ---------------------------------------------------------------------------
set(CYBERRT_DDS_BACKEND "fastrtps1" CACHE STRING
    "DDS backend: fastrtps1 | fastdds2 | cyclonedds")
set_property(CACHE CYBERRT_DDS_BACKEND PROPERTY STRINGS
             fastrtps1 fastdds2 cyclonedds)

if(NOT CYBERRT_DDS_BACKEND MATCHES "^(fastrtps1|fastdds2|cyclonedds)$")
  message(FATAL_ERROR
          "Unknown CYBERRT_DDS_BACKEND '${CYBERRT_DDS_BACKEND}'. "
          "Valid values: fastrtps1, fastdds2, cyclonedds")
endif()

# third_party directory of the selected backend; "fastrtps1" is the only
# name that does not match its directory (third_party/fastrtps).
if(CYBERRT_DDS_BACKEND STREQUAL "fastrtps1")
  set(CYBERRT_DDS_TP_DIR "third_party/fastrtps")
else()
  set(CYBERRT_DDS_TP_DIR "third_party/${CYBERRT_DDS_BACKEND}")
endif()

# Import the selected backend's configuration (libraries, sources, RPATH...).
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/${CYBERRT_DDS_TP_DIR}")
if(NOT TARGET cyberrt_dds::backend)
  message(FATAL_ERROR
          "DDS backend '${CYBERRT_DDS_BACKEND}' did not provide target "
          "cyberrt_dds::backend (see "
          "${CYBERRT_DDS_TP_DIR}/CMakeLists.txt)")
endif()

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
# backend directories from the recursive glob to avoid double compilation.
list(FILTER CYBER_CORE_SOURCES EXCLUDE REGEX
     ".*/cyber/transport/dds/backend/.*")
# The backend CMakeLists hands in its source files and may also provide extra
# sources (e.g. the build-time generated CycloneDDS idlc type support).
# Extra sources are produced by build-time custom commands in the backend's
# own CMakeLists, so mark them GENERATED.
if(CYBERRT_DDS_BACKEND_EXTRA_SOURCES)
  set_source_files_properties(${CYBERRT_DDS_BACKEND_EXTRA_SOURCES}
    PROPERTIES GENERATED TRUE)
endif()
list(APPEND CYBER_CORE_SOURCES
     ${CYBERRT_DDS_BACKEND_SOURCES}
     ${CYBERRT_DDS_BACKEND_EXTRA_SOURCES})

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

add_library(cyber SHARED
            ${CYBER_CORE_SOURCES}
            ${GENERATED_PROTO_SOURCES})

target_include_directories(cyber PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${GENERATED_DIR}"
  "${UUID_INCLUDE_DIR}")

if(CYBERRT_USE_REAL_BVAR)
  target_include_directories(cyber PRIVATE "${BVAR_INCLUDE_DIR}")
endif()

target_compile_options(cyber PRIVATE
  -faligned-new
  -Wno-deprecated-declarations)

target_link_libraries(cyber PUBLIC
  protobuf::libprotobuf
  protobuf::libprotoc
  glog::glog
  ${GFLAGS_TARGET}
  nlohmann_json::nlohmann_json
  tinyxml2::tinyxml2
  cyberrt_dds::backend
  ${UUID_LIBRARY}
  pthread
  atomic
  rt)

set_target_properties(cyber PROPERTIES
  VERSION ${PROJECT_VERSION}
  SOVERSION ${PROJECT_VERSION_MAJOR}
  BUILD_RPATH "${CYBERRT_DDS_BUILD_RPATH}"
  INSTALL_RPATH "${CYBERRT_DDS_INSTALL_RPATH}")

# ---------------------------------------------------------------------------
# Examples
# ---------------------------------------------------------------------------
if(CYBERRT_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
