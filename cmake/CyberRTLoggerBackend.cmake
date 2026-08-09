# ===========================================================================
# CyberRT logger backend selection
#
# All find/import logic for the logger backends lives here (same pattern as
# cmake/CyberRTDdsBackend.cmake).  The main CMakeLists.txt simply does:
#
#   include(cmake/CyberRTLoggerBackend.cmake)
#   cyberrt_select_logger_backend()
#
# The selected backend exposes interface target cyberrt_logger::backend and
# exports to the caller scope:
#   CYBERRT_LOGGER_BACKEND_SOURCES  - backend .cc sources (compiled into cyber)
#
# Backends:
#   glog    - default: route records through glog (google::LogMessage),
#             preserving the historical glog-native behavior
#   builtin - self-developed file backend (AsyncLogger + LogFileObject),
#             no external logging dependency
#   spdlog  - write via spdlog rotating file logger, requires spdlog
# ===========================================================================

set(_CYBERRT_LOGGER_MODULE_DIR "${CMAKE_CURRENT_LIST_DIR}")

function(cyberrt_select_logger_backend)
  set(CYBERRT_LOGGER_BACKEND "glog" CACHE STRING
      "Logger backend: glog | builtin | spdlog (default glog)")
  set_property(CACHE CYBERRT_LOGGER_BACKEND PROPERTY STRINGS
               glog builtin spdlog)

  if(NOT CYBERRT_LOGGER_BACKEND MATCHES "^(builtin|glog|spdlog)$")
    message(FATAL_ERROR
            "Unknown CYBERRT_LOGGER_BACKEND '${CYBERRT_LOGGER_BACKEND}'. "
            "Valid values: builtin, glog, spdlog")
  endif()

  if(CYBERRT_LOGGER_BACKEND STREQUAL "builtin")
    cyberrt_select_logger_builtin()
  elseif(CYBERRT_LOGGER_BACKEND STREQUAL "glog")
    cyberrt_select_logger_glog()
  elseif(CYBERRT_LOGGER_BACKEND STREQUAL "spdlog")
    cyberrt_select_logger_spdlog()
  endif()

  if(NOT TARGET cyberrt_logger::backend)
    message(FATAL_ERROR
            "Logger backend '${CYBERRT_LOGGER_BACKEND}' did not provide target "
            "cyberrt_logger::backend (see cmake/CyberRTLoggerBackend.cmake)")
  endif()

  set(CYBERRT_LOGGER_BACKEND_SOURCES
      "${CYBERRT_LOGGER_BACKEND_SOURCES}" PARENT_SCOPE)
endfunction()

# ---------------------------------------------------------------------------
# Backend: builtin (default)
# ---------------------------------------------------------------------------
function(cyberrt_select_logger_builtin)
  file(GLOB _sources CONFIGURE_DEPENDS
       "${CMAKE_SOURCE_DIR}/cyber/logger/backend/builtin/*.cc")
  set(CYBERRT_LOGGER_BACKEND_SOURCES "${_sources}" PARENT_SCOPE)

  add_library(cyberrt_logger::builtin INTERFACE IMPORTED GLOBAL)
  target_compile_definitions(cyberrt_logger::builtin INTERFACE
    CYBERRT_LOGGER_BACKEND_BUILTIN)
  add_library(cyberrt_logger::backend ALIAS cyberrt_logger::builtin)
endfunction()

# ---------------------------------------------------------------------------
# Backend: glog (routes records through google::LogMessage)
# ---------------------------------------------------------------------------
function(cyberrt_select_logger_glog)
  find_package(glog REQUIRED)
  file(GLOB _sources CONFIGURE_DEPENDS
       "${CMAKE_SOURCE_DIR}/cyber/logger/backend/glog/*.cc")
  set(CYBERRT_LOGGER_BACKEND_SOURCES "${_sources}" PARENT_SCOPE)

  add_library(cyberrt_logger::glog INTERFACE IMPORTED GLOBAL)
  target_link_libraries(cyberrt_logger::glog INTERFACE glog::glog)
  target_compile_definitions(cyberrt_logger::glog INTERFACE
    CYBERRT_LOGGER_BACKEND_GLOG)
  add_library(cyberrt_logger::backend ALIAS cyberrt_logger::glog)
endfunction()

# ---------------------------------------------------------------------------
# Backend: spdlog (single rotating file logger)
# ---------------------------------------------------------------------------
function(cyberrt_select_logger_spdlog)
  find_package(spdlog REQUIRED)
  file(GLOB _sources CONFIGURE_DEPENDS
       "${CMAKE_SOURCE_DIR}/cyber/logger/backend/spdlog/*.cc")
  set(CYBERRT_LOGGER_BACKEND_SOURCES "${_sources}" PARENT_SCOPE)

  add_library(cyberrt_logger::spdlog INTERFACE IMPORTED GLOBAL)
  target_link_libraries(cyberrt_logger::spdlog INTERFACE spdlog::spdlog)
  target_compile_definitions(cyberrt_logger::spdlog INTERFACE
    CYBERRT_LOGGER_BACKEND_SPDLOG)
  add_library(cyberrt_logger::backend ALIAS cyberrt_logger::spdlog)
endfunction()
