#include "chess_coach/player/evidence_mapping.h"

#include <set>
#include <utility>

namespace chess_coach::player {

EvidenceMapping::EvidenceMapping(std::string version,std::vector<EvidenceMappingRule> rules)
    :version_(std::move(version)),rules_(std::move(rules)){}

std::vector<const EvidenceMappingRule*> EvidenceMapping::rules_for(
    diagnosis::DiagnosisType type) const {
    std::vector<const EvidenceMappingRule*> result;
    for(const auto& rule:rules_)if(rule.diagnosis_type==type)result.push_back(&rule);
    return result;
}

bool EvidenceMapping::validate(std::string* error) const {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    if(version_.empty())return fail("evidence mapping version is empty");
    if(rules_.empty())return fail("evidence mapping is empty");
    std::set<std::pair<diagnosis::DiagnosisType,SkillId>> coordinates;
    std::set<SkillId> mapped_skills;
    for(const auto& rule:rules_){
        if(rule.diagnosis_type==diagnosis::DiagnosisType::None)
            return fail("None diagnosis cannot map to a skill");
        if(!skill_definition(rule.skill))return fail("mapping references unknown skill");
        if(!(rule.weight>0.0&&rule.weight<=1.0))return fail("mapping weight is outside (0,1]");
        if(!coordinates.insert({rule.diagnosis_type,rule.skill}).second)
            return fail("duplicate diagnosis-to-skill mapping");
        mapped_skills.insert(rule.skill);
    }
    for(const auto& definition:skill_definitions_v1())
        if(!mapped_skills.contains(definition.id))return fail("skill has no evidence mapping");
    if(error)error->clear();
    return true;
}

const EvidenceMapping& evidence_mapping_v1() {
    using diagnosis::DiagnosisType;
    static const EvidenceMapping mapping("skill-mapping/1.0",{
        {DiagnosisType::AllowedForcedMate,SkillId::KingSafety,1.0,MappingDirection::Challenges},
        {DiagnosisType::MissedForcedMate,SkillId::TacticalAwareness,1.0,MappingDirection::Challenges},
        {DiagnosisType::MissedForcedMate,SkillId::Calculation,0.8,MappingDirection::Challenges},
        {DiagnosisType::HangingPiece,SkillId::ThreatRecognition,1.0,MappingDirection::Challenges},
        {DiagnosisType::HangingPiece,SkillId::MaterialSafety,0.8,MappingDirection::Challenges},
        {DiagnosisType::Fork,SkillId::TacticalVision,1.0,MappingDirection::Challenges},
        {DiagnosisType::Fork,SkillId::ThreatRecognition,0.5,MappingDirection::Challenges},
        {DiagnosisType::Pin,SkillId::TacticalVision,0.8,MappingDirection::Challenges},
        {DiagnosisType::Pin,SkillId::ThreatRecognition,0.5,MappingDirection::Challenges},
        {DiagnosisType::MaterialLoss,SkillId::MaterialSafety,1.0,MappingDirection::Challenges},
        {DiagnosisType::MaterialLoss,SkillId::Calculation,0.4,MappingDirection::Challenges},
        {DiagnosisType::MissedCapture,SkillId::TacticalVision,0.8,MappingDirection::Challenges},
        {DiagnosisType::MissedCapture,SkillId::Calculation,0.5,MappingDirection::Challenges},
        {DiagnosisType::KingExposure,SkillId::KingSafety,1.0,MappingDirection::Challenges},
        {DiagnosisType::PawnStructureDamage,SkillId::PawnStructure,1.0,MappingDirection::Challenges},
        {DiagnosisType::DevelopmentLoss,SkillId::Development,1.0,MappingDirection::Challenges},
        {DiagnosisType::TacticalOversight,SkillId::TacticalAwareness,0.9,MappingDirection::Challenges},
        {DiagnosisType::TacticalOversight,SkillId::Calculation,0.7,MappingDirection::Challenges}
    });
    return mapping;
}

} // namespace chess_coach::player
