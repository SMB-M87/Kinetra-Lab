#pragma once
// The wait while Evo's founders are at school (SMB-M87/Kinetra-Lab#636): a session that runs
// the schools on a thread of their own and draws how far they are, then hands over to the
// world they found. The window keeps drawing instead of standing still on the clicked page.
// A web page without threads (evo::school::Start::on_wait) draws "PREPARING EVO" for a few
// frames, then holds on it while the schools run (SMB-M87/Kinetra-Lab#483).

#include "evo/school/school_run.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/session.h>
#include <kinetra/simulation/log.h>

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

    /// Waits on the calling thread until the founders left school, then builds their world
    /// as the next frame would; nothing once the world is there. For a program that films
    /// frames (the capture tool), so that they never depend on the thread's pace. Throws what
    /// the schools threw.
    void finish(kinetra::Camera2D &camera);
    /// The world's session, moved out, once finish() or a frame built it; null before.
    std::unique_ptr<kinetra::Session> release_world() { return std::move(world_); }
    /// Gives the world's session the run's log (launcher::attach_log()) once the schools built it,
    /// or at once when it stands; null, the default, logs nothing.
    void attach_log(kinetra::Log *log);
    /// The world's session once the schools ended; null during the wait.
    kinetra::Session *world() const { return world_.get(); }
    /// The longest the wait shows, in whole seconds, after `seconds` with `graduated` of
    /// `pupils` out of school: before the first pupil the build's bound (seconds in a Release
    /// build, a minute in a Debug build); then the pace of the pupils so far, for those left.
    static int seconds_left(double seconds, std::size_t graduated, std::size_t pupils);

  private:
    /// Builds the world from the run's founders and gives it its first frame of `input`.
    void found(const kinetra::Input &input, kinetra::Camera2D &camera);

    std::unique_ptr<evo::school::SchoolRun> run_;
    std::string schools_;
    Found found_;
    std::unique_ptr<kinetra::Session> world_;
    kinetra::Log *log_{};
    double seconds_{0};
    /// Frames drawn during the wait.
    int frames_{0};
    bool leaving_{false};
};

/// The session `session` shows: the world inside a SchoolWait once it is there, otherwise
/// `session` itself; null for null. For a caller that casts to the lab's session type. Like
/// schooled(), it does not look inside a WithMyData (my_data.h): its callers, the capture tool and
/// the tests, run without Options::my_data.
kinetra::Session *shown(kinetra::Session *session);
/// `session` with its founders out of school: a SchoolWait finished (SchoolWait::finish())
/// and replaced by its world, any other session as it is. For a caller that owns the session
/// and needs the lab's own type, such as the capture tool and the tests.
std::unique_ptr<kinetra::Session> schooled(std::unique_ptr<kinetra::Session> session,
                                           kinetra::Camera2D &camera);

} // namespace launcher
