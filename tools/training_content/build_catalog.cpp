// Builds a canonical TC1 training catalog from a human-readable authoring file
// and checks every exercise against ChessCore before writing anything.
//
//   training_content_build <authoring.txt> <output.tc1>
//   training_content_build --check <authoring.txt> <existing.tc1>
//
// Each exercise is a block that starts with "[exercise]" and holds "key: value"
// lines (see content/training/foundation-core.authoring.txt). The checker
// runs a material-and-mate search over every legal first move. An exercise is
// rejected when its solution is not the best move found, or when a move that is
// not listed as acceptable scores as well as the solution. Positional exercises,
// where a material search cannot separate the good moves, set "positional: yes".
// Then only legality and "the solution does not lose material" are enforced, and
// the author is responsible for the acceptable list. "tolerance: N" lets moves
// within N centipawns of the best count as equal.

#include "chess_coach/chess_core.h"
#include "chess_coach/player/skill.h"
#include "chess_coach/training/training_content.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace {

using chess_coach::Color;
using chess_coach::GameStatus;
using chess_coach::PieceType;
using chess_coach::Position;
namespace training = chess_coach::training;

constexpr int kMate = 100000;

int piece_value(PieceType type) {
    switch(type) {
    case PieceType::Pawn: return 100;
    case PieceType::Knight: return 320;
    case PieceType::Bishop: return 330;
    case PieceType::Rook: return 500;
    case PieceType::Queen: return 900;
    default: return 0;
    }
}

int material(const Position& position, Color side) {
    int total = 0;
    for(int square = 0; square < 64; ++square) {
        const auto piece = position.at(square);
        total += (piece.color == side ? 1 : -1) * piece_value(piece.type);
    }
    return total;
}

// Captures and promotions only, so a line never stops in the middle of an exchange.
int quiesce(const Position& position, int alpha, int beta, int budget) {
    const int stand = material(position, position.side_to_move());
    if(stand >= beta || budget == 0) return stand;
    alpha = std::max(alpha, stand);
    for(const auto& move : position.legal_moves()) {
        if(position.at(move.to).type == PieceType::None && move.promotion == PieceType::None) continue;
        auto next = position;
        next.apply(move);
        const int score = -quiesce(next, -beta, -alpha, budget - 1);
        if(score >= beta) return score;
        alpha = std::max(alpha, score);
    }
    return alpha;
}

// Negamax from the side to move's point of view; mates found sooner score higher.
int negamax(const Position& position, int depth, int ply, int alpha, int beta) {
    const auto status = position.status();
    if(status == GameStatus::Checkmate) return -kMate + ply;
    if(status != GameStatus::Ongoing) return 0;
    if(depth == 0) return quiesce(position, alpha, beta, 8);
    int best = -kMate * 2;
    for(const auto& move : position.legal_moves()) {
        auto next = position;
        next.apply(move);
        const int score = -negamax(next, depth - 1, ply + 1, -beta, -alpha);
        best = std::max(best, score);
        alpha = std::max(alpha, score);
        if(alpha >= beta) break;
    }
    return best;
}

std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t\r");
    if(first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \t\r");
    return value.substr(first, last - first + 1);
}

std::vector<std::string> words(const std::string& value) {
    std::istringstream input(value);
    std::vector<std::string> result;
    for(std::string word; input >> word;) result.push_back(word);
    return result;
}

struct Authored {
    int line{};
    std::map<std::string, std::string> fields;
    std::vector<std::string> hints;
};

std::optional<std::vector<Authored>> read_authoring(const std::string& path) {
    std::ifstream input(path);
    if(!input) { std::cerr << "cannot open " << path << "\n"; return std::nullopt; }
    std::vector<Authored> result;
    std::string line;
    for(int number = 1; std::getline(input, line); ++number) {
        const auto text = trim(line);
        if(text.empty() || text.front() == '#') continue;
        if(text == "[exercise]") { result.push_back({number, {}, {}}); continue; }
        const auto colon = text.find(':');
        if(result.empty() || colon == std::string::npos) {
            std::cerr << path << ":" << number << ": expected [exercise] or key: value\n";
            return std::nullopt;
        }
        const auto key = trim(text.substr(0, colon));
        const auto value = trim(text.substr(colon + 1));
        if(key == "hint") result.back().hints.push_back(value);
        else if(!result.back().fields.emplace(key, value).second) {
            std::cerr << path << ":" << number << ": duplicate key " << key << "\n";
            return std::nullopt;
        }
    }
    return result;
}

