#include "chess_coach/game.h"

#include <cctype>
#include <sstream>

namespace chess_coach {
namespace {

std::string escaped_tag(std::string_view value) {
    std::string result;
    for (char character : value) {
        if (character == '\\' || character == '"') result += '\\';
        result += character;
    }
    return result;
}

std::optional<std::pair<std::string, std::string>> parse_tag(std::string_view line) {
    if (line.size() < 5 || line.front() != '[' || line.back() != ']') return std::nullopt;
    const std::size_t space = line.find(' ');
    const std::size_t first_quote = line.find('"', space);
    const std::size_t last_quote = line.rfind('"');
    if (space == std::string_view::npos || first_quote == std::string_view::npos || last_quote <= first_quote) return std::nullopt;
    std::string key(line.substr(1, space - 1));
    std::string value;
    bool escaped = false;
    for (char character : line.substr(first_quote + 1, last_quote - first_quote - 1)) {
        if (escaped) {
            value += character;
            escaped = false;
        } else if (character == '\\') escaped = true;
        else value += character;
    }
    return std::pair{key, value};
}

std::string clean_movetext(std::string_view input) {
    std::string result;
    int variation_depth = 0;
    bool brace_comment = false;
    bool line_comment = false;
    bool nag = false;
    for (char character : input) {
        if (line_comment) {
            if (character == '\n') line_comment = false;
            continue;
        }
        if (brace_comment) {
            if (character == '}') brace_comment = false;
            continue;
        }
        if (character == ';') { line_comment = true; continue; }
        if (character == '{') { brace_comment = true; continue; }
        if (character == '(') { ++variation_depth; continue; }
        if (character == ')' && variation_depth > 0) { --variation_depth; continue; }
        if (variation_depth > 0) continue;
        if (character == '$') { nag = true; continue; }
        if (nag) {
            if (std::isdigit(static_cast<unsigned char>(character))) continue;
            nag = false;
        }
        result += character;
    }
    return result;
}

std::string move_token_without_number(std::string token) {
    std::size_t index = 0;
    while (index < token.size() && std::isdigit(static_cast<unsigned char>(token[index]))) ++index;
    if (index < token.size() && token[index] == '.') {
        while (index < token.size() && token[index] == '.') ++index;
        token.erase(0, index);
    }
    return token;
}

bool is_result(std::string_view token) {
    return token == "1-0" || token == "0-1" || token == "1/2-1/2" || token == "*";
}

void set_metadata_value(GameMetadata& metadata, const std::string& key, const std::string& value) {
    if (key == "Event") metadata.event = value;
    else if (key == "Site") metadata.site = value;
    else if (key == "Date") metadata.date = value;
    else if (key == "Round") metadata.round = value;
    else if (key == "White") metadata.white = value;
    else if (key == "Black") metadata.black = value;
    else if (key == "Result") metadata.result = value;
    else metadata.extra[key] = value;
}

} // namespace

Game::Game(Position initial) : initial_(std::move(initial)), positions_{initial_} {}

bool Game::play(const Move& move, std::optional<long long> clock_ms, std::string* error) {
    Position next = current_position();
    const std::string san = next.san_for(move);
    if (san.empty() || !next.apply(move, error)) {
        if (error && error->empty()) *error = "illegal game move";
        return false;
    }
    moves_.push_back({move, san, clock_ms});
    positions_.push_back(std::move(next));
    const GameStatus game_status = current_position().status();
    if (game_status == GameStatus::Checkmate) {
        metadata_.result = current_position().side_to_move() == Color::White ? "0-1" : "1-0";
    } else if (game_status != GameStatus::Ongoing) {
        metadata_.result = "1/2-1/2";
    }
    return true;
}

bool Game::play_san(std::string_view san, std::optional<long long> clock_ms, std::string* error) {
    auto move = current_position().move_from_san(san);
    if (!move) {
        if (error) *error = "invalid or ambiguous SAN: " + std::string(san);
        return false;
    }
    return play(*move, clock_ms, error);
}

std::string Game::to_pgn() const {
    std::ostringstream output;
    auto tag = [&](std::string_view key, std::string_view value) {
        output << '[' << key << " \"" << escaped_tag(value) << "\"]\n";
    };
    tag("Event", metadata_.event);
    tag("Site", metadata_.site);
    tag("Date", metadata_.date);
    tag("Round", metadata_.round);
    tag("White", metadata_.white);
    tag("Black", metadata_.black);
    tag("Result", metadata_.result);
    if (initial_.to_fen() != Position::initial().to_fen()) {
        tag("SetUp", "1");
        tag("FEN", initial_.to_fen());
    }
    for (const auto& [key, value] : metadata_.extra) {
        if (key != "SetUp" && key != "FEN") tag(key, value);
    }
    output << '\n';
    for (std::size_t index = 0; index < moves_.size(); ++index) {
        const Position& before = positions_[index];
        if (before.side_to_move() == Color::White) output << before.fullmove_number() << ". ";
        else if (index == 0) output << before.fullmove_number() << "... ";
        output << moves_[index].san << ' ';
    }
    output << metadata_.result;
    return output.str();
}

std::optional<Game> Game::from_pgn(std::string_view pgn, std::string* error) {
    GameMetadata metadata;
    std::istringstream lines{std::string(pgn)};
    std::string line;
    std::string movetext;
    bool in_movetext = false;
    while (std::getline(lines, line)) {
        if (!in_movetext && !line.empty() && line.front() == '[') {
            auto parsed = parse_tag(line);
            if (!parsed) {
                if (error) *error = "invalid PGN tag: " + line;
                return std::nullopt;
            }
            set_metadata_value(metadata, parsed->first, parsed->second);
        } else {
            in_movetext = true;
            movetext += line;
            movetext += '\n';
        }
    }

    Position initial = Position::initial();
    auto fen = metadata.extra.find("FEN");
    if (fen != metadata.extra.end()) {
        auto parsed = Position::from_fen(fen->second, error);
        if (!parsed) return std::nullopt;
        initial = *parsed;
    }
    Game game(initial);
    game.metadata_ = metadata;
    const std::string cleaned = clean_movetext(movetext);
    std::istringstream tokens(cleaned);
    std::string token;
    while (tokens >> token) {
        token = move_token_without_number(std::move(token));
        if (token.empty()) continue;
        if (is_result(token)) {
            game.metadata_.result = token;
            break;
        }
        if (!game.play_san(token, std::nullopt, error)) return std::nullopt;
    }
    return game;
}

} // namespace chess_coach
