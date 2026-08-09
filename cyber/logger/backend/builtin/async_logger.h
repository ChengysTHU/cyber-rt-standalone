/******************************************************************************
 * Copyright 2018 The Apollo Authors. All Rights Reserved.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *****************************************************************************/

#ifndef CYBER_LOGGER_ASYNC_LOGGER_H_
#define CYBER_LOGGER_ASYNC_LOGGER_H_

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <ctime>
#include <deque>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "cyber/common/macros.h"
#include "cyber/logger/backend/builtin/log_file_object.h"
#include "cyber/logger/log_sink.h"

namespace apollo {
namespace cyber {
namespace logger {

/**
 * @class AsyncLogger
 * @brief Default CyberRT file backend.
 *
 * Receives log records from the LogSinkRegistry, splits them by module and
 * writes each module to its own LogFileObject asynchronously.  Double
 * buffering is preserved: application threads append to the current buffer
 * and wake the logger thread, which swaps in a fresh buffer and writes the
 * accumulated messages to the wrapped file logger.
 */
class AsyncLogger {
 public:
  AsyncLogger();

  ~AsyncLogger();

  /**
   * @brief start the async logger
   */
  void Start();

  /**
   * @brief Stop the thread.  WriteRecord() must not be called after this.
   * REQUIRES: Start() must have been called.
   */
  void Stop();

  /**
   * @brief Enqueue one log record.  Start() must have been called.
   */
  void WriteRecord(LogLevel level, time_t timestamp, int32_t usec,
                   uint32_t tid, const char* file, int line,
                   const std::string& message);

  /**
   * @brief Flush all module files.
   */
  void Flush();

  /**
   * @brief Get the approximate total LOG file size.
   */
  uint32_t LogSize();

  /**
   * @brief get the log thread
   *
   * @return the pointer of log thread
   */
  pthread_t LogThread() { return log_thread_.native_handle(); }

 private:
  struct Msg {
    time_t ts;
    int32_t usec;
    uint32_t tid;
    const char* file;
    int line;
    LogLevel level;
    std::string message;
  };

  void RunThread();
  void FlushBuffer(const std::unique_ptr<std::deque<Msg>>& msg);

  std::thread log_thread_;

  // Count of how many times the writer thread has flushed the buffers.
  std::atomic<uint64_t> flush_count_ = {0};

  // Count of how many times the writer thread has dropped the log messages.
  uint64_t drop_count_ = 0;

  // The buffer to which application threads append new log messages.
  std::unique_ptr<std::deque<Msg>> active_buf_;

  // The buffer currently being flushed by the logger thread.
  std::unique_ptr<std::deque<Msg>> flushing_buf_;

  enum State { INITTED, RUNNING, STOPPED };
  std::atomic<State> state_ = {INITTED};
  std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
  // Guards module_logger_map_: the log thread creates/updates entries while a
  // producer thread hitting FATAL may call Flush() and iterate the same map.
  std::mutex map_mutex_;
  std::unordered_map<std::string, std::unique_ptr<LogFileObject>>
      module_logger_map_;

  DISALLOW_COPY_AND_ASSIGN(AsyncLogger);
};

}  // namespace logger
}  // namespace cyber
}  // namespace apollo

#endif  // CYBER_LOGGER_ASYNC_LOGGER_H_
