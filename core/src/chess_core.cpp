#include "chess_coach/chess_core.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace chess_coach {
namespace {

constexpr unsigned WhiteKingSide = 1;
constexpr unsigned WhiteQueenSide = 2;
constexpr unsigned BlackKingSide = 4;
constexpr unsigned BlackQueenSide = 8;

bool valid_square(int square) { return square >= 0 && square < 64; }
int file_of(int square) { return square % 8; }
int rank_of(int square) { return square / 8; }
Color opposite(Color color) { return color == Color::White ? Color::Black : Color::White; }

char piece_character(Piece piece) {
    if (piece.type == PieceType::None) return '1';
    char value = " PNBRQK"[static_cast<int>(piece.type)];
    return piece.color == Color::White ? value : static_cast<char>(std::tolower(value));
}

char san_piece_character(PieceType type) { return " PNBRQK"[static_cast<int>(type)]; }

PieceType piece_type_from(char value) {
    switch (std::tolower(static_cast<unsigned char>(value))) {
        case 'p': return PieceType::Pawn;
        case 'n': return PieceType::Knight;
        case 'b': return PieceType::Bishop;
        case 'r': return PieceType::Rook;
        case 'q': return PieceType::Queen;
        case 'k': return PieceType::King;
        default: return PieceType::None;
    }
}

int material_value(PieceType type) {
    switch (type) {
        case PieceType::Pawn: return 1;
        case PieceType::Knight:
        case PieceType::Bishop: return 3;
        case PieceType::Rook: return 5;
        case PieceType::Queen: return 9;
        default: return 0;
    }
}

std::string normalized_san(std::string_view san) {
    std::string result;
    for (char value : san) {
        if (value == '0') value = 'O';
        if (value != '+' && value != '#' && value != '!' && value != '?') result += value;
    }
    if (result.ends_with("e.p.")) result.resize(result.size() - 4);
    while (!result.empty() && std::isspace(static_cast<unsigned char>(result.back()))) result.pop_back();
    return result;
}

} // namespace

int Position::square_from_name(const std::string& name) {
    if (name.size() != 2 || name[0] < 'a' || name[0] > 'h' || name[1] < '1' || name[1] > '8') return -1;
    return (name[0] - 'a') + 8 * (name[1] - '1');
}

std::string Position::square_name(int square) {
    if (!valid_square(square)) return "-";
    return {static_cast<char>('a' + file_of(square)), static_cast<char>('1' + rank_of(square))};
}

