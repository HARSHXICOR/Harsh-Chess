#include "chess_coach/diagnosis/tactical_evidence.h"

#include <algorithm>
#include <cmath>

namespace chess_coach::diagnosis {
namespace {

bool valid_square(int square) { return square >= 0 && square < 64; }
int file_of(int square) { return square % 8; }
int rank_of(int square) { return square / 8; }
Color opposite(Color color) { return color == Color::White ? Color::Black : Color::White; }

std::vector<std::pair<int, int>> slider_directions(PieceType type) {
    std::vector<std::pair<int, int>> result;
    if (type == PieceType::Bishop || type == PieceType::Queen)
        result.insert(result.end(), {{1,1},{1,-1},{-1,1},{-1,-1}});
    if (type == PieceType::Rook || type == PieceType::Queen)
        result.insert(result.end(), {{1,0},{-1,0},{0,1},{0,-1}});
    return result;
}

std::optional<Move> engine_reply(const Position& after, const engine::AnalysisResult& result) {
    const std::string move_text = !result.best_move.empty() ? result.best_move :
        result.principal_variation.empty() ? "" : result.principal_variation.front();
    auto move = Position::move_from_uci(move_text);
    if (!move || after.san_for(*move).empty()) return std::nullopt;
    return move;
}

} // namespace

int piece_value(PieceType type) {
    switch (type) {
        case PieceType::Pawn: return 1;
        case PieceType::Knight:
        case PieceType::Bishop: return 3;
        case PieceType::Rook: return 5;
        case PieceType::Queen: return 9;
        case PieceType::King: return 100;
        case PieceType::None: return 0;
    }
    return 0;
}

MaterialSnapshot material_snapshot(const Position& position) {
    MaterialSnapshot result;
    for (int square = 0; square < 64; ++square) {
        Piece piece = position.at(square);
        if (piece.type == PieceType::None || piece.type == PieceType::King) continue;
        (piece.color == Color::White ? result.white : result.black) += piece_value(piece.type);
    }
    return result;
}

std::vector<int> attacked_squares_from(const Position& position, int square) {
    std::vector<int> result;
    if (!valid_square(square)) return result;
    Piece piece = position.at(square);
    if (piece.type == PieceType::None) return result;
    const int file = file_of(square), rank = rank_of(square);
    auto add = [&](int target) {
        if (valid_square(target)) result.push_back(target);
    };
    if (piece.type == PieceType::Pawn) {
        const int direction = piece.color == Color::White ? 8 : -8;
        for (int delta : {-1, 1}) {
            int target = square + direction + delta;
            if (valid_square(target) && std::abs(file_of(target) - file) == 1) add(target);
        }
    } else if (piece.type == PieceType::Knight) {
        for (int delta : {17,15,10,6,-6,-10,-15,-17}) {
            int target = square + delta;
            if (valid_square(target) &&
                std::max(std::abs(file_of(target)-file), std::abs(rank_of(target)-rank)) == 2) add(target);
        }
    } else if (piece.type == PieceType::King) {
        for (int rd=-1; rd<=1; ++rd) for (int fd=-1; fd<=1; ++fd) {
            if (!rd && !fd) continue;
            int tr=rank+rd, tf=file+fd;
            if (tr>=0&&tr<8&&tf>=0&&tf<8) add(tr*8+tf);
        }
    } else {
        for (auto [rd,fd] : slider_directions(piece.type)) {
            int tr=rank+rd, tf=file+fd;
            while (tr>=0&&tr<8&&tf>=0&&tf<8) {
                int target=tr*8+tf;
                add(target);
                if (position.at(target).type != PieceType::None) break;
                tr+=rd; tf+=fd;
            }
        }
    }
    return result;
}

std::vector<PinEvidence> detect_absolute_pins(const Position& position, Color attacker) {
    std::vector<PinEvidence> result;
    const Color defender = opposite(attacker);
    for (int attacker_square=0; attacker_square<64; ++attacker_square) {
        Piece slider = position.at(attacker_square);
        if (slider.color != attacker ||
            (slider.type != PieceType::Bishop && slider.type != PieceType::Rook && slider.type != PieceType::Queen)) continue;
        for (auto [rd,fd] : slider_directions(slider.type)) {
            int rank=rank_of(attacker_square)+rd, file=file_of(attacker_square)+fd;
            int candidate=-1;
            while (rank>=0&&rank<8&&file>=0&&file<8) {
                int square=rank*8+file;
                Piece piece=position.at(square);
                if (piece.type != PieceType::None) {
                    if (candidate < 0) {
                        if (piece.color != defender || piece.type == PieceType::King) break;
                        candidate=square;
                    } else {
                        if (piece.color == defender && piece.type == PieceType::King)
                            result.push_back({attacker_square,candidate,square});
                        break;
                    }
                }
                rank+=rd; file+=fd;
            }
        }
    }
    return result;
}

TacticalEvidence collect_tactical_evidence(const Position& before,
                                           const analysis::AnalyzedMove& analyzed,
                                           MaterialEvidence* material) {
    TacticalEvidence result;
    Position after = before;
    if (!after.apply(analyzed.move.move)) return result;
    const Color mover = before.side_to_move();
    const Color opponent = opposite(mover);
    result.absolute_pins_before = detect_absolute_pins(before, opponent);
    result.mover_had_forced_mate_before = analyzed.before.score &&
        analyzed.before.score->type == engine::ScoreType::Mate &&
        analyzed.before.score->bound == engine::ScoreBound::Exact && analyzed.before.score->value > 0;
    result.opponent_has_forced_mate_after = analyzed.after.score &&
        analyzed.after.score->type == engine::ScoreType::Mate &&
        analyzed.after.score->bound == engine::ScoreBound::Exact && analyzed.after.score->value > 0;

    if (material) {
        material->before = material_snapshot(before);
        material->after_played_move = material_snapshot(after);
        material->after_engine_line = material->after_played_move;
    }

    auto reply = engine_reply(after, analyzed.after);
    Position after_reply = after;
    if (reply) {
        Piece captured = after.at(reply->to);
        int captured_square = reply->to;
        Piece replying_piece = after.at(reply->from);
        if (replying_piece.type == PieceType::Pawn && captured.type == PieceType::None &&
            file_of(reply->from) != file_of(reply->to)) {
            captured_square = reply->to + (replying_piece.color == Color::White ? -8 : 8);
            captured = after.at(captured_square);
        }
        if (captured.type != PieceType::None) {
            CaptureEvidence capture;
            capture.move = after.move_to_uci(*reply);
            capture.from = reply->from;
            capture.to = reply->to;
            capture.captured = captured;
            capture.captured_value = piece_value(captured.type);
            capture.captures_played_piece = captured_square == analyzed.move.move.to;
            result.best_reply_capture = capture;
        }
        if (after_reply.apply(*reply)) {
            result.best_reply_gives_check = after_reply.is_in_check(mover);
            std::vector<int> targets;
            std::vector<Piece> target_pieces;
            int target_value = 0;
            bool targets_king = false;
            for (int target : attacked_squares_from(after_reply, reply->to)) {
                Piece piece = after_reply.at(target);
                if (piece.type == PieceType::None || piece.color != mover) continue;
                targets.push_back(target);
                target_pieces.push_back(piece);
                target_value += piece_value(piece.type);
                targets_king |= piece.type == PieceType::King;
            }
            if (targets.size() >= 2 && (targets_king || target_value >= 6)) {
                result.best_reply_fork = ForkEvidence{after.move_to_uci(*reply), reply->to,
                                                      std::move(targets), std::move(target_pieces)};
            }
        }
    }

    Position line = after;
    for (const std::string& move_text : analyzed.after.principal_variation) {
        auto move = Position::move_from_uci(move_text);
        if (!move || !line.apply(*move)) break;
    }
    result.absolute_pins_after_line = detect_absolute_pins(line, opponent);
    if (material) {
        material->after_engine_line = material_snapshot(line);
        const int mover_before = mover == Color::White ? material->before.white : material->before.black;
        const int mover_after = mover == Color::White ? material->after_engine_line.white : material->after_engine_line.black;
        material->mover_net_change_in_line = mover_after - mover_before;
    }
    return result;
}

} // namespace chess_coach::diagnosis
