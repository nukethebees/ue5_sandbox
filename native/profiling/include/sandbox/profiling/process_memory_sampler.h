#pragma once

#if defined(_WIN32)
#include <sandbox/profiling/memory.h>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <stop_token>
#include <thread>

namespace ioj::profiling {
class ProcessMemorySampler {
  public:
    ProcessMemorySampler() {
        record_process_memory();
        thread_ = std::jthread{[](std::stop_token stop) {
            std::mutex mutex;
            std::unique_lock lock{mutex};
            std::condition_variable_any wake;
            while (!stop.stop_requested()) {
                wake.wait_for(lock, stop, std::chrono::milliseconds{250}, [] { return false; });
                if (!stop.stop_requested()) {
                    record_process_memory();
                }
            }
        }};
    }

    ~ProcessMemorySampler() {
        thread_.request_stop();
        thread_.join();
        record_process_memory();
    }
    ProcessMemorySampler(ProcessMemorySampler const&) = delete;
    auto operator=(ProcessMemorySampler const&) -> ProcessMemorySampler& = delete;

  private:
    std::jthread thread_;
};
}
#endif
