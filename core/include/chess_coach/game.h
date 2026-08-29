#pragma once

#include "chess_coach/chess_core.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace chess_coach {

struct GameMove {
    Move move;
    std::string san;
    std::optional<long long> clock_ms;
};

struct GameMetadata {
    std::string event{"?"};
    std::string site{"?"};
    std::string date{"????.??.??"};
    std::string round{"?"};
    std::string white{"?"};
    std::string black{"?"};
    std::string result{"*"};
    std::map<std::string, std::string> extra;
};

class Game {
public:
    explicit Game(Position initial = Position::initial());

    const Position& initial_position() const { return initial_; }
    const Position& current_position() const { return positions_.back(); }
    const std::vector<GameMove>& moves() const { return moves_; }
    const std::vector<Position>& positions() const { return positions_; }
    const GameMetadata& metadata() const { return metadata_; }
    GameMetadata& metadata() { return metadata_; }

    bool play(const Move& move, std::optional<long long> clock_ms = std::nullopt,
              std::string* error = nullptr);
    bool play_san(std::string_view san, std::optional<long long> clock_ms = std::nullopt,
                  std::string* error = nullptr);
    std::string to_pgn() const;
    static std::optional<Game> from_pgn(std::string_view pgn, std::string* error = nullptr);

private:
    Position initial_;
    std::vector<GameMove> moves_;
    std::vector<Position> positions_;
    GameMetadata metadata_;
};

} // namespace chess_coach
