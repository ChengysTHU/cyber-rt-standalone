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
# Vendored Fast-RTPS 1.5.0 (Apollo official prebuilt binaries)
# Layout: third_party/fastrtps/<arch>/{include,lib}
#   x86_64  <- fast-rtps-1.5.0-1.prebuilt.x86_64.tar.gz
#   aarch64 <- fast-rtps-1.5.0-1.prebuilt.aarch64.tar.gz
# ---------------------------------------------------------------------------
set(FASTRTPS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/fastrtps")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
  set(FASTRTPS_ARCH_DIR "${FASTRTPS_ROOT}/x86_64")
  set(FASTRTPS_ARCH_SUBDIR "x86_64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  set(FASTRTPS_ARCH_DIR "${FASTRTPS_ROOT}/aarch64")
  set(FASTRTPS_ARCH_SUBDIR "aarch64")
else()
  message(FATAL_ERROR
          "Unsupported architecture: ${CMAKE_SYSTEM_PROCESSOR} "
          "(only x86_64 and aarch64 are supported)")
endif()

if(NOT EXISTS "${FASTRTPS_ARCH_DIR}/lib/libfastrtps.so")
  message(FATAL_ERROR
          "Fast-RTPS 1.5.0 prebuilt not found for ${CMAKE_SYSTEM_PROCESSOR}. "
          "Download fast-rtps-1.5.0-1.prebuilt.<arch>.tar.gz from "
          "https://apollo-system.cdn.bcebos.com/archive/6.0/ and extract "
          "{include,lib} into third_party/fastrtps/<arch>/")
endif()

# Fast-RTPS 1.5 public headers include asio.hpp (header-only).
find_path(ASIO_INCLUDE_DIR NAMES asio.hpp REQUIRED)

# Make the vendored Fast-RTPS shared libraries discoverable at runtime.
set(CMAKE_BUILD_RPATH "${FASTRTPS_ARCH_DIR}/lib")
set(CMAKE_INSTALL_RPATH "$ORIGIN/../third_party/fastrtps/${FASTRTPS_ARCH_SUBDIR}/lib")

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
  "${UUID_INCLUDE_DIR}"
  "${FASTRTPS_ARCH_DIR}/include"
  "${ASIO_INCLUDE_DIR}")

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
  "${FASTRTPS_ARCH_DIR}/lib/libfastrtps.so"
  "${FASTRTPS_ARCH_DIR}/lib/libfastcdr.so"
  ${UUID_LIBRARY}
  pthread
  atomic
  rt)

set_target_properties(cyber PROPERTIES
  VERSION ${PROJECT_VERSION}
  SOVERSION ${PROJECT_VERSION_MAJOR})

# ---------------------------------------------------------------------------
# Examples
# ---------------------------------------------------------------------------
if(CYBERRT_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()
