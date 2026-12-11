#include "evo/school/school_run.h"

#include <stdexcept>
#include <utility>

namespace evo::school {

namespace {
/// Thrown from a graduation while the run is stopping, to leave the job early.
struct Stopped {};
} // namespace

SchoolRun::SchoolRun(Job job, std::size_t pupils, Start start) : pupils_(pupils), start_(start) {
    if (!job || pupils == 0)
        throw std::invalid_argument("a school run needs a job and pupils");
    if (start_ == Start::on_wait)
        pending_ = std::move(job);
    else
        thread_ = std::thread([this, job = std::move(job)] { run(job); });
}

void SchoolRun::run(const Job &job) {
    const Graduated count = [this](const Graduation &) {
        if (stopping_.load())
            throw Stopped{};
        ++graduated_;
    };
    try {
        founders_ = job(count);
    } catch (const Stopped &) {
        // Left before its end: nobody takes founders from it.
        founders_.clear();
    } catch (...) {
        error_ = std::current_exception();
    }
    // Release: what the job wrote is seen by the thread that reads done() as true.
    done_.store(true);
}

SchoolRun::~SchoolRun() {
    stopping_.store(true);
    if (thread_.joinable())
        thread_.join();
}

void SchoolRun::wait() {
    if (pending_) {
        const Job job = std::move(pending_);
        pending_ = nullptr;
        run(job);
    }
    if (thread_.joinable())
        thread_.join();
}

std::vector<Founder> SchoolRun::take() {
    if (!done() || taken_)
        throw std::logic_error("the founders are still at school, or were taken");
    taken_ = true;
    if (error_)
        std::rethrow_exception(error_);
    return std::move(founders_);
}

} // namespace evo::school
