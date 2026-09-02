#include "calibration.h"

#include "chess_coach/analysis/game_analyzer.h"
#include "chess_coach/diagnosis/diagnosis.h"
#include "chess_coach/game.h"
#include "chess_coach/player/skill.h"
#include "chess_coach/player_evidence/serialization.h"
#include "chess_coach/training_result/learning_evidence.h"
#include "chess_coach/training_result/training_evaluator.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

using namespace chess_coach;
using namespace chess_coach::calibration;
using namespace chess_coach::diagnosis;
using namespace chess_coach::player;
using namespace chess_coach::player_evidence;
using namespace chess_coach::training;
using namespace chess_coach::training_result;

namespace {

constexpr std::int64_t observed=1'700'000'000'000LL;
constexpr std::int64_t as_of=observed+86'400'000LL;

struct Fixture {
    std::filesystem::path directory;
    std::filesystem::path manifest;
    ~Fixture(){std::error_code error;std::filesystem::remove_all(directory,error);}
};

void write(const std::filesystem::path& path,std::string_view contents) {
    std::ofstream output(path,std::ios::binary|std::ios::trunc);output<<contents;assert(output);
}

TrainingLearningEvidence training_evidence() {
    TrainingContent content;content.fen="rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    content.skill=SkillId::ThreatRecognition;content.task_type=TrainingTaskType::IdentifyThreat;
    content.difficulty=TrainingDifficulty::Intermediate;content.solution_moves={"e2e4"};content.acceptable_moves={"e2e4"};
    content.explanation_reference="calibration-test://threat";content.source={TrainingContentSourceKind::Curated,"calibration-test","1.0"};
    content.content_id=stable_training_content_id(content);
    TrainingSession session;session.player_id="player-private-001";session.primary_objective=SkillId::ThreatRecognition;
    session.target_duration_minutes=10;session.generated_at_ms=observed-1000;session.coaching_decision_id="decision-test";
    session.model_snapshot_id="model-test";session.model_version="player-model/1.1";session.taxonomy_version="skill-taxonomy/1.0";
    session.mapping_version="skill-mapping/1.0";session.coaching_policy_version="coaching-policy/1.0";
    session.training_engine_version="training-engine/1.0";session.training_config_fingerprint="test";session.catalog_version="test/1.0";
    const auto seed=training_session_identity_seed(session);session.exercises.push_back({stable_training_exercise_id(seed,0,content.content_id),0,content});
    session.session_id=stable_training_session_id(session);const auto& exercise=session.exercises.front();
    TrainingAttemptInput input{session.player_id,session.session_id,exercise.exercise_id,0,observed-400,observed-100,{"e2e4"},0,
        {"calibration-test","1.0",TrainingInputMethod::ImportedTest}};
    const auto attempt=make_training_attempt(std::move(input));assert(attempt);const auto result=TrainingEvaluator{}.evaluate(
        session,exercise.exercise_id,{*attempt},TrainingCompletionStatus::Completed,observed);assert(result);
    const auto evidence=adapt_learning_evidence(*result);assert(evidence);return *evidence;
}

PlayerEvidence game_evidence(std::string game_hash) {
    EvidenceSource source;source.diagnosis_version="chess-diagnosis/1.0";source.diagnosis_report_version="chess-diagnosis/1.0";
    source.game_hash=std::move(game_hash);source.engine_identity="stockfish:test";source.engine_config="depth=15;threads=1";
    source.game_analyzer_version="game-analyzer/1.0";source.conclusion_index=0;ChessContext context;
    context.moved_piece=PieceType::Queen;context.from_square="d1";context.to_square="h5";context.played_move="d1h5";
    const std::string key=source.game_hash+"|"+source.engine_identity+"|"+source.engine_config+"|"+
        source.game_analyzer_version+"|"+source.diagnosis_report_version;
    const auto id=stable_evidence_id("player-evidence/1.0","player-private-001","game-001",0,observed,
        DiagnosisType::HangingPiece,EvidenceRole::Primary,0,source.diagnosis_version,key);
    return {id,"player-private-001","game-001",0,observed,DiagnosisType::HangingPiece,DiagnosisSeverity::Major,
        0.9,EvidenceRole::Primary,std::move(context),std::move(source)};
}

std::string assessment(bool blind=true) {
    std::ostringstream output;output<<"HA1\tplayer-private-001\tcoach-a\t"<<as_of<<(blind?"\tBLIND\n":"\tNOT_BLIND\n");
    for(const auto& skill:skill_definitions_v1()){
        const bool threat=skill.id==SkillId::ThreatRecognition;output<<skill.key<<'\t'<<(threat?"0.40":"NA")<<'\t'
            <<(threat?"0.80":"NA")<<"\tUNKNOWN\t"<<(threat?"game-001":"")<<"\t\n";}
    return output.str();
}

std::string reversed_assessment() {
    std::istringstream input(assessment());std::string header,line;std::getline(input,header);std::vector<std::string> rows;
    while(std::getline(input,line))if(!line.empty())rows.push_back(line);std::reverse(rows.begin(),rows.end());
    std::ostringstream output;output<<header<<'\n';for(const auto& row:rows)output<<row<<'\n';return output.str();
}

std::string manifest(std::string engine="stockfish:test") {
    return "{\n"
        "  \"schema\": \"pm-calibration-manifest/1.0\",\n"
        "  \"dataset_id\": \"private-pilot-001\",\n"
        "  \"player_id\": \"player-private-001\",\n"
        "  \"as_of_timestamp_ms\": 1700086400000,\n"
        "  \"games_index\": \"games.tsv\",\n"
        "  \"game_evidence\": \"game-evidence.pe1\",\n"
        "  \"training_evidence\": \"training-evidence.tle1\",\n"
        "  \"human_assessment\": \"assessment.ha1\",\n"
        "  \"engine_identity\": \""+engine+"\",\n"
        "  \"engine_config\": \"depth=15;threads=1\",\n"
        "  \"game_analyzer_version\": \"game-analyzer/1.0\",\n"
        "  \"model_version\": \"player-model/1.1\",\n"
        "  \"taxonomy_version\": \"skill-taxonomy/1.0\",\n"
        "  \"mapping_version\": \"skill-mapping/1.0\",\n"
        "  \"training_policy_version\": \"training-evidence-policy/1.0\"\n"
        "}\n";
}

Fixture fixture() {
    const auto coordinate=std::chrono::steady_clock::now().time_since_epoch().count();
    Fixture value{std::filesystem::temp_directory_path()/("chess-calibration-"+std::to_string(coordinate)),{}};
    std::filesystem::create_directories(value.directory/"games");value.manifest=value.directory/"manifest.json";
    const std::string pgn="[Event \"Calibration\"]\n[Result \"*\"]\n\n1. e4 e5 2. Nf3 Nc6 *\n";
    write(value.directory/"games/game-001.pgn",pgn);std::string error;const auto game=Game::from_pgn(pgn,&error);assert(game&&error.empty());
    write(value.directory/"games.tsv","game-001\t"+std::to_string(observed)+"\tgames/game-001.pgn\n");
    write(value.directory/"game-evidence.pe1",player_evidence::serialize(game_evidence(analysis::game_analysis_hash(*game)))+"\n");
    write(value.directory/"training-evidence.tle1",training_result::serialize(training_evidence())+"\n");
    write(value.directory/"assessment.ha1",assessment());write(value.manifest,manifest());return value;
}

void test_end_to_end_report_is_deterministic_and_source_separated() {
    auto data=fixture();std::string error;const auto first=run_calibration(data.manifest,{1},&error);assert(first&&error.empty());
    const auto second=run_calibration(data.manifest,{1},&error);assert(second&&first->dataset_digest==second->dataset_digest);
    assert(first->markdown==second->markdown&&first->json==second->json&&player::serialize(first->fused_snapshot)==player::serialize(second->fused_snapshot));
    write(data.directory/"assessment.ha1",reversed_assessment());const auto reordered=run_calibration(data.manifest,{1},&error);
    assert(reordered&&reordered->dataset_digest==first->dataset_digest&&reordered->markdown==first->markdown&&reordered->json==first->json);
    assert(first->game_count==1&&first->game_evidence_count==1&&first->training_evidence_count==1&&first->skills.size()==8);
    const auto threat=std::find_if(first->skills.begin(),first->skills.end(),[](const auto& row){return row.skill==SkillId::ThreatRecognition;});
    assert(threat!=first->skills.end()&&threat->game_effective_weight>0.0&&threat->training_effective_weight>0.0);
    assert(threat->game_only_estimate<0.5&&threat->training_only_estimate>0.5&&threat->agreement=="AGREE");
    const auto output=data.directory/"report";assert(write_report(*first,output,&error)&&error.empty());
    assert(std::filesystem::exists(output/"summary.md")&&std::filesystem::exists(output/"results.json")&&std::filesystem::exists(output/"snapshot.pm1"));
}

void test_calibration_rejects_provenance_and_blinding_failures() {
    auto data=fixture();std::string error;write(data.manifest,manifest("another-engine"));
    assert(!run_calibration(data.manifest,{1},&error)&&error.find("provenance")!=std::string::npos);
    write(data.manifest,manifest());write(data.directory/"assessment.ha1",assessment(false));
    assert(!run_calibration(data.manifest,{1},&error)&&error.find("blind")!=std::string::npos);
}

void test_production_gate_requires_twenty_games() {
    auto data=fixture();std::string error;assert(!run_calibration(data.manifest,{},&error));
    assert(error.find("fewer than 20 games")!=std::string::npos);
}

} // namespace

int main() {
    test_end_to_end_report_is_deterministic_and_source_separated();
    test_calibration_rejects_provenance_and_blinding_failures();
    test_production_gate_requires_twenty_games();
    std::cout<<"all player model calibration tests passed\n";
}
