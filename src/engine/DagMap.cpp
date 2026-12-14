#include "engine/DagMap.hpp"

#include "core/Rng.hpp"

#include <algorithm>
#include <array>
#include <queue>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace pz {
namespace {

bool Fail(std::string* error, const std::string& message) {
    if (error != nullptr) {
        *error = message;
    }
    return false;
}

bool IsKnownNodeType(NodeType type) {
    switch (type) {
        case NodeType::Combat:
        case NodeType::Elite:
        case NodeType::Event:
        case NodeType::Shop:
        case NodeType::Safehouse:
        case NodeType::Boss:
            return true;
    }
    return false;
}

} // namespace

DagMapData GenerateDagMap(const std::string& seed, int minNodesPerMiddleLayer,
                          int maxNodesPerMiddleLayer) {
    if (minNodesPerMiddleLayer < 1 || maxNodesPerMiddleLayer < minNodesPerMiddleLayer ||
        maxNodesPerMiddleLayer > 32) {
        throw std::invalid_argument("invalid middle-layer node-count range");
    }

    Rng rng(seed);
    for (int attempt = 0; attempt < 64; ++attempt) {
        DagMapData map;
        map.layerCount = kDagMapLayerCount;
        map.currentNodeId = 0;

        std::array<int, kDagMapLayerCount> counts{};
        counts.front() = 1;
        counts.back() = 1;
        for (int layer = 1; layer < kDagMapBossLayer; ++layer) {
            counts[static_cast<std::size_t>(layer)] =
                rng.UniformInt(minNodesPerMiddleLayer, maxNodesPerMiddleLayer);
        }

        int nextId = 0;
        for (int layer = 0; layer < kDagMapLayerCount; ++layer) {
            for (int col = 0; col < counts[static_cast<std::size_t>(layer)]; ++col) {
                MapNode node;
                node.id = nextId++;
                node.layer = layer;
                node.col = col;
                node.visited = layer == kDagMapFirstLayer;
                node.cleared = layer == kDagMapFirstLayer;
                if (layer == kDagMapBossLayer) {
                    node.type = NodeType::Boss;
                } else if (layer == kDagMapFirstLayer) {
                    // The entry is represented by the first node; its layer identifies it as the start.
                    node.type = NodeType::Combat;
                } else {
                    node.type = static_cast<NodeType>(rng.UniformInt(
                        static_cast<int>(NodeType::Combat), static_cast<int>(NodeType::Safehouse)));
                }
                map.nodes.push_back(std::move(node));
            }
        }

        std::array<std::vector<int>, kDagMapLayerCount> byLayer;
        for (const MapNode& node : map.nodes) {
            byLayer[static_cast<std::size_t>(node.layer)].push_back(node.id);
        }

        // Connect each adjacent layer with monotonic links. The two sweeps guarantee
        // every source has an outgoing edge and every destination has an incoming edge.
        for (int layer = 0; layer < kDagMapBossLayer; ++layer) {
            const std::vector<int>& from = byLayer[static_cast<std::size_t>(layer)];
            const std::vector<int>& to = byLayer[static_cast<std::size_t>(layer + 1)];
            for (std::size_t i = 0; i < from.size(); ++i) {
                const std::size_t target = from.size() == 1
                    ? 0
                    : i * (to.size() - 1) / (from.size() - 1);
                map.nodes[static_cast<std::size_t>(from[i])].nextNodeIds.push_back(to[target]);
            }
            for (std::size_t j = 0; j < to.size(); ++j) {
                const std::size_t source = to.size() == 1
                    ? 0
                    : j * (from.size() - 1) / (to.size() - 1);
                auto& edges = map.nodes[static_cast<std::size_t>(from[source])].nextNodeIds;
                if (std::find(edges.begin(), edges.end(), to[j]) == edges.end()) {
                    edges.push_back(to[j]);
                }
            }
            for (int nodeId : from) {
                auto& edges = map.nodes[static_cast<std::size_t>(nodeId)].nextNodeIds;
                std::sort(edges.begin(), edges.end());
            }
        }

        std::string validationError;
        if (ValidateDagMap(map, &validationError)) return map;
    }
    throw std::runtime_error("could not generate a valid DAG map after 64 attempts");
}

