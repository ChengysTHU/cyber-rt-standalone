add_executable(talker_listener_demo talker_listener_demo.cc)
target_link_libraries(talker_listener_demo PRIVATE cyber)

add_executable(task_timer_demo task_timer_demo.cc)
target_link_libraries(task_timer_demo PRIVATE cyber)

add_executable(talker_proc talker_proc.cc)
target_link_libraries(talker_proc PRIVATE cyber)

add_executable(listener_proc listener_proc.cc)
target_link_libraries(listener_proc PRIVATE cyber)

add_executable(logger_test_demo logger_test_demo.cc)
target_link_libraries(logger_test_demo PRIVATE cyber)

add_executable(logger_check_fail_demo logger_check_fail_demo.cc)
target_link_libraries(logger_check_fail_demo PRIVATE cyber)

add_executable(logger_sink_demo logger_sink_demo.cc)
target_link_libraries(logger_sink_demo PRIVATE cyber)

add_executable(logger_custom_sink_demo logger_custom_sink_demo.cc)
target_link_libraries(logger_custom_sink_demo PRIVATE cyber)

# Example message library (cyberidl) + talker/listener using real protos.
add_subdirectory(msgs)

add_executable(msg_talker_proc msg_talker_proc.cc)
target_link_libraries(msg_talker_proc PRIVATE cyber example_msgs)

add_executable(msg_listener_proc msg_listener_proc.cc)
target_link_libraries(msg_listener_proc PRIVATE cyber example_msgs)

add_executable(coroutine_demo coroutine_demo.cc)
target_link_libraries(coroutine_demo PRIVATE cyber)
