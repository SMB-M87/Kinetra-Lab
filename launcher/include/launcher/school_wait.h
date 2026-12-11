#pragma once
// The wait while Evo's founders are at school (SMB-M87/Kinetra-Lab#636): a session that runs
// the schools on a thread of their own and draws how far they are, then hands over to the
// world they found. The window keeps drawing instead of standing still on the clicked page.

#include "evo/school/school_run.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/session.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace launcher {

/// The schools' wait, and from the frame they end on the world's session itself.
class SchoolWait : public kinetra::Session {
  public:
    /// Builds the world's session from the founders the schools gave, on the window's thread.
    using Found = std::function<std::unique_ptr<kinetra::Session>(std::vector<evo::Founder>)>;

    /// Starts `job` with `pupils` graduations on a thread (evo::school::SchoolRun); `schools`
    /// names who teaches, for the line under the title; `found` builds the world once they
    /// all left school. Throws as SchoolRun does, and std::invalid_argument without `found`.
    SchoolWait(evo::school::SchoolRun::Job job, std::size_t pupils, std::string schools, Found found);

    /// Counts the wait; once the schools ended, builds the world (rethrowing what the schools
    /// threw) and advances it from then on. Escape during the wait asks for the configurations.
    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override;
    /// Draws the wait in the runtime's theme, or the world.
    void render(kinetra::Runtime &runtime) override;
    std::string title() override;
    kinetra::SessionRequest request() const override;
    /// False during the wait, where Escape goes back to the page; the world's own afterwards.
    bool close_on_escape() const override;

    /// The world's session once the schools ended; null during the wait.
    kinetra::Session *world() const { return world_.get(); }
    /// The longest the wait shows, in whole seconds, after `seconds` with `graduated` of
    /// `pupils` out of school: before the first pupil the build's bound (seconds in a Release
    /// build, a minute in a Debug build); then the pace of the pupils so far, for those left.
    static int seconds_left(double seconds, std::size_t graduated, std::size_t pupils);

  private:
    std::unique_ptr<evo::school::SchoolRun> run_;
    std::string schools_;
    Found found_;
    std::unique_ptr<kinetra::Session> world_;
    double seconds_{0};
    bool leaving_{false};
};

} // namespace launcher
