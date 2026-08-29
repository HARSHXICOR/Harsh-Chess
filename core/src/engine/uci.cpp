#include "chess_coach/engine/uci.h"

#include <charconv>
#include <chrono>
#include <sstream>

namespace chess_coach::engine {
namespace {

template <typename T>
std::optional<T> number(std::string_view value) {
    T result{};
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size()) return std::nullopt;
    return result;
}

std::vector<std::string> words(std::string_view line) {
    std::istringstream stream{std::string(line)};
    std::vector<std::string> result;
    std::string word;
    while (stream >> word) result.push_back(std::move(word));
    return result;
}

bool wait_for(ProcessTransport& transport, std::string_view expected,
              std::chrono::milliseconds maximum, std::string* error,
              const std::function<void(std::string_view)>& observe = {}) {
    const auto deadline = std::chrono::steady_clock::now() + maximum;
    while (std::chrono::steady_clock::now() < deadline) {
        std::string read_error;
        auto line = transport.read_line(std::chrono::milliseconds(50), &read_error);
        if (!read_error.empty()) {
            if (error) *error = read_error;
            return false;
        }
        if (!line) continue;
        if (observe) observe(*line);
        if (*line == expected) return true;
    }
    if (error) *error = "UCI timeout waiting for " + std::string(expected);
    return false;
}

AnalysisResult base_result(RequestId request_id, const Position& position, const EngineInfo& engine) {
    AnalysisResult result;
    result.request_id = request_id;
    result.engine = engine;
    result.position_fen = position.to_fen();
    return result;
}

bool legal_uci_sequence(Position position, const std::vector<std::string>& moves) {
    for (const std::string& uci : moves) {
        auto move = Position::move_from_uci(uci);
        if (!move || !position.apply(*move)) return false;
    }
    return true;
}

} // namespace

std::optional<UciInfo> parse_uci_info(std::string_view line) {
    auto tokens = words(line);
    if (tokens.empty() || tokens[0] != "info") return std::nullopt;
    UciInfo info;
    for (std::size_t index = 1; index < tokens.size(); ++index) {
        const std::string& token = tokens[index];
        auto next_int = [&]() -> std::optional<long long> {
            if (index + 1 >= tokens.size()) return std::nullopt;
            return number<long long>(tokens[++index]);
        };
        if (token == "depth") { if (auto value = next_int()) info.depth = static_cast<int>(*value); }
        else if (token == "seldepth") { if (auto value = next_int()) info.selective_depth = static_cast<int>(*value); }
        else if (token == "multipv") { if (auto value = next_int()) info.multi_pv = static_cast<int>(*value); }
        else if (token == "nodes") { if (auto value = next_int()) info.nodes = static_cast<std::uint64_t>(*value); }
        else if (token == "nps") { if (auto value = next_int()) info.nps = static_cast<std::uint64_t>(*value); }
        else if (token == "time") { if (auto value = next_int()) info.elapsed_ms = static_cast<int>(*value); }
        else if (token == "score" && index + 2 < tokens.size()) {
            const std::string type = tokens[++index];
            auto value = number<int>(tokens[++index]);
            if (value && (type == "cp" || type == "mate")) {
                EngineScore score{type == "cp" ? ScoreType::Centipawns : ScoreType::Mate, *value, ScoreBound::Exact};
                if (index + 1 < tokens.size() && tokens[index + 1] == "lowerbound") { score.bound = ScoreBound::Lower; ++index; }
                else if (index + 1 < tokens.size() && tokens[index + 1] == "upperbound") { score.bound = ScoreBound::Upper; ++index; }
                info.score = score;
            }
        } else if (token == "pv") {
            info.principal_variation.assign(tokens.begin() + static_cast<std::ptrdiff_t>(index + 1), tokens.end());
            break;
        }
    }
    if (!info.depth && !info.score && info.principal_variation.empty()) return std::nullopt;
    return info;
}

std::optional<UciBestMove> parse_uci_bestmove(std::string_view line) {
    auto tokens = words(line);
    if (tokens.size() < 2 || tokens[0] != "bestmove") return std::nullopt;
    UciBestMove result{tokens[1], {}};
    if (tokens.size() >= 4 && tokens[2] == "ponder") result.ponder = tokens[3];
    return result;
}

std::string build_uci_go_command(const AnalysisLimits& limits) {
    std::ostringstream command;
    command << "go";
    if (limits.depth) command << " depth " << *limits.depth;
    else if (limits.nodes) command << " nodes " << *limits.nodes;
    else if (limits.move_time_ms) command << " movetime " << *limits.move_time_ms;
    return command.str();
}