bool ValidateDagMap(const DagMapData& map, std::string* error) {
    if (map.layerCount != kDagMapLayerCount) {
        return Fail(error, "map must contain exactly nine layers (0 through 8)");
    }
    if (map.nodes.empty()) {
        return Fail(error, "map has no nodes");
    }

    std::unordered_map<int, const MapNode*> nodesById;
    std::array<std::vector<const MapNode*>, kDagMapLayerCount> byLayer;
    for (const MapNode& node : map.nodes) {
        if (node.id < 0 || !nodesById.emplace(node.id, &node).second) {
            return Fail(error, "node IDs must be unique and non-negative");
        }
        if (node.layer < 0 || node.layer >= kDagMapLayerCount || node.col < 0) {
            return Fail(error, "node has an invalid layer or column");
        }
        if (!IsKnownNodeType(node.type)) {
            return Fail(error, "node has an unknown type");
        }
        byLayer[static_cast<std::size_t>(node.layer)].push_back(&node);
    }

    for (int layer = 0; layer < kDagMapLayerCount; ++layer) {
        auto& current = byLayer[static_cast<std::size_t>(layer)];
        if (current.empty()) {
            return Fail(error, "map contains an empty layer");
        }
        std::sort(current.begin(), current.end(), [](const MapNode* a, const MapNode* b) {
            return a->col < b->col;
        });
        for (std::size_t i = 0; i < current.size(); ++i) {
            if (current[i]->col != static_cast<int>(i)) {
                return Fail(error, "columns must be contiguous and uniquely ordered per layer");
            }
            if ((layer == kDagMapFirstLayer || layer == kDagMapBossLayer) && current.size() != 1) {
                return Fail(error, "start and boss layers must contain exactly one node");
            }
            if (layer == kDagMapBossLayer && current[i]->type != NodeType::Boss) {
                return Fail(error, "the final layer must contain the boss node");
            }
            if (layer != kDagMapBossLayer && current[i]->type == NodeType::Boss) {
                return Fail(error, "boss nodes may only appear in the final layer");
            }
        }
    }

    if (map.currentNodeId < 0 || nodesById.find(map.currentNodeId) == nodesById.end()) {
        return Fail(error, "current node does not exist in the map");
    }

    std::unordered_map<int, std::vector<int>> incoming;
    for (const MapNode& node : map.nodes) {
        std::unordered_set<int> uniqueEdges;
        for (int nextId : node.nextNodeIds) {
            const auto targetIt = nodesById.find(nextId);
            if (targetIt == nodesById.end()) {
                return Fail(error, "edge references a missing node");
            }
            const MapNode& target = *targetIt->second;
            if (target.layer != node.layer + 1) {
                return Fail(error, "edges must connect only adjacent layers");
            }
            if (!uniqueEdges.insert(nextId).second) {
                return Fail(error, "duplicate edge detected");
            }
            incoming[nextId].push_back(node.id);
        }
        if (node.layer != kDagMapBossLayer && node.nextNodeIds.empty()) {
            return Fail(error, "non-boss nodes must have an outgoing edge");
        }
    }
    for (const MapNode& node : map.nodes) {
        if (node.layer != kDagMapFirstLayer && incoming[node.id].empty()) {
            return Fail(error, "non-start nodes must have an incoming edge");
        }
    }

    // With layer columns in order, opposite endpoint order implies a crossing.
    for (int layer = 0; layer < kDagMapBossLayer; ++layer) {
        const auto& sources = byLayer[static_cast<std::size_t>(layer)];
        for (std::size_t a = 0; a < sources.size(); ++a) {
            for (std::size_t b = a + 1; b < sources.size(); ++b) {
                for (int aTargetId : sources[a]->nextNodeIds) {
                    for (int bTargetId : sources[b]->nextNodeIds) {
                        const MapNode& aTarget = *nodesById.at(aTargetId);
                        const MapNode& bTarget = *nodesById.at(bTargetId);
                        if (aTarget.col > bTarget.col) {
                            return Fail(error, "map contains crossing edges");
                        }
                    }
                }
            }
        }
    }

    const int startId = byLayer.front().front()->id;
    const int bossId = byLayer.back().front()->id;
    std::unordered_set<int> reachable;
    std::queue<int> queue;
    queue.push(startId);
    reachable.insert(startId);
    while (!queue.empty()) {
        const int current = queue.front();
        queue.pop();
        for (int next : nodesById.at(current)->nextNodeIds) {
            if (reachable.insert(next).second) {
                queue.push(next);
            }
        }
    }
    if (reachable.size() != map.nodes.size() || reachable.count(bossId) == 0) {
        return Fail(error, "every node must be reachable from the start and lead toward the boss");
    }

    std::unordered_set<int> canReachBoss;
    queue.push(bossId);
    canReachBoss.insert(bossId);
    while (!queue.empty()) {
        const int current = queue.front();
        queue.pop();
        for (int previous : incoming[current]) {
            if (canReachBoss.insert(previous).second) {
                queue.push(previous);
            }
        }
    }
    if (canReachBoss.size() != map.nodes.size()) {
        return Fail(error, "a node cannot reach the boss");
    }

    if (error != nullptr) {
        error->clear();
    }
    return true;
}

const MapNode* FindMapNode(const DagMapData& map, int nodeId) {
    const auto it = std::find_if(map.nodes.begin(), map.nodes.end(), [nodeId](const MapNode& node) {
        return node.id == nodeId;
    });
    return it == map.nodes.end() ? nullptr : &*it;
}

MapNode* FindMapNode(DagMapData& map, int nodeId) {
    const auto it = std::find_if(map.nodes.begin(), map.nodes.end(), [nodeId](const MapNode& node) {
        return node.id == nodeId;
    });
    return it == map.nodes.end() ? nullptr : &*it;
}

} // namespace pz
