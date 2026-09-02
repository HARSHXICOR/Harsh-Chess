#include "preparation.h"

#include "chess_coach/engine/mock_engine.h"
#include "chess_coach/player_evidence/serialization.h"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace chess_coach;

namespace {

void write(const std::filesystem::path& path, std::string_view contents) {
    std::ofstream output(path); output << contents; assert(output);
}

void test_preparation_writes_canonical_provenanced_pe1() {
    const auto directory=std::filesystem::temp_directory_path()/
        ("chess-calibration-prepare-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(directory/"games");
    write(directory/"games/game-001.pgn","[Event \"Test\"]\n[Result \"*\"]\n\n1. e4 e5 2. Nf3 Nc6 *\n");
    write(directory/"games.tsv","game-001\t1700000000000\tgames/game-001.pgn\n");
    auto responder=[](engine::RequestId,const Position& position,const engine::AnalysisLimits&) {
        engine::AnalysisResult result; result.status=engine::AnalysisStatus::Completed; result.depth=15;
        result.score={engine::ScoreType::Centipawns,0,engine::ScoreBound::Exact}; const auto moves=position.legal_moves();
        assert(!moves.empty()); result.best_move=position.move_to_uci(moves.front()); result.principal_variation={result.best_move}; return result;
    };
    auto engine=std::make_shared<engine::MockEngine>(responder);
    calibration::EvidencePreparationConfig config{"player-001","mock/1","depth=15;threads=1", "game-analyzer/1.0",15};
    calibration::EvidencePreparationReport report; std::string error;
    assert(calibration::prepare_game_evidence(directory/"games.tsv",directory/"game-evidence.pe1",engine,config,&report,&error));
    assert(error.empty()&&report.game_count==1&&!report.game_evidence_digest.empty());
    std::ifstream input(directory/"game-evidence.pe1"); std::string line; while(std::getline(input,line)) if(!line.empty()) {
        const auto evidence=player_evidence::deserialize(line,&error); assert(evidence&&error.empty());
        assert(evidence->player_id()=="player-001"&&evidence->source().engine_identity=="mock/1");
    }
    std::error_code ignored; std::filesystem::remove_all(directory,ignored);
}

} // namespace

int main() { test_preparation_writes_canonical_provenanced_pe1(); std::cout<<"player model calibration preparation tests passed\n"; }
