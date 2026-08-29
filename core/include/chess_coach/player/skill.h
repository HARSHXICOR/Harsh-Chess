#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::player {

enum class SkillId {
    ThreatRecognition,
    TacticalVision,
    TacticalAwareness,
    MaterialSafety,
    Calculation,
    KingSafety,
    Development,
    PawnStructure
};

struct SkillDefinition {
    SkillId id{SkillId::ThreatRecognition};
    std::string key;
    std::string display_name;
    std::string category_key;
    bool operator==(const SkillDefinition&) const = default;
};

const std::vector<SkillDefinition>& skill_definitions_v1();
const SkillDefinition* skill_definition(SkillId id);
std::string_view skill_key(SkillId id);
std::string_view skill_name(SkillId id);
std::optional<SkillId> skill_id_from_key(std::string_view key);

} // namespace chess_coach::player
