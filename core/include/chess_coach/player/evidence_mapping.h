#pragma once

#include "chess_coach/diagnosis/diagnosis.h"
#include "chess_coach/player/skill.h"

#include <string>
#include <vector>

namespace chess_coach::player {

enum class MappingDirection { Supports, Challenges };
enum class MappedEvidenceType { GameDiagnosis };

struct EvidenceMappingRule {
    diagnosis::DiagnosisType diagnosis_type{diagnosis::DiagnosisType::None};
    SkillId skill{SkillId::ThreatRecognition};
    double weight{1.0};
    MappingDirection direction{MappingDirection::Challenges};
    MappedEvidenceType evidence_type{MappedEvidenceType::GameDiagnosis};
    bool operator==(const EvidenceMappingRule&) const = default;
};

class EvidenceMapping {
public:
    EvidenceMapping(std::string version, std::vector<EvidenceMappingRule> rules);

    const std::string& version() const { return version_; }
    const std::vector<EvidenceMappingRule>& rules() const { return rules_; }
    std::vector<const EvidenceMappingRule*> rules_for(
        diagnosis::DiagnosisType type) const;
    bool validate(std::string* error = nullptr) const;

private:
    std::string version_;
    std::vector<EvidenceMappingRule> rules_;
};

const EvidenceMapping& evidence_mapping_v1();

} // namespace chess_coach::player
