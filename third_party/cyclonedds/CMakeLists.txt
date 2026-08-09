# ---------------------------------------------------------------------------
# CycloneDDS backend (system package), mirroring the fastdds2 approach.
#
# Requires Ubuntu packages: cyclonedds-dev cyclonedds-tools
# (ships the CycloneDDS CMake config package with target CycloneDDS::ddsc;
#  libddsc0t64/iceoryx runtime deps and the idlc compiler are pulled in
#  automatically).
#
# Supported system versions (validated):
#   - Ubuntu 22.04 (jammy): CycloneDDS 0.8.2, iceoryx 1.x
#   - Ubuntu 24.04 (noble): CycloneDDS 0.10.4, iceoryx 2.x
#
# The underlay message type support is generated at build time with the
# system idlc, so it always matches the installed ddsc version; nothing
# version-specific is stored.  The previous manually-stored generated files
# are kept under underlay/ for reference (see the commented fallback below).
#
# Provides interface target cyberrt_dds::cyclonedds (aliased as
# cyberrt_dds::backend). System libraries need no RPATH.
# ---------------------------------------------------------------------------

find_package(CycloneDDS CONFIG REQUIRED)

# ---------------------------------------------------------------------------
# Build-time generation of the underlay message type support (idlc)
# ---------------------------------------------------------------------------
# idlc is a HOST tool: it runs on the build machine and emits target-agnostic
# C sources, which are then compiled by the target compiler.  Always look it
# up on the host and never inside the cross sysroot, even when a toolchain
# sets CMAKE_FIND_ROOT_PATH_MODE_PROGRAM to ONLY.
find_program(CYCLONEDDS_IDLC_EXECUTABLE NAMES idlc
             NO_CMAKE_FIND_ROOT_PATH)
if(NOT CYCLONEDDS_IDLC_EXECUTABLE)
  message(FATAL_ERROR
          "idlc not found. Install the CycloneDDS IDL compiler, e.g. "
          "Ubuntu: sudo apt-get install -y cyclonedds-tools")
endif()

set(CYCLONEDDS_UNDERLAY_IDL
    "${CMAKE_CURRENT_SOURCE_DIR}/underlay/underlay_message.idl")
set(CYCLONEDDS_UNDERLAY_GEN_DIR
    "${CMAKE_BINARY_DIR}/generated/cyclonedds/underlay")
file(MAKE_DIRECTORY "${CYCLONEDDS_UNDERLAY_GEN_DIR}")

# Both idlc 0.8.x and 0.10.x write the generated .c/.h next to the input
# basename in the working directory when no -o/-b is given, so run it with
# the working directory set to the build-tree output dir.
add_custom_command(
  OUTPUT
    "${CYCLONEDDS_UNDERLAY_GEN_DIR}/underlay_message.c"
    "${CYCLONEDDS_UNDERLAY_GEN_DIR}/underlay_message.h"
  COMMAND "${CYCLONEDDS_IDLC_EXECUTABLE}" "${CYCLONEDDS_UNDERLAY_IDL}"
  WORKING_DIRECTORY "${CYCLONEDDS_UNDERLAY_GEN_DIR}"
  DEPENDS "${CYCLONEDDS_UNDERLAY_IDL}" "${CYCLONEDDS_IDLC_EXECUTABLE}"
  COMMENT "Generating CycloneDDS underlay message type support (idlc)"
  VERBATIM)

# Make the generation rule part of the build graph (a directory with no real
# targets would otherwise drop the custom command).  The rule is emitted in
# this directory's build.make; the root `cyber` target's object rule depends
# on the generated .c directly, so ordering is guaranteed.
add_custom_target(cyberrt_cyclonedds_generate ALL
  DEPENDS
    "${CYCLONEDDS_UNDERLAY_GEN_DIR}/underlay_message.c"
    "${CYCLONEDDS_UNDERLAY_GEN_DIR}/underlay_message.h")

add_library(cyberrt_dds::cyclonedds INTERFACE IMPORTED GLOBAL)
set_target_properties(cyberrt_dds::cyclonedds PROPERTIES
  INTERFACE_LINK_LIBRARIES "CycloneDDS::ddsc"
  INTERFACE_INCLUDE_DIRECTORIES "${CYCLONEDDS_UNDERLAY_GEN_DIR}")
target_compile_definitions(cyberrt_dds::cyclonedds INTERFACE
  CYBERRT_DDS_BACKEND_CYCLONEDDS)

add_library(cyberrt_dds::backend ALIAS cyberrt_dds::cyclonedds)

# CyberRT backend sources.
file(GLOB CYBERRT_DDS_BACKEND_SOURCES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/../../cyber/transport/dds/backend/cyclonedds/*.cc")
set(CYBERRT_DDS_BACKEND_SOURCES ${CYBERRT_DDS_BACKEND_SOURCES} PARENT_SCOPE)

# Build-time generated type support, compiled into libcyber.so by the root
# build through the generic CYBERRT_DDS_BACKEND_EXTRA_SOURCES hook.
set(CYBERRT_DDS_BACKEND_EXTRA_SOURCES
    "${CYCLONEDDS_UNDERLAY_GEN_DIR}/underlay_message.c"
    PARENT_SCOPE)

set(CYBERRT_DDS_BUILD_RPATH "" PARENT_SCOPE)
set(CYBERRT_DDS_INSTALL_RPATH "" PARENT_SCOPE)

# ---------------------------------------------------------------------------
# Manual fallback (kept for reference, do not delete).
#
# Before build-time generation, the idlc output was stored under underlay/
# as underlay_message_v08.{c,h} (CycloneDDS 0.8.x: DDS_OP_TYPE_SEQ) and
# underlay_message_v010.{c,h} (0.10.x: DDS_OP_TYPE_BSQ + XTypes type info),
# selected by the detected system version through the forwarding header
# underlay/underlay_message.h (CYBERRT_CYCLONEDDS_V08).  The generated code
# is version-specific, which is exactly why the build-time idlc step above
# is preferable: the system idlc always matches the system ddsc.
#
#   set(CYCLONEDDS_UNDERLAY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/underlay")
#   if(CycloneDDS_VERSION VERSION_LESS 0.10)
#     set(CYCLONEDDS_UNDERLAY_SRC
#         "${CYCLONEDDS_UNDERLAY_DIR}/underlay_message_v08.c")
#     set(CYCLONEDDS_UNDERLAY_DEFS CYBERRT_CYCLONEDDS_V08)
#   else()
#     set(CYCLONEDDS_UNDERLAY_SRC
#         "${CYCLONEDDS_UNDERLAY_DIR}/underlay_message_v010.c")
#     set(CYCLONEDDS_UNDERLAY_DEFS)
#   endif()
#   ... INTERFACE_INCLUDE_DIRECTORIES "${CYCLONEDDS_UNDERLAY_DIR}" ...
#   target_compile_definitions(cyberrt_dds::cyclonedds INTERFACE
#     CYBERRT_DDS_BACKEND_CYCLONEDDS ${CYCLONEDDS_UNDERLAY_DEFS})
#   set(CYBERRT_DDS_BACKEND_EXTRA_SOURCES "${CYCLONEDDS_UNDERLAY_SRC}"
#       PARENT_SCOPE)
# ---------------------------------------------------------------------------
