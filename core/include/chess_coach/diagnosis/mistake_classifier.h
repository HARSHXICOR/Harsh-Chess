#pragma once

#include "chess_coach/diagnosis/diagnosis.h"

namespace chess_coach::diagnosis {

struct DiagnosisPolicy {
    int significant_loss_cp{80};
    int material_loss_cp{120};
    int major_loss_cp{200};
    int minimum_reliable_depth{10};
};

class MistakeClassifier {
public:
    explicit MistakeClassifier(DiagnosisPolicy policy = {}) : policy_(policy) {}
    ChessDiagnosis classify(const Position& before,
                            const analysis::AnalyzedMove& move) const;
    GameDiagnosisReport classify_game(const Game& game,
                                      const analysis::GameAnalysisReport& analysis) const;
private:
    DiagnosisPolicy policy_;
};

} // namespace chess_coach::diagnosis
