#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach {

enum class Color { White, Black };
enum class PieceType { None, Pawn, Knight, Bishop, Rook, Queen, King };
struct Piece { PieceType type{PieceType::None}; Color color{Color::White}; bool operator==(const Piece&) const = default; };
struct Move { int from{-1}; int to{-1}; PieceType promotion{PieceType::None}; bool operator==(const Move&) const = default; };
enum class GameStatus {
    Ongoing,
    Checkmate,
    Stalemate,
    DrawFiftyMove,
    DrawThreefoldRepetition,
    DrawInsufficientMaterial
};

class Position {
public:
    static std::optional<Position> from_fen(const std::string& fen, std::string* error = nullptr);
    static Position initial();
    std::string to_fen() const;
    // Canonical board/turn/castling/legal-en-passant identity; excludes move counters.
    std::string position_key() const { return repetition_key(); }
    Color side_to_move() const { return side_; }
    int halfmove_clock() const { return halfmove_; }
    int fullmove_number() const { return fullmove_; }
    Piece at(int square) const { return board_.at(square); }
    std::vector<Move> legal_moves() const;
    bool apply(const Move& move, std::string* error = nullptr);
    bool is_in_check(Color side) const;
    bool is_attacked(int square, Color by) const;
    GameStatus status() const;
    bool is_insufficient_material() const;
    std::uint64_t perft(int depth) const;
    std::string san_for(const Move& move) const;
    std::optional<Move> move_from_san(std::string_view san) const;
    std::string move_to_uci(const Move& move) const;
    static std::optional<Move> move_from_uci(const std::string& uci);
    static int square_from_name(const std::string& name);
    static std::string square_name(int square);

private:
    std::array<Piece, 64> board_{};
    Color side_{Color::White};
    unsigned castling_{0}; // KQkq bits 1,2,4,8
    int ep_square_{-1};
    int halfmove_{0};
    int fullmove_{1};
    std::vector<std::string> repetition_keys_;
    std::vector<Move> pseudo_moves() const;
    bool attacked(int square, Color by) const;
    bool apply_unchecked(const Move& move);
    std::string repetition_key() const;
};

struct PositionSummary {
    int white_material{};
    int black_material{};
    int white_development{};
    int black_development{};
    int white_king_safety{};
    int black_king_safety{};
    int white_hanging_pieces{};
    int black_hanging_pieces{};
    std::vector<std::string> pawn_structure;
};

PositionSummary analyze_position(const Position& position);

} // namespace chess_coach
