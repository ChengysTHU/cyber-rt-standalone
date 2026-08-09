# ---------------------------------------------------------------------------
# Fast-RTPS 1.x backend: vendored Apollo prebuilt binaries.
#
# Layout: third_party/fastrtps/<arch>/{include,lib}
#   <arch> = x86_64 | aarch64
# Source: fast-rtps-1.5.0-1.prebuilt.<arch>.tar.gz from
#   https://apollo-system.cdn.bcebos.com/archive/6.0/
#
# Provides interface target cyberrt_dds::fastrtps1 (aliased as
# cyberrt_dds::backend) carrying include dirs, link libraries, compile
# definitions and the RPATH needed for the vendored shared libraries.
# ---------------------------------------------------------------------------

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
  set(FASTRTPS_ARCH_SUBDIR "x86_64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  set(FASTRTPS_ARCH_SUBDIR "aarch64")
else()
  message(FATAL_ERROR
          "Unsupported architecture: ${CMAKE_SYSTEM_PROCESSOR} "
          "(only x86_64 and aarch64 are supported)")
endif()

set(FASTRTPS_PREFIX "${CMAKE_CURRENT_SOURCE_DIR}/${FASTRTPS_ARCH_SUBDIR}")
if(NOT EXISTS "${FASTRTPS_PREFIX}/lib/libfastrtps.so")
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
    "${FASTRTPS_PREFIX}/include;${ASIO_INCLUDE_DIR}"
  INTERFACE_LINK_LIBRARIES
    "${FASTRTPS_PREFIX}/lib/libfastrtps.so;${FASTRTPS_PREFIX}/lib/libfastcdr.so")
target_compile_definitions(cyberrt_dds::fastrtps1 INTERFACE
  CYBERRT_DDS_BACKEND_FASTRTPS1
  CYBERRT_FASTRTPS_MAJOR=1)

add_library(cyberrt_dds::backend ALIAS cyberrt_dds::fastrtps1)

# CyberRT backend sources (shared with the fastdds2 build; the API
# differences are handled by CYBERRT_FASTRTPS_MAJOR).
file(GLOB CYBERRT_DDS_BACKEND_SOURCES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/../../cyber/transport/dds/backend/fastrtps/*.cc")
set(CYBERRT_DDS_BACKEND_SOURCES ${CYBERRT_DDS_BACKEND_SOURCES} PARENT_SCOPE)

# The prebuilt .so files are loaded by name; make sure the loader finds them
# (and their siblings) in the vendored lib dir at build and install time.
set(CYBERRT_DDS_BUILD_RPATH "${FASTRTPS_PREFIX}/lib" PARENT_SCOPE)
set(CYBERRT_DDS_INSTALL_RPATH
    "$ORIGIN/../third_party/fastrtps/${FASTRTPS_ARCH_SUBDIR}/lib"
    PARENT_SCOPE)
