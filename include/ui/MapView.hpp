#pragma once

#include "core/Types.hpp"

namespace pz {

// Draws every data layer in the supplied DAG and returns a newly selected legal node ID,
// or -1 when no node was selected this frame. Progression is committed by App.
int DrawMapView(const DagMapData& map);

} // namespace pz