Position Position::initial() {
    return *from_fen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

std::optional<Position> Position::from_fen(const std::string& fen, std::string* error) {
    std::istringstream input(fen);
    std::string placement, side, castling, en_passant, trailing;
    int halfmove = 0, fullmove = 1;
    if (!(input >> placement >> side >> castling >> en_passant >> halfmove >> fullmove) || (input >> trailing)) {
        if (error) *error = "FEN requires exactly six fields";
        return std::nullopt;
    }
    if (halfmove < 0 || fullmove < 1) {
        if (error) *error = "invalid FEN move counters";
        return std::nullopt;
    }

    Position position;
    int rank = 7, file = 0, white_kings = 0, black_kings = 0;
    for (char value : placement) {
        if (value == '/') {
            if (file != 8 || rank == 0) {
                if (error) *error = "invalid FEN board rows";
                return std::nullopt;
            }
            --rank;
            file = 0;
            continue;
        }
        if (value >= '1' && value <= '8') {
            file += value - '0';
        } else {
            PieceType type = piece_type_from(value);
            if (type == PieceType::None || file >= 8) {
                if (error) *error = "invalid FEN piece placement";
                return std::nullopt;
            }
            Color color = std::isupper(static_cast<unsigned char>(value)) ? Color::White : Color::Black;
            position.board_[rank * 8 + file++] = {type, color};
            if (type == PieceType::King) color == Color::White ? ++white_kings : ++black_kings;
        }
        if (file > 8) {
            if (error) *error = "invalid FEN board width";
            return std::nullopt;
        }
    }
    if (rank != 0 || file != 8 || white_kings != 1 || black_kings != 1) {
        if (error) *error = "FEN must contain eight ranks and exactly one king per side";
        return std::nullopt;
    }
    if (side != "w" && side != "b") {
        if (error) *error = "invalid FEN active color";
        return std::nullopt;
    }
    position.side_ = side == "w" ? Color::White : Color::Black;

    if (castling != "-") {
        for (char value : castling) {
            unsigned right = 0;
            if (value == 'K') right = WhiteKingSide;
            else if (value == 'Q') right = WhiteQueenSide;
            else if (value == 'k') right = BlackKingSide;
            else if (value == 'q') right = BlackQueenSide;
            else {
                if (error) *error = "invalid FEN castling field";
                return std::nullopt;
            }
            if (position.castling_ & right) {
                if (error) *error = "duplicate FEN castling right";
                return std::nullopt;
            }
            position.castling_ |= right;
        }
    }
    position.ep_square_ = en_passant == "-" ? -1 : square_from_name(en_passant);
    if (en_passant != "-" &&
        (position.ep_square_ < 0 || (rank_of(position.ep_square_) != 2 && rank_of(position.ep_square_) != 5))) {
        if (error) *error = "invalid FEN en passant square";
        return std::nullopt;
    }
    position.halfmove_ = halfmove;
    position.fullmove_ = fullmove;
    position.repetition_keys_.push_back(position.repetition_key());
    return position;
}

std::string Position::to_fen() const {
    std::ostringstream output;
    for (int rank = 7; rank >= 0; --rank) {
        int blanks = 0;
        for (int file = 0; file < 8; ++file) {
            char value = piece_character(board_[rank * 8 + file]);
            if (value == '1') ++blanks;
            else {
                if (blanks > 0) output << blanks;
                blanks = 0;
                output << value;
            }
        }
        if (blanks > 0) output << blanks;
        if (rank > 0) output << '/';
    }
    output << (side_ == Color::White ? " w " : " b ");
    std::string rights;
    if (castling_ & WhiteKingSide) rights += 'K';
    if (castling_ & WhiteQueenSide) rights += 'Q';
    if (castling_ & BlackKingSide) rights += 'k';
    if (castling_ & BlackQueenSide) rights += 'q';
    output << (rights.empty() ? "-" : rights) << ' ' << square_name(ep_square_) << ' '
           << halfmove_ << ' ' << fullmove_;
    return output.str();
}

std::string Position::repetition_key() const {
    std::string fen = to_fen();
    const std::size_t last_space = fen.rfind(' ');
    const std::size_t previous_space = fen.rfind(' ', last_space - 1);
    std::string key = fen.substr(0, previous_space);
    if (ep_square_ < 0) return key;

    bool legal_en_passant_exists = false;
    const int direction = side_ == Color::White ? 8 : -8;
    const int captured_square = ep_square_ - direction;
    if (valid_square(captured_square) && board_[captured_square] == Piece{PieceType::Pawn, opposite(side_)}) {
        for (int file_delta : {-1, 1}) {
            const int from = ep_square_ - direction + file_delta;
            if (!valid_square(from) || std::abs(file_of(from) - file_of(ep_square_)) != 1 ||
                board_[from] != Piece{PieceType::Pawn, side_}) continue;
            Position candidate = *this;
            candidate.board_[ep_square_] = candidate.board_[from];
            candidate.board_[from] = {};
            candidate.board_[captured_square] = {};
            if (!candidate.is_in_check(side_)) {
                legal_en_passant_exists = true;
                break;
            }
        }
    }
    if (!legal_en_passant_exists) {
        const std::size_t ep_space = key.rfind(' ');
        key.replace(ep_space + 1, std::string::npos, "-");
    }
    return key;
}

bool Position::attacked(int square, Color by) const {
    const int pawn_source_delta = by == Color::White ? -8 : 8;
    for (int file_delta : {-1, 1}) {
        int source = square + pawn_source_delta + file_delta;
        if (valid_square(source) && std::abs(file_of(source) - file_of(square)) == 1 &&
            board_[source].type == PieceType::Pawn && board_[source].color == by) return true;
    }
    for (int delta : {17, 15, 10, 6, -6, -10, -15, -17}) {
        int source = square + delta;
        if (valid_square(source) &&
            std::max(std::abs(file_of(source) - file_of(square)), std::abs(rank_of(source) - rank_of(square))) == 2 &&
            board_[source].type == PieceType::Knight && board_[source].color == by) return true;
    }
    for (int rank_delta = -1; rank_delta <= 1; ++rank_delta) {
        for (int file_delta = -1; file_delta <= 1; ++file_delta) {
            if (rank_delta == 0 && file_delta == 0) continue;
            int source_rank = rank_of(square) + rank_delta;
            int source_file = file_of(square) + file_delta;
            if (source_rank < 0 || source_rank > 7 || source_file < 0 || source_file > 7) continue;
            Piece piece = board_[source_rank * 8 + source_file];
            if (piece.type == PieceType::King && piece.color == by) return true;
        }
    }
    auto ray_attacked = [&](int rank_delta, int file_delta, PieceType slider) {
        int current_rank = rank_of(square) + rank_delta;
        int current_file = file_of(square) + file_delta;
        while (current_rank >= 0 && current_rank <= 7 && current_file >= 0 && current_file <= 7) {
            Piece piece = board_[current_rank * 8 + current_file];
            if (piece.type != PieceType::None)
                return piece.color == by && (piece.type == slider || piece.type == PieceType::Queen);
            current_rank += rank_delta;
            current_file += file_delta;
        }
        return false;
    };
    for (auto [rd, fd] : std::initializer_list<std::pair<int, int>>{{1,0},{-1,0},{0,1},{0,-1}})
        if (ray_attacked(rd, fd, PieceType::Rook)) return true;
    for (auto [rd, fd] : std::initializer_list<std::pair<int, int>>{{1,1},{1,-1},{-1,1},{-1,-1}})
        if (ray_attacked(rd, fd, PieceType::Bishop)) return true;
    return false;
}

bool Position::is_attacked(int square, Color by) const { return attacked(square, by); }

bool Position::is_in_check(Color side) const {
    for (int square = 0; square < 64; ++square) {
        if (board_[square].type == PieceType::King && board_[square].color == side)
            return attacked(square, opposite(side));
    }
    return true;
}

std::vector<Move> Position::pseudo_moves() const {
    std::vector<Move> moves;
    auto add = [&](int from, int to, PieceType promotion = PieceType::None) {
        if (valid_square(to) && (board_[to].type == PieceType::None || board_[to].color != side_))
            moves.push_back({from, to, promotion});
    };
    for (int from = 0; from < 64; ++from) {
        Piece piece = board_[from];
        if (piece.type == PieceType::None || piece.color != side_) continue;
        const int from_file = file_of(from), from_rank = rank_of(from);

        if (piece.type == PieceType::Pawn) {
            const int direction = side_ == Color::White ? 8 : -8;
            const int start_rank = side_ == Color::White ? 1 : 6;
            const int promotion_rank = side_ == Color::White ? 7 : 0;
            const int one = from + direction;
            if (valid_square(one) && board_[one].type == PieceType::None) {
                if (rank_of(one) == promotion_rank) {
                    for (PieceType promotion : {PieceType::Queen, PieceType::Rook, PieceType::Bishop, PieceType::Knight}) add(from, one, promotion);
                } else add(from, one);
                const int two = from + 2 * direction;
                if (from_rank == start_rank && board_[two].type == PieceType::None) add(from, two);
            }
            for (int file_delta : {-1, 1}) {
                const int to = from + direction + file_delta;
                if (!valid_square(to) || std::abs(file_of(to) - from_file) != 1) continue;
                const bool capture = board_[to].type != PieceType::None && board_[to].color != side_;
                if (!capture && to != ep_square_) continue;
                if (rank_of(to) == promotion_rank) {
                    for (PieceType promotion : {PieceType::Queen, PieceType::Rook, PieceType::Bishop, PieceType::Knight}) add(from, to, promotion);
                } else add(from, to);
            }
            continue;
        }
        if (piece.type == PieceType::Knight) {
            for (int delta : {17, 15, 10, 6, -6, -10, -15, -17}) {
                const int to = from + delta;
                if (valid_square(to) &&
                    std::max(std::abs(file_of(to) - from_file), std::abs(rank_of(to) - from_rank)) == 2) add(from, to);
            }
            continue;
        }
        if (piece.type == PieceType::King) {
            for (int rd = -1; rd <= 1; ++rd) for (int fd = -1; fd <= 1; ++fd) {
                if (rd == 0 && fd == 0) continue;
                const int tr = from_rank + rd, tf = from_file + fd;
                if (tr >= 0 && tr <= 7 && tf >= 0 && tf <= 7) add(from, tr * 8 + tf);
            }
            const Color enemy = opposite(side_);
            if (side_ == Color::White && from == 4) {
                if ((castling_ & WhiteKingSide) && board_[7] == Piece{PieceType::Rook, Color::White} &&
                    board_[5].type == PieceType::None && board_[6].type == PieceType::None &&
                    !attacked(4, enemy) && !attacked(5, enemy) && !attacked(6, enemy)) moves.push_back({4, 6});
                if ((castling_ & WhiteQueenSide) && board_[0] == Piece{PieceType::Rook, Color::White} &&
                    board_[1].type == PieceType::None && board_[2].type == PieceType::None && board_[3].type == PieceType::None &&
                    !attacked(4, enemy) && !attacked(3, enemy) && !attacked(2, enemy)) moves.push_back({4, 2});
            } else if (side_ == Color::Black && from == 60) {
                if ((castling_ & BlackKingSide) && board_[63] == Piece{PieceType::Rook, Color::Black} &&
                    board_[61].type == PieceType::None && board_[62].type == PieceType::None &&
                    !attacked(60, enemy) && !attacked(61, enemy) && !attacked(62, enemy)) moves.push_back({60, 62});
                if ((castling_ & BlackQueenSide) && board_[56] == Piece{PieceType::Rook, Color::Black} &&
                    board_[57].type == PieceType::None && board_[58].type == PieceType::None && board_[59].type == PieceType::None &&
                    !attacked(60, enemy) && !attacked(59, enemy) && !attacked(58, enemy)) moves.push_back({60, 58});
            }
            continue;
        }
        std::vector<std::pair<int, int>> directions;
        if (piece.type == PieceType::Bishop || piece.type == PieceType::Queen)
            directions.insert(directions.end(), {{1,1},{1,-1},{-1,1},{-1,-1}});
        if (piece.type == PieceType::Rook || piece.type == PieceType::Queen)
            directions.insert(directions.end(), {{1,0},{-1,0},{0,1},{0,-1}});
        for (auto [rd, fd] : directions) {
            int tr = from_rank + rd, tf = from_file + fd;
            while (tr >= 0 && tr <= 7 && tf >= 0 && tf <= 7) {
                const int to = tr * 8 + tf;
                if (board_[to].type == PieceType::None) add(from, to);
                else {
                    if (board_[to].color != side_) add(from, to);
                    break;
                }
                tr += rd;
                tf += fd;
            }
        }
    }
    return moves;
}

bool Position::apply_unchecked(const Move& move) {
    if (!valid_square(move.from) || !valid_square(move.to)) return false;
    Piece moving = board_[move.from];
    if (moving.type == PieceType::None || moving.color != side_) return false;
    const bool en_passant = moving.type == PieceType::Pawn && move.to == ep_square_ && board_[move.to].type == PieceType::None;
    const bool capture = board_[move.to].type != PieceType::None || en_passant;
    board_[move.to] = moving;
    board_[move.from] = {};
    if (en_passant) board_[move.to + (moving.color == Color::White ? -8 : 8)] = {};
    if (moving.type == PieceType::King && std::abs(move.to - move.from) == 2) {
        const int rook_from = move.to > move.from ? move.from + 3 : move.from - 4;
        const int rook_to = move.to > move.from ? move.from + 1 : move.from - 1;
        board_[rook_to] = board_[rook_from];
        board_[rook_from] = {};
    }
    if (move.promotion != PieceType::None) board_[move.to].type = move.promotion;
    if (moving.type == PieceType::King) {
        if (moving.color == Color::White) castling_ &= ~(WhiteKingSide | WhiteQueenSide);
        else castling_ &= ~(BlackKingSide | BlackQueenSide);
    }
    if (move.from == 0 || move.to == 0) castling_ &= ~WhiteQueenSide;
    if (move.from == 7 || move.to == 7) castling_ &= ~WhiteKingSide;
    if (move.from == 56 || move.to == 56) castling_ &= ~BlackQueenSide;
    if (move.from == 63 || move.to == 63) castling_ &= ~BlackKingSide;
    ep_square_ = moving.type == PieceType::Pawn && std::abs(move.to - move.from) == 16 ? (move.from + move.to) / 2 : -1;
    halfmove_ = moving.type == PieceType::Pawn || capture ? 0 : halfmove_ + 1;
    if (side_ == Color::Black) ++fullmove_;
    side_ = opposite(side_);
    repetition_keys_.push_back(repetition_key());
    return true;
}

std::vector<Move> Position::legal_moves() const {
    std::vector<Move> result;
    for (const Move& move : pseudo_moves()) {
        Position next = *this;
        next.apply_unchecked(move);
        if (!next.is_in_check(side_)) result.push_back(move);
    }
    return result;
}

bool Position::apply(const Move& move, std::string* error) {
    const std::vector<Move> moves = legal_moves();
    if (std::find(moves.begin(), moves.end(), move) == moves.end()) {
        if (error) *error = "illegal move";
        return false;
    }
    return apply_unchecked(move);
}

bool Position::is_insufficient_material() const {
    std::vector<int> bishops;
    int knights = 0;
    for (int square = 0; square < 64; ++square) {
        Piece piece = board_[square];
        if (piece.type == PieceType::Pawn || piece.type == PieceType::Rook || piece.type == PieceType::Queen) return false;
        if (piece.type == PieceType::Knight) ++knights;
        if (piece.type == PieceType::Bishop) bishops.push_back(square);
    }
    if (bishops.empty()) return knights <= 1;
    if (knights > 0) return false;
    const int first_color = (file_of(bishops.front()) + rank_of(bishops.front())) % 2;
    return std::all_of(bishops.begin(), bishops.end(), [&](int square) {
        return (file_of(square) + rank_of(square)) % 2 == first_color;
    });
}

GameStatus Position::status() const {
    const std::vector<Move> moves = legal_moves();
    if (moves.empty()) return is_in_check(side_) ? GameStatus::Checkmate : GameStatus::Stalemate;
    if (halfmove_ >= 100) return GameStatus::DrawFiftyMove;
    if (std::count(repetition_keys_.begin(), repetition_keys_.end(), repetition_key()) >= 3) return GameStatus::DrawThreefoldRepetition;
    if (is_insufficient_material()) return GameStatus::DrawInsufficientMaterial;
    return GameStatus::Ongoing;
}

std::uint64_t Position::perft(int depth) const {
    if (depth < 0) return 0;
    if (depth == 0) return 1;
    std::uint64_t nodes = 0;
    for (const Move& move : legal_moves()) {
        Position next = *this;
        next.apply_unchecked(move);
        nodes += next.perft(depth - 1);
    }
    return nodes;
}

std::string Position::move_to_uci(const Move& move) const {
    std::string result = square_name(move.from) + square_name(move.to);
    if (move.promotion != PieceType::None) result += static_cast<char>(std::tolower(san_piece_character(move.promotion)));
    return result;
}

std::optional<Move> Position::move_from_uci(const std::string& uci) {
    if (uci.size() != 4 && uci.size() != 5) return std::nullopt;
    const int from = square_from_name(uci.substr(0, 2));
    const int to = square_from_name(uci.substr(2, 2));
    const PieceType promotion = uci.size() == 5 ? piece_type_from(uci[4]) : PieceType::None;
    if (from < 0 || to < 0 || (uci.size() == 5 && promotion != PieceType::Queen && promotion != PieceType::Rook &&
        promotion != PieceType::Bishop && promotion != PieceType::Knight)) return std::nullopt;
    return Move{from, to, promotion};
}

std::string Position::san_for(const Move& move) const {
    const std::vector<Move> moves = legal_moves();
    if (std::find(moves.begin(), moves.end(), move) == moves.end()) return {};
    const Piece moving = board_[move.from];
    if (moving.type == PieceType::King && std::abs(move.to - move.from) == 2) {
        std::string result = move.to > move.from ? "O-O" : "O-O-O";
        Position next = *this;
        next.apply_unchecked(move);
        if (next.status() == GameStatus::Checkmate) result += '#';
        else if (next.is_in_check(next.side_)) result += '+';
        return result;
    }
    const bool capture = board_[move.to].type != PieceType::None || (moving.type == PieceType::Pawn && move.to == ep_square_);
    std::string result;
    if (moving.type != PieceType::Pawn) {
        result += san_piece_character(moving.type);
        bool same_file = false, same_rank = false, ambiguous = false;
        for (const Move& candidate : moves) {
            if (candidate.from == move.from || candidate.to != move.to || board_[candidate.from].type != moving.type) continue;
            ambiguous = true;
            same_file |= file_of(candidate.from) == file_of(move.from);
            same_rank |= rank_of(candidate.from) == rank_of(move.from);
        }
        if (ambiguous) {
            if (!same_file) result += static_cast<char>('a' + file_of(move.from));
            else if (!same_rank) result += static_cast<char>('1' + rank_of(move.from));
            else result += square_name(move.from);
        }
    } else if (capture) result += static_cast<char>('a' + file_of(move.from));
    if (capture) result += 'x';
    result += square_name(move.to);
    if (move.promotion != PieceType::None) {
        result += '=';
        result += san_piece_character(move.promotion);
    }
    Position next = *this;
    next.apply_unchecked(move);
    if (next.status() == GameStatus::Checkmate) result += '#';
    else if (next.is_in_check(next.side_)) result += '+';
    return result;
}

std::optional<Move> Position::move_from_san(std::string_view san) const {
    const std::string requested = normalized_san(san);
    std::optional<Move> match;
    for (const Move& move : legal_moves()) {
        if (normalized_san(san_for(move)) == requested) {
            if (match) return std::nullopt;
            match = move;
        }
    }
    return match;
}

PositionSummary analyze_position(const Position& position) {
    PositionSummary summary;
    for (int square = 0; square < 64; ++square) {
        Piece piece = position.at(square);
        if (piece.type == PieceType::None) continue;
        (piece.color == Color::White ? summary.white_material : summary.black_material) += material_value(piece.type);
        const int advanced_rank = piece.color == Color::White ? rank_of(square) : 7 - rank_of(square);
        if (piece.type != PieceType::Pawn && piece.type != PieceType::King && advanced_rank > 1)
            (piece.color == Color::White ? summary.white_development : summary.black_development)++;
        if (piece.type != PieceType::King && position.is_attacked(square, opposite(piece.color)))
            (piece.color == Color::White ? summary.white_hanging_pieces : summary.black_hanging_pieces)++;
    }
    for (Color color : {Color::White, Color::Black}) {
        int king = -1;
        for (int square = 0; square < 64; ++square)
            if (position.at(square) == Piece{PieceType::King, color}) king = square;
        int shield = 0;
        if (king >= 0) for (int file_delta = -1; file_delta <= 1; ++file_delta) {
            const int square = king + (color == Color::White ? 8 : -8) + file_delta;
            if (valid_square(square) && std::abs(file_of(square) - file_of(king)) <= 1 &&
                position.at(square) == Piece{PieceType::Pawn, color}) ++shield;
        }
        (color == Color::White ? summary.white_king_safety : summary.black_king_safety) = shield * 33;
    }
    for (int file = 0; file < 8; ++file) {
        int white_pawns = 0, black_pawns = 0;
        for (int rank = 0; rank < 8; ++rank) {
            Piece piece = position.at(rank * 8 + file);
            if (piece.type == PieceType::Pawn) piece.color == Color::White ? ++white_pawns : ++black_pawns;
        }
        if (white_pawns > 1) summary.pawn_structure.push_back("white_doubled_pawn_file_" + std::string(1, static_cast<char>('a' + file)));
        if (black_pawns > 1) summary.pawn_structure.push_back("black_doubled_pawn_file_" + std::string(1, static_cast<char>('a' + file)));
    }
    return summary;
}

} // namespace chess_coach
