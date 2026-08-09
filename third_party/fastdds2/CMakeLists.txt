# ---------------------------------------------------------------------------
# FastDDS 2.x backend: system package (legacy fastrtps API).
#
# Requires Ubuntu packages: libfastrtps-dev libfastcdr-dev
# (Fast DDS 2.x ships the eprosima fastrtps CMake config package).
#
# Provides interface target cyberrt_dds::fastdds2 (aliased as
# cyberrt_dds::backend). System libraries need no RPATH.
# ---------------------------------------------------------------------------

find_package(fastrtps CONFIG REQUIRED)
find_package(fastcdr CONFIG REQUIRED)

add_library(cyberrt_dds::fastdds2 INTERFACE IMPORTED GLOBAL)
set_target_properties(cyberrt_dds::fastdds2 PROPERTIES
  INTERFACE_LINK_LIBRARIES "fastrtps;fastcdr")
target_compile_definitions(cyberrt_dds::fastdds2 INTERFACE
  CYBERRT_DDS_BACKEND_FASTDDS2
  CYBERRT_FASTRTPS_MAJOR=2)

add_library(cyberrt_dds::backend ALIAS cyberrt_dds::fastdds2)

# CyberRT backend sources (shared with the fastrtps1 build; the API
# differences are handled by CYBERRT_FASTRTPS_MAJOR).
file(GLOB CYBERRT_DDS_BACKEND_SOURCES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/../../cyber/transport/dds/backend/fastrtps/*.cc")
set(CYBERRT_DDS_BACKEND_SOURCES ${CYBERRT_DDS_BACKEND_SOURCES} PARENT_SCOPE)

set(CYBERRT_DDS_BUILD_RPATH "" PARENT_SCOPE)
set(CYBERRT_DDS_INSTALL_RPATH "" PARENT_SCOPE)
