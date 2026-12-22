#pragma once

#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "reversi/ladder.h"
#include "reversi/match.h"
#include "reversi/presentation/table.h"

#include <memory>

namespace reversi {
class Session : public kinetra_lab::Session {
  public:
    virtual const Table &table() const = 0;
    virtual const Ladder &ladder() const = 0;
};

std::unique_ptr<Session> create_session(MatchSettings settings,
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide = {});
}
