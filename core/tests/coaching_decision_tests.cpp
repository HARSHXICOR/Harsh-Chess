#include "chess_coach/coaching/coaching_policy.h"
#include "chess_coach/player/player_model.h"

#include <algorithm>
#include <cassert>
#include <iostream>

using namespace chess_coach;
using namespace chess_coach::coaching;
using namespace chess_coach::diagnosis;
using namespace chess_coach::player;
using namespace chess_coach::player_evidence;

namespace {

constexpr std::int64_t day=24LL*60*60*1000;
constexpr std::int64_t now=300LL*day;

PlayerEvidence observation(std::string seed,DiagnosisType type,std::string game,
                           std::int64_t timestamp=now-day,double confidence=0.9,
                           DiagnosisSeverity severity=DiagnosisSeverity::Major) {
    EvidenceSource source;
    source.diagnosis_version="chess-diagnosis/1.0";
    source.diagnosis_report_version="chess-diagnosis/1.0";
    source.game_hash="hash-"+game;
    source.engine_identity="stockfish:test";source.engine_config="threads=1";
    source.game_analyzer_version="game-analyzer/1.0";
    for(const unsigned char byte:seed)source.conclusion_index=source.conclusion_index*131+byte;
    ChessContext context;context.moved_piece=PieceType::Queen;
    context.from_square="d1";context.to_square="h5";context.played_move="d1h5";
    const std::string source_key=source.game_hash+"|"+source.engine_identity+"|"+
        source.engine_config+"|"+source.game_analyzer_version+"|"+source.diagnosis_report_version;
    const std::string id=stable_evidence_id("player-evidence/1.0","player-1",game,0,timestamp,
        type,EvidenceRole::Primary,source.conclusion_index,source.diagnosis_version,source_key);
    return {id,"player-1",std::move(game),0,timestamp,type,severity,confidence,
            EvidenceRole::Primary,std::move(context),std::move(source)};
}

std::vector<PlayerEvidence> observations(DiagnosisType type,std::string prefix,std::size_t count,
                                         std::int64_t timestamp=now-day,double confidence=0.9,
                                         DiagnosisSeverity severity=DiagnosisSeverity::Major) {
    std::vector<PlayerEvidence> result;
    for(std::size_t index=0;index<count;++index)
        result.push_back(observation(prefix+std::to_string(index),type,
            prefix+"-game-"+std::to_string(index),timestamp,confidence,severity));
    return result;
}

void append(std::vector<PlayerEvidence>& target,std::vector<PlayerEvidence> source) {
    for(const auto& item:source)target.push_back(item);
}

ModelSnapshot model_from(const std::vector<PlayerEvidence>& evidence) {
    std::string error;auto model=PlayerModel{}.build("player-1",now,evidence,&error);
    assert(error.empty()&&!model.snapshot_id.empty());return model;
}

const CoachingCandidate& candidate(const CoachingDecision& decision,SkillId skill) {
    const auto found=std::find_if(decision.candidates.begin(),decision.candidates.end(),
        [skill](const auto& value){return value.skill==skill;});
    assert(found!=decision.candidates.end());return *found;
}

bool has_rationale(const CoachingCandidate& value,CoachingRationaleCode code,
                   std::optional<SkillId> related=std::nullopt) {
    return std::any_of(value.rationales.begin(),value.rationales.end(),[&](const auto& rationale){
        return rationale.code==code&&(!related||rationale.related_skill==related);
    });
}

void test_explicit_unknown_and_no_curriculum() {
    const auto model=model_from({});
    const CoachingPolicy policy;
    std::string error;
    const auto unknown=policy.decide(model,{{SkillId::ThreatRecognition,true,1.0}}, {},&error);
    assert(error.empty()&&unknown.status==CoachingDecisionStatus::InsufficientEvidence);
    assert(!unknown.primary_skill&&unknown.secondary_skills.empty());
    assert(candidate(unknown,SkillId::ThreatRecognition).eligibility==
           CandidateEligibility::InsufficientEvidence);
    assert(has_rationale(candidate(unknown,SkillId::ThreatRecognition),
                         CoachingRationaleCode::InsufficientEvidence));
    assert(policy.accepts(unknown,model));

    const auto unavailable=policy.decide(model,{});
    assert(unavailable.status==CoachingDecisionStatus::NoAvailableCurriculum);
    for(const auto& item:unavailable.candidates)
        assert(item.eligibility==CandidateEligibility::CurriculumUnavailable);
}

void test_ranking_is_deterministic_and_auditable() {
    std::vector<PlayerEvidence> evidence;
    append(evidence,observations(DiagnosisType::HangingPiece,"threat",8));
    append(evidence,observations(DiagnosisType::KingExposure,"king",4,now-day,0.8,
                                 DiagnosisSeverity::Moderate));
    const auto model=model_from(evidence);
    const CoachingPolicy policy;
    const std::vector<AvailableCurriculumSkill> curriculum{
        {SkillId::KingSafety,true,1.0},{SkillId::ThreatRecognition,true,1.0}};
    auto reversed=curriculum;std::reverse(reversed.begin(),reversed.end());
    const auto first=policy.decide(model,curriculum);
    const auto second=policy.decide(model,reversed);
    assert(first==second&&first.status==CoachingDecisionStatus::PrioritiesSelected);
    auto reversed_prerequisites=coaching_prerequisites_v1();
    std::reverse(reversed_prerequisites.begin(),reversed_prerequisites.end());
    assert(CoachingPolicy({},reversed_prerequisites).decide(model,curriculum)==first);
    assert(first.primary_skill==SkillId::ThreatRecognition);
    assert(first.secondary_skills==std::vector<SkillId>{SkillId::KingSafety});
    const auto& primary=candidate(first,SkillId::ThreatRecognition);
    assert(primary.priority_score==first.priority);
    assert(first.confidence==primary.components.model_confidence);
    assert(has_rationale(primary,CoachingRationaleCode::LowCurrentEstimate));
    assert(has_rationale(primary,CoachingRationaleCode::EligibleCandidate));
    assert(has_rationale(primary,CoachingRationaleCode::SelectedPrimary));
    assert(!first.supporting_evidence_ids.empty()&&
           std::is_sorted(first.supporting_evidence_ids.begin(),first.supporting_evidence_ids.end()));
}

void test_recent_priority_activity_changes_ranking_without_claiming_training() {
    std::vector<PlayerEvidence> evidence;
    append(evidence,observations(DiagnosisType::HangingPiece,"threat",6));
    append(evidence,observations(DiagnosisType::KingExposure,"king",6));
    const auto model=model_from(evidence);
    const std::vector<AvailableCurriculumSkill> curriculum{
        {SkillId::ThreatRecognition,true,1.0},{SkillId::KingSafety,true,1.0}};
    const CoachingPolicy policy;
    const auto baseline=policy.decide(model,curriculum);
    assert(baseline.primary_skill==SkillId::KingSafety); // deterministic key tie-break
    const auto cooled=policy.decide(model,curriculum,{{SkillId::KingSafety,now-day}});
    assert(cooled.primary_skill==SkillId::ThreatRecognition);
    const auto& king=candidate(cooled,SkillId::KingSafety);
    assert(king.components.recent_activity_factor<1.0);
    assert(has_rationale(king,CoachingRationaleCode::RecentPriorityCooldown));
}

void test_prerequisites_block_advanced_priority_and_raise_foundation() {
    std::vector<PlayerEvidence> evidence;
    append(evidence,observations(DiagnosisType::HangingPiece,"weak-threat",10,now-day,1.0,
                                 DiagnosisSeverity::Critical));
    append(evidence,observations(DiagnosisType::MissedCapture,"vision",4,now-day,0.9,
                                 DiagnosisSeverity::Moderate));
    append(evidence,observations(DiagnosisType::MaterialLoss,"calculation",10,now-day,1.0,
                                 DiagnosisSeverity::Critical));
    const auto model=model_from(evidence);
    const CoachingPolicy policy;
    const auto decision=policy.decide(model,{
        {SkillId::ThreatRecognition,true,1.0},{SkillId::Calculation,true,1.0}});
    const auto& calculation=candidate(decision,SkillId::Calculation);
    const auto& threat=candidate(decision,SkillId::ThreatRecognition);
    assert(calculation.eligibility==CandidateEligibility::PrerequisiteNotReady);
    assert(calculation.priority_score==0.0);
    assert(has_rationale(calculation,CoachingRationaleCode::PrerequisiteBelowReadiness,
                         SkillId::ThreatRecognition));
    assert(threat.eligibility==CandidateEligibility::Eligible);
    assert(threat.components.dependency_factor>1.0);
    assert(has_rationale(threat,CoachingRationaleCode::PrerequisiteForDependent));
    assert(decision.primary_skill==SkillId::ThreatRecognition);
}

void test_ready_prerequisites_allow_advanced_candidate() {
    std::vector<PlayerEvidence> evidence;
    append(evidence,observations(DiagnosisType::HangingPiece,"moderate-threat",4,now-day,0.9,
                                 DiagnosisSeverity::Moderate));
    append(evidence,observations(DiagnosisType::MissedCapture,"moderate-vision",4,now-day,0.9,
                                 DiagnosisSeverity::Moderate));
    append(evidence,observations(DiagnosisType::MaterialLoss,"weak-calc",10,now-day,1.0,
                                 DiagnosisSeverity::Critical));
    const auto model=model_from(evidence);
    const auto decision=CoachingPolicy{}.decide(model,{{SkillId::Calculation,true,1.0}});
    const auto& calculation=candidate(decision,SkillId::Calculation);
    assert(calculation.eligibility==CandidateEligibility::Eligible);
    assert(calculation.components.prerequisite_readiness>=0.30);
    assert(decision.primary_skill==SkillId::Calculation);
}

void test_recency_trend_and_curriculum_value_are_observable() {
    const auto recent_model=model_from(observations(DiagnosisType::KingExposure,"recent",5,now-day));
    const auto old_model=model_from(observations(DiagnosisType::KingExposure,"old",5,now-90*day));
    CoachingPolicyConfig recency_config;recency_config.minimum_model_confidence=0.05;
    const CoachingPolicy policy(recency_config);
    const auto recent=policy.decide(recent_model,{{SkillId::KingSafety,true,1.0}});
    const auto old=policy.decide(old_model,{{SkillId::KingSafety,true,1.0}});
    assert(candidate(old,SkillId::KingSafety).components.recency_factor<
           candidate(recent,SkillId::KingSafety).components.recency_factor);
    assert(has_rationale(candidate(old,SkillId::KingSafety),CoachingRationaleCode::StaleEvidence));

    std::vector<PlayerEvidence> trending;
    for(int index=0;index<3;++index){
        trending.push_back(observation("old-trend-"+std::to_string(index),DiagnosisType::KingExposure,
            "old-trend-game-"+std::to_string(index),now-80*day,0.5,DiagnosisSeverity::Minor));
        trending.push_back(observation("new-trend-"+std::to_string(index),DiagnosisType::KingExposure,
            "new-trend-game-"+std::to_string(index),now-5*day,1.0,DiagnosisSeverity::Critical));
    }
    const auto declining=policy.decide(model_from(trending),{{SkillId::KingSafety,true,0.8}});
    const auto& king=candidate(declining,SkillId::KingSafety);
    assert(king.components.trend_factor==policy.config().declining_trend_factor);
    assert(king.components.curriculum_value==0.8);
    assert(has_rationale(king,CoachingRationaleCode::DecliningTrend));
}

void test_serialization_and_version_invalidation() {
    const auto model=model_from(observations(DiagnosisType::KingExposure,"serialize",6));
    const CoachingPolicy policy;
    const auto decision=policy.decide(model,{{SkillId::KingSafety,true,1.0}});
    const std::string encoded=serialize(decision);
    std::string error;const auto decoded=deserialize_coaching_decision(encoded,&error);
    assert(decoded&&error.empty()&&*decoded==decision&&policy.accepts(*decoded,model));
    std::string tampered=encoded;const auto id=tampered.find("6364315f"); // cd1_ in hex
    assert(id!=std::string::npos);tampered[id]=tampered[id]=='6'?'7':'6';
    assert(!deserialize_coaching_decision(tampered,&error)&&!error.empty());
    assert(!deserialize_coaching_decision(encoded+"|00",&error));

    CoachingPolicyConfig changed;changed.minimum_model_confidence+=0.01;
    assert(!CoachingPolicy{changed}.accepts(decision,model));
    CoachingPolicyConfig changed_support;changed_support.supported_taxonomy_version="skill-taxonomy/2.0";
    assert(!CoachingPolicy{changed_support}.accepts(decision,model));
    std::vector<SkillPrerequisite> changed_graph{
        {SkillId::Calculation,SkillId::ThreatRecognition}};
    assert(!CoachingPolicy({},changed_graph).accepts(decision,model));
    ModelSnapshot changed_model=model;changed_model.model_version="player-model/2.0";
    changed_model.snapshot_id=stable_snapshot_id(changed_model);
    assert(!policy.accepts(decision,changed_model));
    ModelSnapshot changed_taxonomy=model;changed_taxonomy.taxonomy_version="skill-taxonomy/2.0";
    changed_taxonomy.snapshot_id=stable_snapshot_id(changed_taxonomy);
    assert(!policy.accepts(decision,changed_taxonomy));
}

void test_no_priority_needed_and_invalid_inputs() {
    auto model=model_from({});
    auto& threat=model.skills.front();
    threat.estimated_level=0.8;threat.confidence=0.8;threat.evidence_count=3;
    threat.independent_game_count=3;threat.recent_performance=0.8;
    threat.last_observed_at_ms=now-day;
    threat.supporting_evidence_ids={"pe-a","pe-b","pe-c"};
    model.snapshot_id=stable_snapshot_id(model);
    const CoachingPolicy policy;
    const auto no_need=policy.decide(model,{{SkillId::ThreatRecognition,true,1.0}});
    assert(no_need.status==CoachingDecisionStatus::NoPriorityNeeded&&!no_need.primary_skill);

    std::string error;
    assert(policy.decide(model,{{SkillId::ThreatRecognition,true,1.0},
                                {SkillId::ThreatRecognition,true,0.8}}, {},&error).decision_id.empty());
    assert(policy.decide(model,{{SkillId::ThreatRecognition,true,0.0}}, {},&error).decision_id.empty());
    assert(policy.decide(model,{{SkillId::ThreatRecognition,true,1.0}},
                         {{SkillId::ThreatRecognition,now+1}},&error).decision_id.empty());
    std::vector<SkillPrerequisite> cycle{
        {SkillId::Calculation,SkillId::ThreatRecognition},
        {SkillId::ThreatRecognition,SkillId::Calculation}};
    CoachingPolicy cyclic_policy({},cycle);
    assert(cyclic_policy.decide(model,{{SkillId::ThreatRecognition,true,1.0}},
                                {},&error).decision_id.empty());
    auto tampered=model;tampered.skills.front().confidence=0.7;
    assert(policy.decide(tampered,{{SkillId::ThreatRecognition,true,1.0}}, {},&error).decision_id.empty());
}

} // namespace

int main() {
    test_explicit_unknown_and_no_curriculum();
    test_ranking_is_deterministic_and_auditable();
    test_recent_priority_activity_changes_ranking_without_claiming_training();
    test_prerequisites_block_advanced_priority_and_raise_foundation();
    test_ready_prerequisites_allow_advanced_candidate();
    test_recency_trend_and_curriculum_value_are_observable();
    test_serialization_and_version_invalidation();
    test_no_priority_needed_and_invalid_inputs();
    std::cout<<"all coaching decision tests passed\n";
}
