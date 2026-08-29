#include "chess_coach/player/skill.h"

#include <algorithm>

namespace chess_coach::player {

const std::vector<SkillDefinition>& skill_definitions_v1() {
    static const std::vector<SkillDefinition> definitions{
        {SkillId::ThreatRecognition,"threat-recognition","Threat Recognition","tactics"},
        {SkillId::TacticalVision,"tactical-vision","Tactical Vision","tactics"},
        {SkillId::TacticalAwareness,"tactical-awareness","Tactical Awareness","tactics"},
        {SkillId::MaterialSafety,"material-safety","Material Safety","tactics"},
        {SkillId::Calculation,"calculation","Calculation","calculation-domain"},
        {SkillId::KingSafety,"king-safety","King Safety","position"},
        {SkillId::Development,"development","Development","position"},
        {SkillId::PawnStructure,"pawn-structure","Pawn Structure","position"}
    };
    return definitions;
}

const SkillDefinition* skill_definition(SkillId id) {
    const auto& definitions=skill_definitions_v1();
    const auto found=std::find_if(definitions.begin(),definitions.end(),
        [id](const SkillDefinition& definition){return definition.id==id;});
    return found==definitions.end()?nullptr:&*found;
}

std::string_view skill_key(SkillId id) {
    const auto* definition=skill_definition(id);
    return definition?std::string_view(definition->key):std::string_view{};
}

std::string_view skill_name(SkillId id) {
    const auto* definition=skill_definition(id);
    return definition?std::string_view(definition->display_name):std::string_view{};
}

std::optional<SkillId> skill_id_from_key(std::string_view key) {
    const auto& definitions=skill_definitions_v1();
    const auto found=std::find_if(definitions.begin(),definitions.end(),
        [key](const SkillDefinition& definition){return definition.key==key;});
    if(found==definitions.end())return std::nullopt;
    return found->id;
}

} // namespace chess_coach::player
