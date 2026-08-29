#include "chess_coach/engine/analysis.h"

namespace chess_coach::engine {

bool valid(const AnalysisLimits& limits, std::string* error) {
    const int specified = static_cast<int>(limits.depth.has_value()) +
                          static_cast<int>(limits.nodes.has_value()) +
                          static_cast<int>(limits.move_time_ms.has_value());
    if (specified != 1) {
        if (error) *error = "exactly one of depth, nodes, or move_time_ms must be specified";
        return false;
    }
    if ((limits.depth && *limits.depth <= 0) ||
        (limits.nodes && *limits.nodes == 0) ||
        (limits.move_time_ms && *limits.move_time_ms <= 0)) {
        if (error) *error = "analysis limit must be positive";
        return false;
    }
    if (limits.multi_pv < 1 || limits.multi_pv > 256) {
        if (error) *error = "multi_pv must be between 1 and 256";
        return false;
    }
    return true;
}

} // namespace chess_coach::engine
