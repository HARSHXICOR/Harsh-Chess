#include "chess_coach/analysis/analysis_cache.h"

#include <fstream>
#include <iomanip>
#include <sstream>

namespace chess_coach::analysis {
namespace {

void component(std::ostringstream& output, std::string_view value) {
    output << value.size() << ':' << value << '|';
}

void write_score(std::ostream& output, const engine::EngineScore& score) {
    output << static_cast<int>(score.type) << ' ' << score.value << ' ' << static_cast<int>(score.bound) << ' ';
}

bool read_score(std::istream& input, engine::EngineScore& score) {
    int type = 0, bound = 0;
    if (!(input >> type >> score.value >> bound)) return false;
    if (type < static_cast<int>(engine::ScoreType::Centipawns) ||
        type > static_cast<int>(engine::ScoreType::Mate) ||
        bound < static_cast<int>(engine::ScoreBound::Exact) ||
        bound > static_cast<int>(engine::ScoreBound::Upper)) return false;
    score.type = static_cast<engine::ScoreType>(type);
    score.bound = static_cast<engine::ScoreBound>(bound);
    return true;
}

std::string serialize(const std::string& key, const engine::AnalysisResult& result) {
    std::ostringstream output;
    output << "CCA1 " << std::quoted(key) << ' '
           << std::quoted(result.engine.name) << ' ' << std::quoted(result.engine.author) << ' '
           << std::quoted(result.engine.version) << ' ' << std::quoted(result.position_fen) << ' '
           << result.depth << ' ' << result.selective_depth << ' ' << result.nodes << ' '
           << result.nps << ' ' << result.elapsed_ms << ' ' << (result.score ? 1 : 0) << ' ';
    if (result.score) write_score(output, *result.score);
    output << std::quoted(result.best_move) << ' ' << std::quoted(result.ponder_move) << ' '
           << result.principal_variation.size() << ' ';
    for (const auto& move : result.principal_variation) output << std::quoted(move) << ' ';
    output << result.alternatives.size() << ' ';
    for (const auto& variation : result.alternatives) {
        output << variation.rank << ' ';
        write_score(output, variation.score);
        output << variation.moves.size() << ' ';
        for (const auto& move : variation.moves) output << std::quoted(move) << ' ';
    }
    return output.str();
}

bool deserialize(std::string_view line, std::string& key, engine::AnalysisResult& result) {
    std::istringstream input{std::string(line)};
    std::string format;
    if (!(input >> format) || format != "CCA1" ||
        !(input >> std::quoted(key) >> std::quoted(result.engine.name) >> std::quoted(result.engine.author) >>
          std::quoted(result.engine.version) >> std::quoted(result.position_fen) >> result.depth >>
          result.selective_depth >> result.nodes >> result.nps >> result.elapsed_ms)) return false;
    int has_score = 0;
    if (!(input >> has_score)) return false;
    if (has_score) {
        engine::EngineScore score;
        if (!read_score(input, score)) return false;
        result.score = score;
    }
    if (!(input >> std::quoted(result.best_move) >> std::quoted(result.ponder_move))) return false;
    std::size_t pv_count = 0;
    if (!(input >> pv_count) || pv_count > 1024) return false;
    for (std::size_t index = 0; index < pv_count; ++index) {
        std::string move;
        if (!(input >> std::quoted(move))) return false;
        result.principal_variation.push_back(std::move(move));
    }
    std::size_t alternative_count = 0;
    if (!(input >> alternative_count) || alternative_count > 256) return false;
    for (std::size_t index = 0; index < alternative_count; ++index) {
        engine::PrincipalVariation variation;
        std::size_t move_count = 0;
        if (!(input >> variation.rank) || !read_score(input, variation.score) ||
            !(input >> move_count) || move_count > 1024) return false;
        for (std::size_t move_index = 0; move_index < move_count; ++move_index) {
            std::string move;
            if (!(input >> std::quoted(move))) return false;
            variation.moves.push_back(std::move(move));
        }
        result.alternatives.push_back(std::move(variation));
    }
    result.status = engine::AnalysisStatus::Completed;
    result.request_id = 0;
    return true;
}

} // namespace

std::string AnalysisCacheKey::stable_string() const {
    std::ostringstream output;
    component(output, position_key);
    component(output, engine_identity);
    component(output, engine_config);
    component(output, analyzer_version);
    output << "d=" << (limits.depth ? std::to_string(*limits.depth) : "-")
           << ";n=" << (limits.nodes ? std::to_string(*limits.nodes) : "-")
           << ";t=" << (limits.move_time_ms ? std::to_string(*limits.move_time_ms) : "-")
           << ";pv=" << limits.multi_pv;
    return output.str();
}

std::optional<engine::AnalysisResult> MemoryAnalysisCache::get(const AnalysisCacheKey& key) {
    std::lock_guard lock(mutex_);
    auto found = entries_.find(key.stable_string());
    return found == entries_.end() ? std::nullopt : std::optional(found->second);
}

bool MemoryAnalysisCache::put(const AnalysisCacheKey& key, const engine::AnalysisResult& result, std::string* error) {
    if (result.status != engine::AnalysisStatus::Completed) {
        if (error) *error = "only completed engine results can be cached";
        return false;
    }
    std::lock_guard lock(mutex_);
    entries_[key.stable_string()] = result;
    return true;
}

std::size_t MemoryAnalysisCache::size() const { std::lock_guard lock(mutex_); return entries_.size(); }

FileAnalysisCache::FileAnalysisCache(std::filesystem::path path, std::string* error) : path_(std::move(path)) {
    load(error);
}

void FileAnalysisCache::load(std::string* error) {
    std::lock_guard lock(mutex_);
    if (!std::filesystem::exists(path_)) return;
    std::ifstream input(path_);
    if (!input) {
        if (error) *error = "unable to open analysis cache: " + path_.string();
        return;
    }
    std::string line;
    std::size_t invalid_records = 0;
    while (std::getline(input, line)) {
        std::string key;
        engine::AnalysisResult result;
        if (deserialize(line, key, result)) entries_[std::move(key)] = std::move(result);
        else ++invalid_records;
    }
    if (!input.eof() && error) *error = "unable to read analysis cache: " + path_.string();
    else if (invalid_records > 0 && error)
        *error = "ignored " + std::to_string(invalid_records) + " invalid analysis cache record(s)";
}

std::optional<engine::AnalysisResult> FileAnalysisCache::get(const AnalysisCacheKey& key) {
    std::lock_guard lock(mutex_);
    auto found = entries_.find(key.stable_string());
    return found == entries_.end() ? std::nullopt : std::optional(found->second);
}

bool FileAnalysisCache::put(const AnalysisCacheKey& key, const engine::AnalysisResult& result, std::string* error) {
    if (result.status != engine::AnalysisStatus::Completed) {
        if (error) *error = "only completed engine results can be cached";
        return false;
    }
    const std::string stable_key = key.stable_string();
    std::lock_guard lock(mutex_);
    if (!path_.parent_path().empty()) {
        std::error_code directory_error;
        std::filesystem::create_directories(path_.parent_path(), directory_error);
        if (directory_error) {
            if (error) *error = "unable to create analysis cache directory: " + directory_error.message();
            return false;
        }
    }
    std::ofstream output(path_, std::ios::app);
    if (!output || !(output << serialize(stable_key, result) << '\n') || !output.flush()) {
        if (error) *error = "unable to persist analysis cache: " + path_.string();
        return false;
    }
    entries_[stable_key] = result;
    return true;
}

std::size_t FileAnalysisCache::size() const { std::lock_guard lock(mutex_); return entries_.size(); }

} // namespace chess_coach::analysis
