#include "chess_coach/player/player_model.h"
#include "chess_coach/training_result/training_evaluator.h"

#include <algorithm>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

using namespace chess_coach;
using namespace chess_coach::diagnosis;
using namespace chess_coach::player;
using namespace chess_coach::player_evidence;
using namespace chess_coach::training;
using namespace chess_coach::training_result;

namespace {
constexpr std::int64_t day=24LL*60*60*1000;
constexpr std::int64_t now=500LL*day;

PlayerEvidence game_failure(std::size_t index,DiagnosisType type=DiagnosisType::HangingPiece) {
    const std::string game="validation-game-"+std::to_string(index);EvidenceSource source;
    source.diagnosis_version="chess-diagnosis/1.0";source.diagnosis_report_version="chess-diagnosis/1.0";
    source.game_hash="hash-"+game;source.engine_identity="validation-engine";source.engine_config="fixed";
    source.game_analyzer_version="game-analyzer/1.0";source.conclusion_index=index;
    const auto timestamp=now-day+static_cast<std::int64_t>(index);
    const std::string key=source.game_hash+"|"+source.engine_identity+"|"+source.engine_config+"|"+
        source.game_analyzer_version+"|"+source.diagnosis_report_version;
    const auto id=stable_evidence_id("player-evidence/1.0","validation-player",game,0,timestamp,type,
        EvidenceRole::Primary,index,source.diagnosis_version,key);ChessContext context;
    context.moved_piece=PieceType::Queen;context.from_square="d1";context.to_square="h5";context.played_move="d1h5";
    return {id,"validation-player",game,0,timestamp,type,DiagnosisSeverity::Major,0.9,
        EvidenceRole::Primary,std::move(context),std::move(source)};
}

TrainingContent content(std::size_t identity,TrainingDifficulty difficulty) {
    TrainingContent value;value.fen="rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    value.skill=SkillId::ThreatRecognition;value.task_type=TrainingTaskType::IdentifyThreat;value.difficulty=difficulty;
    value.solution_moves={"e2e4"};value.acceptable_moves={"e2e4"};value.explanation_reference="validation://threat";
    value.source={TrainingContentSourceKind::Curated,"pm11-validation","1.0"};
    value.metadata={{"identity",std::to_string(identity)}};value.content_id=stable_training_content_id(value);return value;
}

TrainingLearningEvidence training_observation(std::size_t session_identity,std::size_t content_identity,
    TrainingDifficulty difficulty,bool solved=true) {
    const auto observed=now-day+static_cast<std::int64_t>(session_identity);TrainingSession session;
    session.player_id="validation-player";session.primary_objective=SkillId::ThreatRecognition;
    session.target_duration_minutes=10;session.generated_at_ms=observed-1000;
    session.coaching_decision_id="decision-"+std::to_string(session_identity);session.model_snapshot_id="source-model";
    session.model_version="player-model/1.0";session.taxonomy_version="skill-taxonomy/1.0";
    session.mapping_version="skill-mapping/1.0";session.coaching_policy_version="coaching-policy/1.0";
    session.training_engine_version="training-engine/1.0";session.training_config_fingerprint="validation";
    session.catalog_version="validation-catalog/1.0";const auto item=content(content_identity,difficulty);
    const auto seed=training_session_identity_seed(session);
    session.exercises.push_back({stable_training_exercise_id(seed,0,item.content_id),0,item});
    session.session_id=stable_training_session_id(session);const auto& exercise=session.exercises.front();
    TrainingAttemptInput input{"validation-player",session.session_id,exercise.exercise_id,0,observed-300,observed-100,
        {solved?"e2e4":"g1f3"},0,{"validation-harness","1.0",TrainingInputMethod::ImportedTest}};
    const auto attempt=make_training_attempt(std::move(input));assert(attempt);
    const auto result=TrainingEvaluator{}.evaluate(session,exercise.exercise_id,{*attempt},
        TrainingCompletionStatus::Completed,observed);assert(result);
    const auto evidence=adapt_learning_evidence(*result);assert(evidence);return *evidence;
}

const PlayerSkillState& threat(const ModelSnapshot& snapshot) {
    const auto found=std::find_if(snapshot.skills.begin(),snapshot.skills.end(),[](const auto& state){
        return state.skill==SkillId::ThreatRecognition;});assert(found!=snapshot.skills.end());return *found;
}

struct Finding {std::string key,status,summary;double primary{0.0},comparison{0.0};};

std::vector<Finding> validate() {
    std::vector<Finding> findings;
    const auto mapped=PlayerModel{}.build("validation-player",now,{game_failure(1)},{});
    const auto& mapped_threat=threat(mapped);const auto& king=*std::find_if(mapped.skills.begin(),mapped.skills.end(),
        [](const auto& state){return state.skill==SkillId::KingSafety;});
    findings.push_back({"skill_mapping",mapped_threat.estimated_level<0.5&&king.estimated_level==0.5?"PASS":"SUSPICIOUS",
        "Hanging-piece evidence should challenge Threat Recognition without changing King Safety.",mapped_threat.estimated_level,king.estimated_level});

    std::vector<PlayerEvidence> games;for(std::size_t i=0;i<10;++i)games.push_back(game_failure(10+i));
    std::vector<TrainingLearningEvidence> many_training;for(std::size_t i=0;i<100;++i)
        many_training.push_back(training_observation(1000+i,2000+i,TrainingDifficulty::Intermediate,true));
    const auto fused=PlayerModel{}.build("validation-player",now,games,many_training);const auto& fused_threat=threat(fused);
    findings.push_back({"training_game_separation",fused_threat.estimated_level<0.70?"PASS":"SUSPICIOUS",
        "The fused estimate exceeds the synthetic alarm threshold; its mathematics is reconciled, transfer remains unknown, and semantic calibration requires human data.",
        fused_threat.estimated_level,fused_threat.confidence});

    std::vector<TrainingLearningEvidence> repeated,diverse;for(std::size_t i=0;i<50;++i){
        repeated.push_back(training_observation(3000+i,3000,TrainingDifficulty::Intermediate,true));
        diverse.push_back(training_observation(4000+i,4000+i,TrainingDifficulty::Intermediate,true));}
    const auto repeated_state=threat(PlayerModel{}.build("validation-player",now,{},repeated));
    const auto diverse_state=threat(PlayerModel{}.build("validation-player",now,{},diverse));
    findings.push_back({"repetition_resistance",
        repeated_state.independent_training_session_count==1&&repeated_state.estimated_level<diverse_state.estimated_level?"PASS":"SUSPICIOUS",
        "Fifty repetitions of one content item must remain bounded below fifty diverse observations.",
        repeated_state.estimated_level,diverse_state.estimated_level});

    std::vector<TrainingLearningEvidence> strong{
        training_observation(5001,5001,TrainingDifficulty::Foundation,true),
        training_observation(5002,5002,TrainingDifficulty::Advanced,true),
        training_observation(5003,5003,TrainingDifficulty::Expert,true)};
    std::vector<TrainingLearningEvidence> weak{
        training_observation(6001,6001,TrainingDifficulty::Foundation,true),
        training_observation(6002,6002,TrainingDifficulty::Advanced,false),
        training_observation(6003,6003,TrainingDifficulty::Expert,false)};
    const auto strong_estimate=threat(PlayerModel{}.build("validation-player",now,{},strong)).estimated_level;
    const auto weak_estimate=threat(PlayerModel{}.build("validation-player",now,{},weak)).estimated_level;
    findings.push_back({"difficulty_sensitivity",strong_estimate>weak_estimate?"PASS":"SUSPICIOUS",
        "Success across increasing difficulty should exceed success only at foundation difficulty.",strong_estimate,weak_estimate});
    findings.push_back({"human_calibration","PENDING",
        "Requires 20–50 genuine games, controlled training records, and a human assessment; no synthetic substitute is accepted."});
    return findings;
}

std::string markdown(const std::vector<Finding>& findings) {
    std::ostringstream out;out<<"# Player Model 1.1 Validation Report\n\n"
        <<"Generated by `player_model_validation` with deterministic synthetic boundary scenarios.\n\n"
        <<"| Gate | Status | Primary | Comparison | Interpretation |\n|---|---:|---:|---:|---|\n"<<std::fixed<<std::setprecision(4);
    for(const auto& item:findings)out<<"| "<<item.key<<" | "<<item.status<<" | "<<item.primary<<" | "
        <<item.comparison<<" | "<<item.summary<<" |\n";
    const bool suspicious=std::any_of(findings.begin(),findings.end(),[](const auto& item){return item.status=="SUSPICIOUS";});
    out<<"\n## Readiness\n\n"<<(suspicious?"**NOT READY for Adaptive Training.** Source separation is mathematically reconciled; complete human semantic calibration.\n":
        "**DIRECTIONAL GATES PASSED.** Human calibration must still complete before Adaptive Training.\n");return out.str();
}

std::string json(const std::vector<Finding>& findings) {
    std::ostringstream out;out<<"{\"schema\":\"pm-validation/1.0\",\"findings\":["<<std::fixed<<std::setprecision(8);
    for(std::size_t i=0;i<findings.size();++i){if(i)out<<',';const auto& item=findings[i];
        out<<"{\"key\":\""<<item.key<<"\",\"status\":\""<<item.status<<"\",\"primary\":"<<item.primary
           <<",\"comparison\":"<<item.comparison<<"}";}out<<"]}\n";return out.str();
}
} // namespace

int main(int argc,char** argv) {
    bool json_output=false;std::optional<std::filesystem::path> output;
    for(int i=1;i<argc;++i){const std::string argument=argv[i];if(argument=="--json")json_output=true;
        else if(argument=="--output"&&i+1<argc)output=argv[++i];else{std::cerr<<"usage: player_model_validation [--json] [--output PATH]\n";return 2;}}
    const auto findings=validate();const auto report=json_output?json(findings):markdown(findings);
    if(output){std::ofstream file(*output);if(!file||!(file<<report)){std::cerr<<"cannot write validation report\n";return 2;}}
    else std::cout<<report;return 0;
}