UciClient::UciClient(std::unique_ptr<ProcessTransport> transport) : transport_(std::move(transport)) {}
UciClient::~UciClient() { close(); }

bool UciClient::initialize(const std::map<std::string, std::string>& options, std::string* error) {
    if (initialized_) return true;
    if (!transport_ || !transport_->start(error) || !transport_->write_line("uci", error)) return false;
    auto observe = [&](std::string_view line) {
        if (line.starts_with("id name ")) info_.name = std::string(line.substr(8));
        else if (line.starts_with("id author ")) info_.author = std::string(line.substr(10));
    };
    if (!wait_for(*transport_, "uciok", std::chrono::seconds(5), error, observe)) return false;
    for (const auto& [name, value] : options) {
        if (!transport_->write_line("setoption name " + name + " value " + value, error)) return false;
    }
    if (!transport_->write_line("isready", error) ||
        !wait_for(*transport_, "readyok", std::chrono::seconds(5), error)) return false;
    initialized_ = true;
    return true;
}

AnalysisResult UciClient::analyze(RequestId request_id, const Position& position,
                                  const AnalysisLimits& limits, const std::atomic_bool& cancelled,
                                  const std::function<void(const AnalysisResult&)>& progress) {
    AnalysisResult result = base_result(request_id, position, info_);
    std::string validation_error;
    if (!initialized_ || !valid(limits, &validation_error)) {
        result.status = AnalysisStatus::Failed;
        result.error = initialized_ ? validation_error : "UCI client is not initialized";
        return result;
    }
    std::string error;
    if (!transport_->write_line("setoption name MultiPV value " + std::to_string(limits.multi_pv), &error) ||
        !transport_->write_line("position fen " + position.to_fen(), &error) ||
        !transport_->write_line(build_uci_go_command(limits), &error)) {
        result.status = AnalysisStatus::Failed;
        result.error = error;
        return result;
    }

    std::map<int, PrincipalVariation> variations;
    bool stop_sent = false;
    std::optional<std::chrono::steady_clock::time_point> stop_deadline;
    while (true) {
        if (cancelled.load() && !stop_sent) {
            if (!transport_->write_line("stop", &error)) {
                result.status = AnalysisStatus::Failed;
                result.error = error;
                return result;
            }
            stop_sent = true;
            stop_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        }
        if (stop_deadline && std::chrono::steady_clock::now() >= *stop_deadline) {
            result.status = AnalysisStatus::Cancelled;
            result.error = "engine did not acknowledge stop within two seconds";
            transport_->close();
            initialized_ = false;
            return result;
        }
        std::string read_error;
        auto line = transport_->read_line(std::chrono::milliseconds(25), &read_error);
        if (!read_error.empty()) {
            result.status = AnalysisStatus::Failed;
            result.error = read_error;
            return result;
        }
        if (!line) continue;
        if (auto info = parse_uci_info(*line)) {
            if (info->depth) result.depth = *info->depth;
            if (info->selective_depth) result.selective_depth = *info->selective_depth;
            if (info->nodes) result.nodes = *info->nodes;
            if (info->nps) result.nps = *info->nps;
            if (info->elapsed_ms) result.elapsed_ms = *info->elapsed_ms;
            if (info->score && !info->principal_variation.empty()) {
                if (!legal_uci_sequence(position, info->principal_variation)) {
                    result.status = AnalysisStatus::Failed;
                    result.error = "engine returned an illegal principal variation";
                    return result;
                }
                variations[info->multi_pv] = {info->multi_pv, *info->score, info->principal_variation};
                if (info->multi_pv == 1) {
                    result.score = info->score;
                    result.principal_variation = info->principal_variation;
                }
            }
            result.alternatives.clear();
            for (const auto& [rank, variation] : variations) {
                if (rank > 1) result.alternatives.push_back(variation);
            }
            result.status = AnalysisStatus::Progress;
            if (progress) progress(result);
        } else if (auto best = parse_uci_bestmove(*line)) {
            result.best_move = best->move == "(none)" ? "" : best->move;
            result.ponder_move = best->ponder;
            if (!result.best_move.empty()) {
                auto move = Position::move_from_uci(result.best_move);
                if (!move || position.san_for(*move).empty()) {
                    result.status = AnalysisStatus::Failed;
                    result.error = "engine returned an illegal best move";
                    return result;
                }
            }
            result.status = cancelled.load() ? AnalysisStatus::Cancelled : AnalysisStatus::Completed;
            return result;
        }
    }
}

void UciClient::close() {
    if (!transport_) return;
    if (transport_->running()) {
        std::string ignored;
        transport_->write_line("quit", &ignored);
    }
    transport_->close();
    initialized_ = false;
}

} // namespace chess_coach::engine
