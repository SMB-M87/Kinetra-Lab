#pragma once
// The founders' schools on a thread of their own (SMB-M87/Kinetra-Lab#636), so that a window
// keeps drawing while they take seconds: a program asks how many pupils left school and takes
// the founders once all did. The founders follow from the job alone, never from the thread's
// timing, so a run gives what the job gives when called directly. A web page without threads
// (the `web` preset) runs the job inside wait() instead (SMB-M87/Kinetra-Lab#483).

#include "evo/school/founders.h"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <thread>
#include <vector>

namespace evo::school {

/// When a school run does its job.
enum class Start {
    /// On a thread of its own, from the constructor on.
    thread,
    /// On the calling thread, inside the first wait(): for a build that cannot start a
    /// thread, WebAssembly without pthreads.
    on_wait,
};

/// How this build runs a school: Start::on_wait on WebAssembly without threads, else
/// Start::thread.
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
inline constexpr Start platform_start = Start::on_wait;
#else
inline constexpr Start platform_start = Start::thread;
#endif

/// One school run: `job` on a thread of its own from the constructor on, or inside the first
/// wait() (Start::on_wait).
class SchoolRun {
  public:
    /// What the run does: the founders, reporting each pupil that leaves school to the
    /// Graduated it is given, as grazer_founders() and hunter_founder() do.
    using Job = std::function<std::vector<Founder>(const Graduated &)>;

    /// Starts `job` on a new thread, or keeps it for wait() with Start::on_wait; `pupils` is
    /// how many graduations it reports, for graduated(). Throws std::invalid_argument without
    /// a job or without pupils.
    SchoolRun(Job job, std::size_t pupils, Start start = platform_start);
    /// Stops the run at its next graduation when it is still at school, and waits for the
    /// thread: a pupil in the middle of its lessons finishes them first.
    ~SchoolRun();
    SchoolRun(const SchoolRun &) = delete;
    SchoolRun &operator=(const SchoolRun &) = delete;

    /// Pupils that left school so far, at most pupils().
    std::size_t graduated() const { return std::min(graduated_.load(), pupils_); }
    /// Pupils the run reports in all.
    std::size_t pupils() const { return pupils_; }
    /// Blocks the calling thread until the job ended, running it there with Start::on_wait;
    /// done() holds after it.
    void wait();
    /// When this run does its job.
    Start start() const { return start_; }
    /// Whether the job ended, with founders or with an error.
    bool done() const { return done_.load(); }
    /// The founders, once done(); rethrows what the job threw. Throws std::logic_error before
    /// done() and on a second call.
    std::vector<Founder> take();

  private:
    /// Does `job`, counting its graduations, and keeps its founders or its error.
    void run(const Job &job);

    std::size_t pupils_;
    Start start_;
    /// The job, until wait() runs it (Start::on_wait).
    Job pending_;
    std::atomic<std::size_t> graduated_{0};
    std::atomic<bool> done_{false};
    std::atomic<bool> stopping_{false};
    bool taken_{false};
    std::vector<Founder> founders_;
    std::exception_ptr error_;
    std::thread thread_;
};

} // namespace evo::school
