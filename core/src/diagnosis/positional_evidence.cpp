#include "chess_coach/diagnosis/positional_evidence.h"

#include "chess_coach/diagnosis/tactical_evidence.h"

#include <algorithm>

namespace chess_coach::diagnosis {
namespace {

Color opposite(Color color) { return color == Color::White ? Color::Black : Color::White; }
int file_of(int square) { return square % 8; }
int rank_of(int square) { return square / 8; }

int king_zone_attacks(const Position& position, Color king_color) {
    int king = -1;
    for (int square=0; square<64; ++square)
        if (position.at(square) == Piece{PieceType::King, king_color}) king=square;
    if (king < 0) return 0;
    int attacked = 0;
    for (int rd=-1; rd<=1; ++rd) for (int fd=-1; fd<=1; ++fd) {
        int rank=rank_of(king)+rd, file=file_of(king)+fd;
        if (rank<0||rank>7||file<0||file>7) continue;
        if (position.is_attacked(rank*8+file, opposite(king_color))) ++attacked;
    }
    return attacked;
}

} // namespace

KingEvidence collect_king_evidence(const Position& before, const Move& played_move) {
    KingEvidence result;
    const Color mover = before.side_to_move();
    Position after = before;
    if (!after.apply(played_move)) return result;
    result.attacked_zone_before = king_zone_attacks(before, mover);
    result.attacked_zone_after = king_zone_attacks(after, mover);
    result.exposure_delta = result.attacked_zone_after - result.attacked_zone_before;
    return result;
}

PositionalEvidence collect_positional_evidence(const Position& before, const Move& played_move) {
    PositionalEvidence result;
    const Color mover = before.side_to_move();
    Position after = before;
    if (!after.apply(played_move)) return result;
    const PositionSummary before_summary = analyze_position(before);
    const PositionSummary after_summary = analyze_position(after);
    result.mover_development_before = mover == Color::White ? before_summary.white_development : before_summary.black_development;
    result.mover_development_after = mover == Color::White ? after_summary.white_development : after_summary.black_development;
    result.moved_piece_activity_before = static_cast<int>(attacked_squares_from(before, played_move.from).size());
    result.moved_piece_activity_after = static_cast<int>(attacked_squares_from(after, played_move.to).size());
    for (const auto& feature : after_summary.pawn_structure)
        if (std::find(before_summary.pawn_structure.begin(), before_summary.pawn_structure.end(), feature) == before_summary.pawn_structure.end())
            result.added_pawn_features.push_back(feature);
    for (const auto& feature : before_summary.pawn_structure)
        if (std::find(after_summary.pawn_structure.begin(), after_summary.pawn_structure.end(), feature) == after_summary.pawn_structure.end())
            result.removed_pawn_features.push_back(feature);
    return result;
}

} // namespace chess_coach::diagnosis
