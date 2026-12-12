#pragma once

#include "core/Types.hpp"

#include <string>

namespace pz {

constexpr int kDagMapLayerCount = 9;
constexpr int kDagMapFirstLayer = 0;
constexpr int kDagMapBossLayer = kDagMapLayerCount - 1;

// Generates a deterministic nine-layer map for a given seed.
DagMapData GenerateDagMap(const std::string& seed, int minNodesPerMiddleLayer = 2,
                          int maxNodesPerMiddleLayer = 4);

// Checks map structure, layer-to-layer edges, non-crossing links, and start-to-boss reachability.
bool ValidateDagMap(const DagMapData& map, std::string* error = nullptr);

const MapNode* FindMapNode(const DagMapData& map, int nodeId);
MapNode* FindMapNode(DagMapData& map, int nodeId);

} // namespace pz
