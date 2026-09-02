#include "preparation.h"

#include "chess_coach/analysis/analysis_cache.h"
#include "chess_coach/analysis/game_analyzer.h"
#include "chess_coach/diagnosis/mistake_classifier.h"
#include "chess_coach/game.h"
#include "chess_coach/player_evidence/adapter.h"
#include "chess_coach/player_evidence/serialization.h"

#include <algorithm>
#include <fstream>
#include <future>
#include <sstream>

namespace chess_coach::calibration {
namespace {

struct IndexedGame { std::string id; std::int64_t timestamp_ms; std::filesystem::path pgn; };

bool load_index(const std::filesystem::path& index, std::vector<IndexedGame>* games, std::string* error) {
    std::ifstream input(index); if (!input) { *error = "cannot read games index"; return false; }
    std::string line; std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number; if (line.empty()) continue;
        std::istringstream row(line); std::string id, timestamp, relative, extra;
        if (!std::getline(row,id,'\t') || !std::getline(row,timestamp,'\t') || !std::getline(row,relative,'\t') ||
            std::getline(row,extra,'\t') || id.empty() || relative.empty()) { *error="invalid games index row "+std::to_string(line_number); return false; }
        try { games->push_back({std::move(id),std::stoll(timestamp),std::filesystem::path(relative)}); }
        catch (...) { *error="invalid game timestamp at row "+std::to_string(line_number); return false; }
    }
    std::sort(games->begin(),games->end(),[](const auto& left,const auto& right){ return left.id < right.id; });
    for (std::size_t i=1;i<games->size();++i) if ((*games)[i-1].id==(*games)[i].id) { *error="duplicate game id"; return false; }
    return !games->empty() || ((*error="games index is empty"), false);
}

std::string read_file(const std::filesystem::path& path) {
    std::ifstream input(path,std::ios::binary); return {std::istreambuf_iterator<char>(input),{}};
}

analysis::GameAnalysisReport analyze(analysis::GameAnalyzer& analyzer, const Game& game,
                                     const analysis::GameAnalysisConfig& config) {
    std::promise<analysis::GameAnalysisReport> completion; auto future=completion.get_future();
    analyzer.analyze(game,config,{},[&](const auto& result){ completion.set_value(result); });
    return future.get();
}

std::string digest(const std::string& value) {
    // Fixed FNV-1a digest for a compact, reproducible run marker. Canonical
    // evidence IDs remain the durable provenance identity.
    std::uint64_t hash=14695981039346656037ULL;
    for(const unsigned char character:value){hash^=character;hash*=1099511628211ULL;}
    std::ostringstream output;output<<std::hex<<hash;return output.str();
}

} // namespace

bool prepare_game_evidence(const std::filesystem::path& games_index, const std::filesystem::path& output,
                           std::shared_ptr<engine::ChessEngine> engine, const EvidencePreparationConfig& config,
                           EvidencePreparationReport* report, std::string* error) {
    if (error) error->clear(); if (report) *report={};
    if (!engine || config.player_id.empty() || config.engine_identity.empty() || config.engine_config.empty() || config.depth <= 0) {
        if (error) *error="engine, player_id, engine provenance, and positive depth are required"; return false;
    }
    std::vector<IndexedGame> games; std::string local_error;
    if (!load_index(games_index,&games,&local_error)) { if(error)*error=local_error; return false; }
    auto cache=std::make_shared<analysis::MemoryAnalysisCache>(); analysis::GameAnalyzer analyzer(std::move(engine),cache);
    analysis::GameAnalysisConfig settings; settings.limits.depth=config.depth; settings.engine_identity=config.engine_identity;
    settings.engine_config=config.engine_config; settings.analyzer_version=config.analyzer_version;
    diagnosis::MistakeClassifier classifier; player_evidence::EvidenceAdapter adapter; std::vector<std::string> evidence;
    for (const auto& entry:games) {
        const auto pgn_path=games_index.parent_path()/entry.pgn;
        const std::string pgn=read_file(pgn_path); if(pgn.empty()){if(error)*error="cannot read PGN for "+entry.id;return false;}
        const auto game=Game::from_pgn(pgn,&local_error); if(!game){if(error)*error="cannot parse PGN for "+entry.id+": "+local_error;return false;}
        const auto analysis=analyze(analyzer,*game,settings);
        if(analysis.status!=analysis::GameAnalysisStatus::Completed){if(error)*error="analysis failed for "+entry.id+": "+analysis.error;return false;}
        const auto diagnoses=classifier.classify_game(*game,analysis);
        auto one_game=adapter.adapt({config.player_id,entry.id,entry.timestamp_ms,{}},*game,diagnoses,&local_error);
        if(!local_error.empty()){if(error)*error="evidence adaptation failed for "+entry.id+": "+local_error;return false;}
        for (const auto& item : one_game) evidence.push_back(player_evidence::serialize(item));
    }
    std::sort(evidence.begin(),evidence.end());
    std::ostringstream content; for(const auto& item:evidence) content<<item<<'\n';
    std::error_code fs_error; std::filesystem::create_directories(output.parent_path(),fs_error);
    std::ofstream out(output,std::ios::binary|std::ios::trunc); if(!out){if(error)*error="cannot write PE1 output";return false;} out<<content.str(); if(!out){if(error)*error="failed writing PE1 output";return false;}
    if(report){report->game_count=games.size();report->evidence_count=evidence.size();report->game_evidence_digest=digest(content.str());}
    return true;
}

} // namespace chess_coach::calibration