template <typename T>
std::optional<T> lookup(const std::map<std::string, T>& table, const std::string& key) {
    const auto found = table.find(key);
    if(found == table.end()) return std::nullopt;
    return found->second;
}

std::optional<training::TrainingContent> build(const Authored& item, std::ostream& report) {
    auto fail = [&](const std::string& message) -> std::optional<training::TrainingContent> {
        std::cerr << "exercise at line " << item.line << ": " << message << "\n";
        return std::nullopt;
    };
    auto field = [&](const std::string& key) { return lookup(item.fields, key).value_or(""); };
    for(const char* required : {"id", "set", "version", "fen", "skill", "task", "difficulty",
                                "solution", "accept", "instruction", "why", "explanation"})
        if(field(required).empty()) return fail(std::string("missing ") + required);
    if(item.hints.empty() || item.hints.size() > 5) return fail("give 1 to 5 hints");

    static const std::map<std::string, training::TrainingTaskType> tasks{
        {"find-best-move", training::TrainingTaskType::FindBestMove},
        {"find-winning-capture", training::TrainingTaskType::FindWinningCapture},
        {"identify-threat", training::TrainingTaskType::IdentifyThreat},
        {"find-defensive-move", training::TrainingTaskType::FindDefensiveMove},
        {"calculate-sequence", training::TrainingTaskType::CalculateSequence}};
    static const std::map<std::string, training::TrainingDifficulty> difficulties{
        {"foundation", training::TrainingDifficulty::Foundation},
        {"developing", training::TrainingDifficulty::Developing},
        {"intermediate", training::TrainingDifficulty::Intermediate},
        {"advanced", training::TrainingDifficulty::Advanced},
        {"expert", training::TrainingDifficulty::Expert}};

    training::TrainingContent content;
    content.fen = field("fen");
    const auto skill = chess_coach::player::skill_id_from_key(field("skill"));
    const auto task = lookup(tasks, field("task"));
    const auto difficulty = lookup(difficulties, field("difficulty"));
    if(!skill) return fail("unknown skill " + field("skill"));
    if(!task) return fail("unknown task " + field("task"));
    if(!difficulty) return fail("unknown difficulty " + field("difficulty"));
    content.skill = *skill;
    content.task_type = *task;
    content.difficulty = *difficulty;
    content.solution_moves = words(field("solution"));
    content.explanation_reference = "concept://" + field("skill");
    content.source = {training::TrainingContentSourceKind::Bundled, field("set"), field("version")};
    content.metadata = {{"author-id", field("id")}, {"set", field("set")},
                        {"instruction", field("instruction")}, {"why", field("why")},
                        {"explanation", field("explanation")}};
    for(std::size_t index = 0; index < item.hints.size(); ++index)
        content.metadata["hint." + std::to_string(index + 1)] = item.hints[index];

    auto position = Position::from_fen(content.fen);
    if(!position) return fail("illegal FEN");
    const int depth = std::stoi(lookup(item.fields, std::string("verify-depth")).value_or("4"));
    const bool positional = field("positional") == "yes";
    // Allowed gap, in centipawns, between the best move and an acceptable move.
    // Keeps bishop-for-knight trades (330 vs 320) from separating equal moves.
    const int tolerance = std::stoi(lookup(item.fields, std::string("tolerance")).value_or("0"));

    // Score every legal first move from the solver's point of view.
    std::vector<std::pair<std::string, int>> scored;
    for(const auto& move : position->legal_moves()) {
        auto next = *position;
        next.apply(move);
        scored.emplace_back(position->move_to_uci(move), -negamax(next, depth - 1, 1, -kMate * 2, kMate * 2));
    }
    std::sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    const auto& first = content.solution_moves.empty() ? std::string{} : content.solution_moves.front();
    const auto solution = std::find_if(scored.begin(), scored.end(), [&](const auto& entry) { return entry.first == first; });
    if(solution == scored.end()) return fail("solution's first move is not legal");
    const int best = scored.front().second;
    const int baseline = material(*position, position->side_to_move());

    if(field("accept") == "auto") {
        for(const auto& [uci, score] : scored)
            if(score >= best - tolerance) content.acceptable_moves.push_back(uci);
    } else {
        content.acceptable_moves = words(field("accept"));
    }
    std::sort(content.acceptable_moves.begin(), content.acceptable_moves.end());

    report << field("id") << "  depth " << depth << (positional ? "  positional" : "") << "\n";
    for(std::size_t index = 0; index < std::min<std::size_t>(scored.size(), 6); ++index)
        report << "    " << scored[index].first << " " << scored[index].second << "\n";
    report << "    accept: ";
    for(const auto& uci : content.acceptable_moves) report << uci << " ";
    report << "\n";

    if(positional) {
        if(solution->second < baseline - 50) return fail("positional solution loses material");
    } else {
        if(solution->second < best - tolerance) return fail("solution is not the best move found by the search");
        for(const auto& [uci, score] : scored)
            if(score >= solution->second &&
               !std::binary_search(content.acceptable_moves.begin(), content.acceptable_moves.end(), uci))
                return fail(uci + " scores as well as the solution but is not acceptable");
        for(const auto& uci : content.acceptable_moves) {
            const auto entry = std::find_if(scored.begin(), scored.end(), [&](const auto& e) { return e.first == uci; });
            if(entry == scored.end()) return fail(uci + " is not legal");
            if(entry->second < best - tolerance) return fail(uci + " is acceptable but scores below the best move");
        }
    }

    if(content.task_type == training::TrainingTaskType::CalculateSequence) {
        if(content.solution_moves.size() < 3 || content.solution_moves.size() % 2 == 0)
            return fail("a sequence needs solver, reply, solver moves and must end on the solver's move");
        auto line = *position;
        for(std::size_t index = 0; index < content.solution_moves.size(); ++index) {
            auto move = Position::move_from_uci(content.solution_moves[index]);
            if(!move || !line.apply(*move)) return fail("sequence move " + content.solution_moves[index] + " is illegal");
            // Each scripted reply must be the defender's best try, so the line
            // the app plays automatically is not a straw man.
            if(index % 2 == 0 && index + 1 < content.solution_moves.size()) {
                int reply_best = -kMate * 2;
                std::string reply_best_uci;
                int scripted = -kMate * 2;
                for(const auto& reply : line.legal_moves()) {
                    auto next = line;
                    next.apply(reply);
                    const int remaining = std::max(1, depth - static_cast<int>(index) - 2);
                    const int score = -negamax(next, remaining, 1, -kMate * 2, kMate * 2);
                    if(score > reply_best) { reply_best = score; reply_best_uci = line.move_to_uci(reply); }
                    if(line.move_to_uci(reply) == content.solution_moves[index + 1]) scripted = score;
                }
                if(scripted < reply_best)
                    return fail("scripted reply " + content.solution_moves[index + 1] +
                                " is weaker than " + reply_best_uci);
            }
        }
    }

    content.content_id = training::stable_training_content_id(content);
    std::string error;
    if(!training::validate_training_content(content, &error)) return fail(error);
    return content;
}

} // namespace

