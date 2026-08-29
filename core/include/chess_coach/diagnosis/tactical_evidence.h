#pragma once

#include "chess_coach/diagnosis/evidence.h"

namespace chess_coach::diagnosis {

int piece_value(PieceType type);
MaterialSnapshot material_snapshot(const Position& position);
std::vector<int> attacked_squares_from(const Position& position, int square);
std::vector<PinEvidence> detect_absolute_pins(const Position& position, Color attacker);
TacticalEvidence collect_tactical_evidence(const Position& before,
                                           const analysis::AnalyzedMove& move,
                                           MaterialEvidence* material = nullptr);

} // namespace chess_coach::diagnosis
