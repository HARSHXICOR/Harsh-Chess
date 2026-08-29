#pragma once

#include "chess_coach/diagnosis/evidence.h"

namespace chess_coach::diagnosis {

KingEvidence collect_king_evidence(const Position& before, const Move& played_move);
PositionalEvidence collect_positional_evidence(const Position& before, const Move& played_move);

} // namespace chess_coach::diagnosis
