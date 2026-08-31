#include "chess_coach/player_evidence/adapter.h"
#include "chess_coach/player_evidence/store.h"

#include "chess_coach/diagnosis/mistake_classifier.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <type_traits>

using namespace chess_coach;
using namespace chess_coach::analysis;
using namespace chess_coach::diagnosis;
using namespace chess_coach::engine;
using namespace chess_coach::player_evidence;

static_assert(std::is_copy_constructible_v<PlayerEvidence>);
static_assert(!std::is_copy_assignable_v<PlayerEvidence>);
static_assert(!std::is_move_assignable_v<PlayerEvidence>);

namespace {

EngineScore cp(int value) { return {ScoreType::Centipawns,value,ScoreBound::Exact}; }

struct Fixture {
    Game game;
    GameDiagnosisReport diagnoses;
};

Fixture hanging_fixture() {
    Position before=*Position::from_fen("4k3/8/5n2/8/8/8/8/3QK3 w - - 0 1");
    Move move=*Position::move_from_uci("d1h5");
    Position after=before;const bool applied=after.apply(move);assert(applied);
    AnalyzedMove analyzed;
    analyzed.move={move,before.san_for(move),std::nullopt};
    analyzed.before.status=AnalysisStatus::Completed;
    analyzed.before.position_fen=before.to_fen();
    analyzed.before.depth=18;
    analyzed.before.score=cp(500);
    analyzed.before.best_move="d1a4";
    analyzed.before.principal_variation={"d1a4"};
    analyzed.after.status=AnalysisStatus::Completed;
    analyzed.after.position_fen=after.to_fen();
    analyzed.after.depth=18;
    analyzed.after.score=cp(900);
    analyzed.after.best_move="f6h5";
    analyzed.after.principal_variation={"f6h5"};
    analyzed.evidence=build_move_analysis(before,move,analyzed.before,analyzed.after,{},&analyzed.evidence_error);
    Game game(before);const bool played=game.play(move);assert(played);
    GameAnalysisReport report;
    report.analysis_id=77;
    report.status=GameAnalysisStatus::Completed;
    report.game_hash=game_analysis_hash(game);
    report.config.engine_identity="stockfish:test-build";
    report.config.engine_config="threads=1;hash=16";
    report.config.analyzer_version="game-analyzer/1.0";
    report.moves.push_back(std::move(analyzed));
    return {game,MistakeClassifier{}.classify_game(game,report)};
}

std::vector<PlayerEvidence> adapt(const Fixture& fixture,std::string game_id="game-14",
                                  std::int64_t timestamp=1720000000123LL) {
    EvidenceAdapterInput input{"player-7",std::move(game_id),timestamp,{}};
    std::string error;
    auto evidence=EvidenceAdapter{}.adapt(input,fixture.game,fixture.diagnoses,&error);
    assert(error.empty());
    return evidence;
}

void test_determinism_immutability_and_mapping() {
    const Fixture fixture=hanging_fixture();
    auto first=adapt(fixture);
    auto second=adapt(fixture);
    assert(first==second);
    assert(first.size()>=2); // hanging piece plus independently supported material loss
    assert(first[0].evidence_id()!=first[1].evidence_id());
    assert(first[0].move_index()==0&&first[1].move_index()==0);
    assert(first[0].role()==EvidenceRole::Primary);
    assert(first[1].role()==EvidenceRole::Secondary);
    assert(first[0].diagnosis_type()==DiagnosisType::HangingPiece);
    assert(first[1].diagnosis_type()==DiagnosisType::MaterialLoss);
    assert(first[0].severity()==fixture.diagnoses.moves[0].severity);
    assert(first[0].confidence()==fixture.diagnoses.moves[0].conclusions[0].confidence);
}

void test_provenance_timestamp_and_context() {
    const Fixture fixture=hanging_fixture();
    const auto evidence=adapt(fixture,"game-27",1721111111222LL);
    const PlayerEvidence& item=evidence.front();
    assert(item.player_id()=="player-7");
    assert(item.game_id()=="game-27");
    assert(item.timestamp_ms()==1721111111222LL);
    assert(item.schema_version()=="player-evidence/1.0");
    assert(item.source().diagnosis_version=="chess-diagnosis/1.0");
    assert(item.source().diagnosis_report_version=="chess-diagnosis/1.0");
    assert(item.source().analysis_id==77);
    assert(item.source().engine_identity=="stockfish:test-build");
    assert(item.source().engine_config=="threads=1;hash=16");
    assert(item.source().game_hash==fixture.diagnoses.game_hash);
    assert(!item.source().supporting_fact_codes.empty());
    assert(item.context().moved_piece==PieceType::Queen);
    assert(item.context().from_square=="d1"&&item.context().to_square=="h5");
    assert(item.context().captured_piece==PieceType::Queen);
    assert(item.context().material_delta==-9);
    assert(item.context().centipawn_loss==1400);
    assert(item.context().phase==GamePhase::Opening);
    assert(item.context().best_reply=="f6h5");
}

void test_games_and_versions_are_independent() {
    Fixture fixture=hanging_fixture();
    auto game14=adapt(fixture,"game-14");
    auto game15=adapt(fixture,"game-15");
    assert(game14.front().evidence_id()!=game15.front().evidence_id());

    Fixture changed=hanging_fixture();
    changed.diagnoses.engine_identity="stockfish:different-build";
    auto reanalyzed=adapt(changed,"game-14");
    assert(game14.front().evidence_id()!=reanalyzed.front().evidence_id());
}

void test_move_timestamp_validation_and_no_diagnosis() {
    const Fixture fixture=hanging_fixture();
    EvidenceAdapterInput timestamped{"player-7","game-14",1,{9999}};
    auto evidence=EvidenceAdapter{}.adapt(timestamped,fixture.game,fixture.diagnoses);
    assert(!evidence.empty()&&evidence.front().timestamp_ms()==9999);
    timestamped.move_timestamps_ms={1,2};
    std::string error;
    assert(EvidenceAdapter{}.adapt(timestamped,fixture.game,fixture.diagnoses,&error).empty());
    assert(!error.empty());

    Game quiet;
    const bool played=quiet.play_san("e4");assert(played);
    GameDiagnosisReport no_diagnosis;
    no_diagnosis.game_hash=game_analysis_hash(quiet);
    no_diagnosis.moves.resize(1);
    EvidenceAdapterInput input{"player-7","quiet-game",42,{}};
    error.clear();
    assert(EvidenceAdapter{}.adapt(input,quiet,no_diagnosis,&error).empty());
    assert(error.empty());
}

void test_lossless_serialization_and_tamper_detection() {
    const auto observations=adapt(hanging_fixture());
    const PlayerEvidence& original=observations.front();
    const std::string encoded=serialize(original);
    std::string error;
    auto decoded=deserialize(encoded,&error);
    assert(decoded&&error.empty()&&*decoded==original);
    std::string tampered=encoded;
    const std::size_t id_position=tampered.find("7065315f"); // hex for pe1_
    assert(id_position!=std::string::npos);
    tampered[id_position]=tampered[id_position]=='7'?'6':'7';
    assert(!deserialize(tampered,&error));
    assert(!error.empty());
}

void test_append_only_stores() {
    auto observations=adapt(hanging_fixture());
    MemoryPlayerEvidenceStore memory;
    std::string error;
    for(const auto& item:observations)assert(memory.append(item,&error));
    const std::size_t expected=observations.size();
    assert(memory.append(observations.front(),&error));
    assert(memory.size()==expected);
    assert(memory.get(observations.front().evidence_id())==observations.front());
    assert(memory.for_player("player-7").size()==expected);

    ChessContext changed_context=observations.front().context();
    changed_context.best_move="different";
    PlayerEvidence conflicting(observations.front().evidence_id(),observations.front().player_id(),
        observations.front().game_id(),observations.front().move_index(),observations.front().timestamp_ms(),
        observations.front().diagnosis_type(),observations.front().severity(),observations.front().confidence(),
        observations.front().role(),changed_context,observations.front().source(),observations.front().schema_version());
    assert(!memory.append(conflicting,&error));
    assert(!error.empty()&&memory.size()==expected);

    const auto unique=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path=std::filesystem::temp_directory_path()/
        ("chess-coach-player-evidence-"+std::to_string(unique)+".txt");
    std::error_code ignored;std::filesystem::remove(path,ignored);
    {
        FilePlayerEvidenceStore file(path,&error);assert(error.empty());
        for(const auto& item:observations)assert(file.append(item,&error));
        assert(file.append(observations.front(),&error));
        assert(file.size()==expected);
    }
    {
        FilePlayerEvidenceStore restored(path,&error);assert(error.empty());
        assert(restored.size()==expected);
        assert(restored.for_player("player-7").size()==expected);
        for(const auto& item:observations)assert(restored.get(item.evidence_id())==item);
    }
    std::filesystem::remove(path,ignored);
}

} // namespace

int main(){
    test_determinism_immutability_and_mapping();
    test_provenance_timestamp_and_context();
    test_games_and_versions_are_independent();
    test_move_timestamp_validation_and_no_diagnosis();
    test_lossless_serialization_and_tamper_detection();
    test_append_only_stores();
    std::cout<<"all player evidence tests passed\n";
}
