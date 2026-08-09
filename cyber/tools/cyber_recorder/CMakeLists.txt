# ---------------------------------------------------------------------------
# cyber_recorder: record/playback/... tool for CyberRT channels
#
# Ported from Apollo (cyber/tools/cyber_recorder).  Apollo links optional
# gperftools (-lprofiler -ltcmalloc) for profiling; those are intentionally
# dropped here.
# ---------------------------------------------------------------------------
add_executable(cyber_recorder
  main.cc
  recorder.cc
  info.cc
  recoverer.cc
  spliter.cc
  player/play_task.cc
  player/play_task_buffer.cc
  player/play_task_consumer.cc
  player/play_task_producer.cc
  player/player.cc)

target_link_libraries(cyber_recorder PRIVATE cyber)

install(TARGETS cyber_recorder
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