int main(int argc, char** argv) {
    const bool check = argc == 4 && std::string(argv[1]) == "--check";
    if(!(argc == 3 || check)) {
        std::cerr << "usage: training_content_build <authoring.txt> <output.tc1>\n"
                     "       training_content_build --check <authoring.txt> <existing.tc1>\n";
        return 2;
    }
    const std::string source = argv[check ? 2 : 1];
    const std::string target = argv[check ? 3 : 2];
    const auto authored = read_authoring(source);
    if(!authored) return 1;
    std::ostringstream catalog;
    std::map<std::string, int> ids;
    for(const auto& item : *authored) {
        const auto content = build(item, std::cout);
        if(!content) return 1;
        if(++ids[content->content_id] > 1) {
            std::cerr << "duplicate exercise " << content->content_id << "\n";
            return 1;
        }
        catalog << training::serialize(*content) << "\n";
    }
    if(check) {
        std::ifstream existing(target);
        std::stringstream current;
        current << existing.rdbuf();
        if(current.str() != catalog.str()) {
            std::cerr << target << " is out of date; rebuild it from " << source << "\n";
            return 1;
        }
        std::cout << "catalog matches authoring source (" << authored->size() << " exercises)\n";
        return 0;
    }
    std::ofstream output(target, std::ios::trunc);
    output << catalog.str();
    std::cout << "wrote " << authored->size() << " exercises to " << target << "\n";
    return output ? 0 : 1;
}
