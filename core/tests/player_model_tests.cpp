#include "chess_coach/player/player_model.h"
#include "chess_coach/training_result/training_evaluator.h"

#include <algorithm>
#include <cassert>
#include <iostream>

using namespace chess_coach;
using namespace chess_coach::diagnosis;
using namespace chess_coach::player;
using namespace chess_coach::player_evidence;
using namespace chess_coach::training;
using namespace chess_coach::training_result;

namespace {

constexpr std::int64_t day=24LL*60*60*1000;
constexpr std::int64_t now=200LL*day;

PlayerEvidence observation(std::string id,DiagnosisType type,std::string game,
                           std::int64_t timestamp,double confidence=0.9,
                           DiagnosisSeverity severity=DiagnosisSeverity::Major,
                           EvidenceRole role=EvidenceRole::Primary) {
    EvidenceSource source;
    source.diagnosis_version="chess-diagnosis/1.0";
    source.diagnosis_report_version="chess-diagnosis/1.0";
    source.game_hash="hash-"+game;
    source.engine_identity="stockfish:test";
    source.engine_config="threads=1";
    source.game_analyzer_version="game-analyzer/1.0";
    std::size_t identity_coordinate=0;
    for(const unsigned char byte:id)identity_coordinate=identity_coordinate*131+byte;
    source.conclusion_index=identity_coordinate;
    ChessContext context;
    context.moved_piece=PieceType::Queen;
    context.from_square="d1";context.to_square="h5";context.played_move="d1h5";
    const std::string source_version_key=source.game_hash+"|"+source.engine_identity+"|"+
        source.engine_config+"|"+source.game_analyzer_version+"|"+source.diagnosis_report_version;
    const std::string canonical_id=stable_evidence_id("player-evidence/1.0","player-1",game,0,
        timestamp,type,role,source.conclusion_index,source.diagnosis_version,source_version_key);
    return {canonical_id,"player-1",std::move(game),0,timestamp,type,severity,
            confidence,role,std::move(context),std::move(source)};
}

const PlayerSkillState& state(const ModelSnapshot& snapshot,SkillId skill) {
    const auto found=std::find_if(snapshot.skills.begin(),snapshot.skills.end(),
        [skill](const auto& candidate){return candidate.skill==skill;});
    assert(found!=snapshot.skills.end());return *found;
}

std::vector<PlayerEvidence> repeated(std::size_t count,bool independent_games,
                                     std::int64_t timestamp=now-day) {
    std::vector<PlayerEvidence> result;
    for(std::size_t index=0;index<count;++index)
        result.push_back(observation("e-"+std::to_string(index),DiagnosisType::HangingPiece,
            independent_games?"game-"+std::to_string(index):"one-game",timestamp));
    return result;
}

TrainingContent training_content(std::size_t identity,TrainingTaskType task,
                                 TrainingDifficulty difficulty=TrainingDifficulty::Foundation) {
    TrainingContent value;value.fen="rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    value.skill=SkillId::ThreatRecognition;value.task_type=task;value.difficulty=difficulty;
    value.solution_moves=task==TrainingTaskType::CalculateSequence?
        std::vector<std::string>{"e2e4","e7e5"}:std::vector<std::string>{"e2e4"};
    value.acceptable_moves={"b1c3","e2e4"};value.explanation_reference="concept://threat-recognition";
    value.source={TrainingContentSourceKind::Curated,"pm11-test","1.0"};
    value.metadata={{"identity",std::to_string(identity)}};value.content_id=stable_training_content_id(value);
    assert(validate_training_content(value));return value;
}

TrainingSession training_session(std::size_t session_identity,std::size_t content_identity,
                                 TrainingTaskType task,TrainingDifficulty difficulty,
                                 std::int64_t observed_at) {
    TrainingSession value;value.player_id="player-1";value.primary_objective=SkillId::ThreatRecognition;
    value.target_duration_minutes=10;value.generated_at_ms=observed_at-1000-static_cast<std::int64_t>(session_identity);
    value.coaching_decision_id="decision-"+std::to_string(session_identity);value.model_snapshot_id="source-model";
    value.model_version="player-model/1.0";value.taxonomy_version="skill-taxonomy/1.0";
    value.mapping_version="skill-mapping/1.0";value.coaching_policy_version="coaching-policy/1.0";
    value.training_engine_version="training-engine/1.0";value.training_config_fingerprint="config";
    value.catalog_version="training-catalog/1.0";const auto content=training_content(content_identity,task,difficulty);
    const auto seed=training_session_identity_seed(value);
    value.exercises.push_back({stable_training_exercise_id(seed,0,content.content_id),0,content});
    value.session_id=stable_training_session_id(value);assert(deserialize_training_session(training::serialize(value)));return value;
}

TrainingLearningEvidence training_observation(std::size_t session_identity,std::size_t content_identity,
    TrainingTaskType task,TrainingDifficulty difficulty,std::int64_t observed_at,
    std::size_t wrong_attempts=0,std::size_t hints=0,bool accepted_alternative=false,bool unsolved=false) {
    const auto session=training_session(session_identity,content_identity,task,difficulty,observed_at);
    std::vector<TrainingAttempt> attempts;const auto& exercise=session.exercises.front();
    for(std::size_t index=0;index<wrong_attempts;++index){TrainingAttemptInput input{"player-1",session.session_id,
        exercise.exercise_id,index,observed_at-800+static_cast<std::int64_t>(index)*100,
        observed_at-750+static_cast<std::int64_t>(index)*100,{"g1f3"},std::min(index,hints),
        {"pm11-test","1.0",TrainingInputMethod::ImportedTest}};auto attempt=make_training_attempt(std::move(input));assert(attempt);attempts.push_back(*attempt);}
    TrainingAttemptInput final_input{"player-1",session.session_id,exercise.exercise_id,attempts.size(),
        observed_at-200,observed_at-100,{unsolved?"g1f3":accepted_alternative?"b1c3":
            task==TrainingTaskType::CalculateSequence?"e2e4":"e2e4"},hints,
        {"pm11-test","1.0",TrainingInputMethod::ImportedTest}};
    if(task==TrainingTaskType::CalculateSequence&&!unsolved&&!accepted_alternative)final_input.submitted_moves={"e2e4","e7e5"};
    auto final_attempt=make_training_attempt(std::move(final_input));assert(final_attempt);attempts.push_back(*final_attempt);
    auto result=TrainingEvaluator{}.evaluate(session,exercise.exercise_id,attempts,TrainingCompletionStatus::Completed,observed_at);
    assert(result);auto evidence=adapt_learning_evidence(*result);assert(evidence);return *evidence;
}

void test_taxonomy_and_mapping_are_explicit_and_versioned() {
    std::string error;
    assert(skill_graph_v1().validate(&error)&&error.empty());
    assert(evidence_mapping_v1().validate(&error)&&error.empty());
    assert(skill_graph_v1().version()=="skill-taxonomy/1.0");
    assert(evidence_mapping_v1().version()=="skill-mapping/1.0");
    for(const auto& definition:skill_definitions_v1()){
        bool mapped=false;
        for(const auto& rule:evidence_mapping_v1().rules())if(rule.skill==definition.id)mapped=true;
        assert(mapped);
    }
    const auto hanging=evidence_mapping_v1().rules_for(DiagnosisType::HangingPiece);
    assert(hanging.size()==2);
    assert(std::any_of(hanging.begin(),hanging.end(),[](const auto* rule){
        return rule->skill==SkillId::ThreatRecognition&&rule->weight==1.0&&
            rule->direction==MappingDirection::Challenges&&
            rule->evidence_type==MappedEvidenceType::GameDiagnosis;
    }));
}

void test_unknown_states_do_not_invent_knowledge() {
    std::string error;
    const auto snapshot=PlayerModel{}.build("player-1",now,{},&error);
    assert(error.empty()&&!snapshot.snapshot_id.empty());
    assert(snapshot.skills.size()==skill_definitions_v1().size());
    for(const auto& skill:snapshot.skills){
        assert(skill.estimated_level==0.5&&skill.confidence==0.0);
        assert(skill.evidence_count==0&&skill.independent_game_count==0);
        assert(!skill.recent_performance&&!skill.historical_performance);
        assert(skill.trend==SkillTrend::Unknown);
        assert(skill.retention==RetentionEstimate::Unknown);
        assert(!skill.last_observed_at_ms&&skill.supporting_evidence_ids.empty());
    }
}

void test_mapping_aggregation_and_audit_chain() {
    const std::vector<PlayerEvidence> evidence{
        observation("hang-1",DiagnosisType::HangingPiece,"game-a",now-day),
        observation("king-1",DiagnosisType::KingExposure,"game-b",now-day)
    };
    const auto snapshot=PlayerModel{}.build("player-1",now,evidence);
    const auto& threat=state(snapshot,SkillId::ThreatRecognition);
    const auto& material=state(snapshot,SkillId::MaterialSafety);
    const auto& king=state(snapshot,SkillId::KingSafety);
    assert(threat.evidence_count==1&&threat.supporting_evidence_ids==
        std::vector<std::string>{evidence[0].evidence_id()});
    assert(material.evidence_count==1&&material.supporting_evidence_ids==
        std::vector<std::string>{evidence[0].evidence_id()});
    assert(king.evidence_count==1&&king.supporting_evidence_ids==
        std::vector<std::string>{evidence[1].evidence_id()});
    assert(threat.estimated_level<0.5&&king.estimated_level<0.5);
}

void test_frequency_is_not_treated_as_exposure_or_independence() {
    const auto ten_in_one=PlayerModel{}.build("player-1",now,repeated(10,false));
    const auto three_independent=PlayerModel{}.build("player-1",now,repeated(3,true));
    const auto& one_game=state(ten_in_one,SkillId::ThreatRecognition);
    const auto& three_games=state(three_independent,SkillId::ThreatRecognition);
    assert(one_game.evidence_count==10&&one_game.independent_game_count==1);
    assert(three_games.evidence_count==3&&three_games.independent_game_count==3);
    assert(one_game.confidence<three_games.confidence);
    assert(one_game.estimated_level>three_games.estimated_level);
}

void test_confidence_increases_without_becoming_the_estimate() {
    const auto few=PlayerModel{}.build("player-1",now,repeated(3,true));
    const auto many=PlayerModel{}.build("player-1",now,repeated(40,true));
    const auto& few_state=state(few,SkillId::ThreatRecognition);
    const auto& many_state=state(many,SkillId::ThreatRecognition);
    assert(few_state.confidence<many_state.confidence);
    assert(few_state.confidence<0.4&&many_state.confidence>0.75);
    assert(many_state.confidence!=many_state.estimated_level);
}

void test_recency_and_trend() {
    std::vector<PlayerEvidence> improving;
    for(int index=0;index<3;++index){
        improving.push_back(observation("old-"+std::to_string(index),DiagnosisType::HangingPiece,
            "old-game-"+std::to_string(index),now-80*day,1.0,DiagnosisSeverity::Critical));
        improving.push_back(observation("new-"+std::to_string(index),DiagnosisType::HangingPiece,
            "new-game-"+std::to_string(index),now-5*day,0.5,DiagnosisSeverity::Minor));
    }
    const auto snapshot=PlayerModel{}.build("player-1",now,improving);
    const auto& threat=state(snapshot,SkillId::ThreatRecognition);
    assert(threat.recent_performance&&threat.historical_performance);
    assert(*threat.recent_performance>*threat.historical_performance);
    assert(threat.trend==SkillTrend::Improving);
    assert(threat.retention==RetentionEstimate::Unknown);

    const auto old=PlayerModel{}.build("player-1",now,
        {observation("old-only",DiagnosisType::HangingPiece,"game",now-120*day)});
    const auto recent=PlayerModel{}.build("player-1",now,
        {observation("recent-only",DiagnosisType::HangingPiece,"game",now-day)});
    assert(state(old,SkillId::ThreatRecognition).estimated_level>
           state(recent,SkillId::ThreatRecognition).estimated_level);

    std::vector<PlayerEvidence> declining;
    std::vector<PlayerEvidence> stable;
    for(int index=0;index<3;++index){
        declining.push_back(observation("declining-old-"+std::to_string(index),
            DiagnosisType::HangingPiece,"declining-old-game-"+std::to_string(index),
            now-80*day,0.5,DiagnosisSeverity::Minor));
        declining.push_back(observation("declining-new-"+std::to_string(index),
            DiagnosisType::HangingPiece,"declining-new-game-"+std::to_string(index),
            now-5*day,1.0,DiagnosisSeverity::Critical));
        stable.push_back(observation("stable-old-"+std::to_string(index),
            DiagnosisType::HangingPiece,"stable-old-game-"+std::to_string(index),
            now-80*day,0.8,DiagnosisSeverity::Major));
        stable.push_back(observation("stable-new-"+std::to_string(index),
            DiagnosisType::HangingPiece,"stable-new-game-"+std::to_string(index),
            now-5*day,0.8,DiagnosisSeverity::Major));
    }
    assert(state(PlayerModel{}.build("player-1",now,declining),SkillId::ThreatRecognition).trend==
           SkillTrend::Declining);
    assert(state(PlayerModel{}.build("player-1",now,stable),SkillId::ThreatRecognition).trend==
           SkillTrend::Stable);
}

void test_determinism_serialization_and_invalidation() {
    auto evidence=repeated(4,true);
    std::vector<PlayerEvidence> reversed(evidence.rbegin(),evidence.rend());
    const PlayerModel model;
    const auto first=model.build("player-1",now,evidence);
    const auto second=model.build("player-1",now,reversed);
    assert(first==second);
    const std::string encoded=serialize(first);
    std::string error;
    const auto decoded=deserialize_model_snapshot(encoded,&error);
    assert(decoded&&error.empty()&&*decoded==first&&model.accepts(*decoded));

    std::string tampered=encoded;
    const std::size_t id=tampered.find("706d315f"); // pm1_ in hex
    assert(id!=std::string::npos);tampered[id]=tampered[id]=='7'?'6':'7';
    assert(!deserialize_model_snapshot(tampered,&error)&&!error.empty());
    assert(!deserialize_model_snapshot(encoded+"|trailing",&error)&&!error.empty());

    PlayerModelConfig changed;changed.recency_half_life_ms+=day;
    assert(!PlayerModel{changed}.accepts(first));
    ModelSnapshot old_version=first;old_version.model_version="player-model/0.9";
    assert(!model.accepts(old_version));
    ModelSnapshot old_mapping=first;old_mapping.mapping_version="skill-mapping/0.9";
    assert(!model.accepts(old_mapping));
    ModelSnapshot old_taxonomy=first;old_taxonomy.taxonomy_version="skill-taxonomy/0.9";
    assert(!model.accepts(old_taxonomy));
}

void test_invalid_inputs_are_rejected_and_duplicates_are_idempotent() {
    const PlayerModel model;
    std::string error;
    auto item=observation("same",DiagnosisType::HangingPiece,"game",now-day);
    const auto duplicate=model.build("player-1",now,{item,item},&error);
    assert(error.empty()&&state(duplicate,SkillId::ThreatRecognition).evidence_count==1);
    ChessContext changed=item.context();changed.best_move="a1a8";
    PlayerEvidence conflicting(item.evidence_id(),item.player_id(),item.game_id(),item.move_index(),
        item.timestamp_ms(),item.diagnosis_type(),item.severity(),item.confidence(),item.role(),
        std::move(changed),item.source(),item.schema_version());
    assert(model.build("player-1",now,{item,conflicting},&error).snapshot_id.empty());
    assert(!error.empty());
    assert(model.build("another-player",now,{item},&error).snapshot_id.empty());
    assert(model.build("player-1",now,{observation("future",DiagnosisType::HangingPiece,
        "game",now+1)},&error).snapshot_id.empty());

    EvidenceMapping invalid("bad",{{DiagnosisType::None,SkillId::ThreatRecognition,1.0,
                                    MappingDirection::Challenges}});
    assert(!invalid.validate(&error)&&!error.empty());
    PlayerModelConfig invalid_config;invalid_config.recency_half_life_ms=0;
    assert(PlayerModel{invalid_config}.build("player-1",now,{},&error).snapshot_id.empty());
}

void test_training_evidence_fusion_is_typed_deterministic_and_auditable() {
    const auto game=observation("game",DiagnosisType::HangingPiece,"game-1",now-day);
    std::vector<TrainingLearningEvidence> training{
        training_observation(1,1,TrainingTaskType::IdentifyThreat,TrainingDifficulty::Developing,now-day),
        training_observation(2,2,TrainingTaskType::CalculateSequence,TrainingDifficulty::Intermediate,now-day+1),
        training_observation(3,3,TrainingTaskType::FindBestMove,TrainingDifficulty::Advanced,now-day+2)};
    const auto first=PlayerModel{}.build("player-1",now,{game},training);
    const std::vector<TrainingLearningEvidence> reversed(training.rbegin(),training.rend());
    const auto second=PlayerModel{}.build("player-1",now,{game},reversed);
    assert(first==second&&serialize(first)==serialize(second)&&first.model_version=="player-model/1.1");
    assert(first.training_interpretation_version=="training-evidence-policy/1.0"&&
           !first.training_interpretation_fingerprint.empty());
    assert(first.game_evidence_count==1&&first.training_evidence_count==3);
    const auto& threat=state(first,SkillId::ThreatRecognition);
    assert(threat.game_evidence_count==1&&threat.training_evidence_count==3&&threat.evidence_count==4);
    assert(threat.recognition_evidence_count==1&&threat.calculation_evidence_count==1&&
           threat.execution_evidence_count==1&&threat.independent_training_session_count==3);
    assert(threat.supporting_evidence_ids.size()==4&&threat.retention==RetentionEstimate::Unknown);
    std::string error;auto decoded=deserialize_model_snapshot(serialize(first),&error);
    assert(decoded&&error.empty()&&*decoded==first&&PlayerModel{}.accepts(*decoded));
}

void test_training_interpretation_respects_difficulty_attempts_hints_and_exactness() {
    const auto easy=training_observation(10,10,TrainingTaskType::FindBestMove,
        TrainingDifficulty::Foundation,now-day);
    const auto hard=training_observation(11,11,TrainingTaskType::FindBestMove,
        TrainingDifficulty::Expert,now-day);
    const auto assisted=training_observation(12,12,TrainingTaskType::FindBestMove,
        TrainingDifficulty::Expert,now-day,3,2);
    const auto accepted=training_observation(13,13,TrainingTaskType::FindBestMove,
        TrainingDifficulty::Expert,now-day,0,0,true);
    const auto failed=training_observation(14,14,TrainingTaskType::FindBestMove,
        TrainingDifficulty::Expert,now-day,0,0,false,true);
    const auto estimate=[&](const auto& item){return state(PlayerModel{}.build("player-1",now,{},
        std::vector<TrainingLearningEvidence>{item}),SkillId::ThreatRecognition).estimated_level;};
    assert(estimate(hard)>estimate(easy));
    assert(estimate(hard)>estimate(assisted));
    assert(estimate(hard)>estimate(accepted));
    assert(estimate(failed)<0.5);
}

void test_content_and_session_correlation_prevent_training_inflation() {
    std::vector<TrainingLearningEvidence> repeated_content,different_content;
    for(std::size_t index=0;index<10;++index){
        repeated_content.push_back(training_observation(100+index,500,TrainingTaskType::FindBestMove,
            TrainingDifficulty::Intermediate,now-day+static_cast<std::int64_t>(index)));
        different_content.push_back(training_observation(200+index,600+index,TrainingTaskType::FindBestMove,
            TrainingDifficulty::Intermediate,now-day+static_cast<std::int64_t>(index)));
    }
    const auto repeated_model=PlayerModel{}.build("player-1",now,{},repeated_content);
    const auto diverse_model=PlayerModel{}.build("player-1",now,{},different_content);
    const auto& repeated_state=state(repeated_model,SkillId::ThreatRecognition);
    const auto& diverse_state=state(diverse_model,SkillId::ThreatRecognition);
    assert(repeated_state.training_evidence_count==10&&repeated_state.distinct_training_content_count==1&&
           repeated_state.independent_training_session_count==1);
    assert(diverse_state.distinct_training_content_count==10&&diverse_state.independent_training_session_count==10);
    assert(repeated_state.estimated_level<diverse_state.estimated_level);
    assert(repeated_state.confidence<diverse_state.confidence);
}

void test_training_duplicates_policy_invalidation_and_legacy_snapshots() {
    const auto item=training_observation(300,300,TrainingTaskType::IdentifyThreat,
        TrainingDifficulty::Developing,now-day);std::string error;
    const auto duplicate=PlayerModel{}.build("player-1",now,{},std::vector<TrainingLearningEvidence>{item,item},&error);
    assert(error.empty()&&state(duplicate,SkillId::ThreatRecognition).training_evidence_count==1);
    assert(PlayerModel{}.build("other",now,{},std::vector<TrainingLearningEvidence>{item},&error).snapshot_id.empty());
    TrainingEvidencePolicyConfig changed;changed.hint_penalty=0.5;
    PlayerModel changed_model({},skill_graph_v1(),evidence_mapping_v1(),TrainingEvidencePolicy(changed));
    assert(!changed_model.accepts(duplicate));

    ModelSnapshot legacy;legacy.player_id="legacy";legacy.as_of_timestamp_ms=now;
    legacy.model_version="player-model/1.0";legacy.taxonomy_version="skill-taxonomy/1.0";
    legacy.mapping_version="skill-mapping/1.0";legacy.config_fingerprint="legacy-config";
    legacy.source_evidence_digest=stable_source_evidence_digest({});
    for(const auto& definition:skill_definitions_v1()){
        PlayerSkillState skill;skill.skill=definition.id;skill.model_version=legacy.model_version;
        skill.mapping_version=legacy.mapping_version;legacy.skills.push_back(std::move(skill));
    }
    legacy.snapshot_id=stable_snapshot_id(legacy);auto restored=deserialize_model_snapshot(serialize(legacy),&error);
    assert(restored&&error.empty()&&*restored==legacy&&!PlayerModel{}.accepts(*restored));
}

} // namespace

int main() {
    test_taxonomy_and_mapping_are_explicit_and_versioned();
    test_unknown_states_do_not_invent_knowledge();
    test_mapping_aggregation_and_audit_chain();
    test_frequency_is_not_treated_as_exposure_or_independence();
    test_confidence_increases_without_becoming_the_estimate();
    test_recency_and_trend();
    test_determinism_serialization_and_invalidation();
    test_invalid_inputs_are_rejected_and_duplicates_are_idempotent();
    test_training_evidence_fusion_is_typed_deterministic_and_auditable();
    test_training_interpretation_respects_difficulty_attempts_hints_and_exactness();
    test_content_and_session_correlation_prevent_training_inflation();
    test_training_duplicates_policy_invalidation_and_legacy_snapshots();
    std::cout<<"all player model tests passed\n";
}
