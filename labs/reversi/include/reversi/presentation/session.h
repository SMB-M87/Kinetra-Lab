#pragma once

#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "reversi/ladder.h"
#include "reversi/match.h"
#include "reversi/presentation/effects.h"
#include "reversi/presentation/games_screen.h"
#include "reversi/presentation/insight.h"
#include "reversi/presentation/table.h"

#include <kinetra/runtime/ui/end_screen.h>

#include <memory>

namespace reversi {
class Session : public kinetra_lab::Session {
  public:
    virtual const Table &table() const = 0;
    virtual const Ladder &ladder() const = 0;
    virtual const Effects &effects() const = 0;
    virtual const Insight &insight() const = 0;
    virtual const kinetra::ui::EndScreen *end_screen() const = 0;
    virtual const GamesScreen *games() const = 0;
};

std::unique_ptr<Session> create_session(MatchSettings settings,
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide = {});
}
