# Build-time driver for `cyberidl check` (see CyberRTMessage.cmake).
# Invoked by the cyberrt_msg_check custom target; fails the build when two
# message libraries define the same type name with inconsistent layouts.

if(NOT DEFINED CYBERRT_CYBERIDL OR NOT DEFINED DESC_DIR)
  message(FATAL_ERROR
          "cyberrtMsgCheck.cmake: CYBERRT_CYBERIDL and DESC_DIR are required")
endif()

file(GLOB _descs "${DESC_DIR}/*.desc.pb")
list(SORT _descs)

if(NOT _descs)
  return()
endif()

execute_process(
  COMMAND "${CYBERRT_CYBERIDL}" check ${_descs}
  RESULT_VARIABLE _result)

if(NOT _result EQUAL 0)
  message(FATAL_ERROR
          "CyberRT message type consistency check FAILED "
          "(cyberidl check exit ${_result})")
endif()
