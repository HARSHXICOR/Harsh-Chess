#include "chess_coach/coaching.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace chess_coach {
namespace { constexpr std::array all{SkillId::ThreatRecognition, SkillId::TacticalVision, SkillId::Calculation, SkillId::KingSafety, SkillId::PieceSafety, SkillId::Development, SkillId::PawnStructure, SkillId::EndgameTechnique}; }
std::string skill_id_name(SkillId s) { switch(s) { case SkillId::ThreatRecognition:return "threat_recognition";case SkillId::TacticalVision:return "tactical_vision";case SkillId::Calculation:return "calculation";case SkillId::KingSafety:return "king_safety";case SkillId::PieceSafety:return "piece_safety";case SkillId::Development:return "development";case SkillId::PawnStructure:return "pawn_structure";case SkillId::EndgameTechnique:return "endgame_technique";}return "unknown"; }
const SkillState& PlayerModel::state(SkillId skill) const { for(const auto& s:states_)if(s.skill==skill)return s; static const SkillState empty{};return empty; }
std::vector<SkillState> PlayerModel::states() const { return states_; }
void PlayerModel::record(const SkillEvent& e) { auto it=std::find_if(states_.begin(),states_.end(),[&](const SkillState& s){return s.skill==e.skill;});if(it==states_.end()){states_.push_back({e.skill});it=std::prev(states_.end());}auto& s=*it; const double result=e.outcome==Outcome::Success?1.0:e.outcome==Outcome::Partial?0.5:0.0; const double weight=std::clamp(e.confidence,0.1,1.0)*std::clamp(e.difficulty/3.0,0.5,1.7);s.rating=std::clamp(s.rating+(result-0.5)*10.0*weight,0.0,100.0);s.recent_success=s.attempts==0?result:(s.recent_success*0.72+result*0.28);s.attempts++;s.confidence=1.0-std::exp(-s.attempts/8.0);s.last_practiced_ms=e.occurred_at_ms; }
std::vector<Recommendation> TrainingPlanner::recommend(const PlayerModel& model,int available,long long now) const { std::vector<Recommendation> out;for(auto skill:all){const auto& s=model.state(skill);double weakness=(100-s.rating)/100.0, evidence=s.confidence, retention=s.last_practiced_ms==0?0.35:std::min(1.0,(now-s.last_practiced_ms)/(1000.0*60*60*24*7));double priority=(0.55*weakness+0.30*retention+0.15*(1-s.recent_success))*(0.35+0.65*evidence);out.push_back({skill,priority,"rating " + std::to_string(static_cast<int>(std::round(s.rating))) + ", confidence " + std::to_string(static_cast<int>(std::round(s.confidence*100))) + "%"});}std::sort(out.begin(),out.end(),[](const auto&a,const auto&b){return a.priority>b.priority;});if(available<10)out.resize(1);else if(available<20)out.resize(2);else out.resize(3);return out; }
} // namespace chess_coach
