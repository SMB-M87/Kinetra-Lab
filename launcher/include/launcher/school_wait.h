#pragma once

#include "evo/school/school_run.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/session.h>
#include <kinetra/simulation/log.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace launcher {

class SchoolWait : public kinetra::Session {
  public:
    using Found = std::function<std::unique_ptr<kinetra::Session>(std::vector<evo::Founder>)>;

    SchoolWait(evo::school::SchoolRun::Job job, std::size_t pupils, std::string schools, Found found);

    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override;
    void render(kinetra::Runtime &runtime) override;
    std::string title() override;
    kinetra::SessionRequest request() const override;
    bool close_on_escape() const override;

    void finish(kinetra::Camera2D &camera);
    std::unique_ptr<kinetra::Session> release_world() { return std::move(world_); }
    void attach_log(kinetra::Log *log);
    kinetra::Session *world() const { return world_.get(); }
    static int seconds_left(double seconds, std::size_t graduated, std::size_t pupils);

  private:
    void found(const kinetra::Input &input, kinetra::Camera2D &camera);

    std::unique_ptr<evo::school::SchoolRun> run_;
    std::string schools_;
    Found found_;
    std::unique_ptr<kinetra::Session> world_;
    kinetra::Log *log_{};
    double seconds_{0};
    int frames_{0};
    bool leaving_{false};
};

kinetra::Session *shown(kinetra::Session *session);
std::unique_ptr<kinetra::Session> schooled(std::unique_ptr<kinetra::Session> session,
                                           kinetra::Camera2D &camera);

}
