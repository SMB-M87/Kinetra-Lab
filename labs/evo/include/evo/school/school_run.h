#pragma once

#include "evo/school/founders.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <thread>
#include <vector>

namespace evo::school {

enum class Start {
    thread,
    on_wait,
};

#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
inline constexpr Start platform_start = Start::on_wait;
#else
inline constexpr Start platform_start = Start::thread;
#endif

class SchoolRun {
  public:
    using Job = std::function<std::vector<Founder>(const Graduated &)>;

    SchoolRun(Job job, std::size_t pupils, Start start = platform_start);
    ~SchoolRun();
    SchoolRun(const SchoolRun &) = delete;
    SchoolRun &operator=(const SchoolRun &) = delete;

    std::size_t graduated() const { return std::min(graduated_.load(), pupils_); }
    std::size_t pupils() const { return pupils_; }
    void wait();
    Start start() const { return start_; }
    bool done() const { return done_.load(); }
    std::vector<Founder> take();

  private:
    void run(const Job &job);

    std::size_t pupils_;
    Start start_;
    Job pending_;
    std::atomic<std::size_t> graduated_{0};
    std::atomic<bool> done_{false};
    std::atomic<bool> stopping_{false};
    bool taken_{false};
    std::vector<Founder> founders_;
    std::exception_ptr error_;
    std::thread thread_;
};

}
