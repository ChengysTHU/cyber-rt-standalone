add_executable(talker_listener_demo talker_listener_demo.cc)
target_link_libraries(talker_listener_demo PRIVATE cyber)

add_executable(task_timer_demo task_timer_demo.cc)
target_link_libraries(task_timer_demo PRIVATE cyber)

add_executable(talker_proc talker_proc.cc)
target_link_libraries(talker_proc PRIVATE cyber)

add_executable(listener_proc listener_proc.cc)
target_link_libraries(listener_proc PRIVATE cyber)
