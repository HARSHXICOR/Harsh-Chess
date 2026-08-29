#pragma once

#include "chess_coach/player/skill.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::player {

struct SkillGraphNode {
    std::string key;
    std::string display_name;
    std::optional<std::string> parent_key;
    std::optional<SkillId> skill;
    bool operator==(const SkillGraphNode&) const = default;
};

class SkillGraph {
public:
    SkillGraph(std::string version, std::vector<SkillGraphNode> nodes);

    const std::string& version() const { return version_; }
    const std::vector<SkillGraphNode>& nodes() const { return nodes_; }
    const SkillGraphNode* find(std::string_view key) const;
    std::vector<const SkillGraphNode*> children(std::string_view key) const;
    bool validate(std::string* error = nullptr) const;

private:
    std::string version_;
    std::vector<SkillGraphNode> nodes_;
};

const SkillGraph& skill_graph_v1();

} // namespace chess_coach::player
