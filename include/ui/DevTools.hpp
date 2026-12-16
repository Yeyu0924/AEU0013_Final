#pragma once

#include "core/Rng.hpp"
#include "core/Types.hpp"

namespace pz {

enum class DevToolAction {
    None,
    StartBossTest
};

class DevTools {
public:
    void DrawF1(const GameState& state) const;
    DevToolAction DrawF2(GameState& state, Rng& rng);

private:
    bool hasRunTests_ = false;
    int lastTestExitCode_ = -1;
};

} // namespace pz
