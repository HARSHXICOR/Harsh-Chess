#include "chess_coach/api.h"
#include "chess_coach/chess_core.h"
#include "chess_coach/game.h"
#include "chess_coach/training/training_session.h"
#include "chess_coach/training_result/learning_evidence.h"
#include "chess_coach/training_result/training_attempt.h"
#include "chess_coach/training_result/training_evaluator.h"

#include <cstdlib>
#include <cstring>
#include <sstream>
namespace { const char* owned(std::string value) { char* result=static_cast<char*>(std::malloc(value.size()+1));std::memcpy(result,value.c_str(),value.size()+1);return result;} std::string quote(const std::string& s){std::string r;for(char c:s){if(c=='\"'||c=='\\')r+='\\';r+=c;}return r;} }
extern "C" const char* cc_core_version(){return "0.10.0";}
extern "C" void cc_free_string(const char* value){std::free(const_cast<char*>(value));}
extern "C" const char* cc_validate_move_json(const char* fen,const char* uci){std::string error;auto p=chess_coach::Position::from_fen(fen?fen:"",&error);if(!p)return owned("{\"ok\":false,\"error\":\""+quote(error)+"\"}");auto m=chess_coach::Position::move_from_uci(uci?uci:"");if(!m||!p->apply(*m,&error))return owned("{\"ok\":false,\"error\":\""+quote(error.empty()?"invalid UCI move":error)+"\"}");return owned("{\"ok\":true,\"fen\":\""+p->to_fen()+"\"}");}
extern "C" const char* cc_analyze_position_json(const char* fen){std::string error;auto p=chess_coach::Position::from_fen(fen?fen:"",&error);if(!p)return owned("{\"ok\":false,\"error\":\""+quote(error)+"\"}");auto a=chess_coach::analyze_position(*p);std::ostringstream o;o<<"{\"ok\":true,\"material\":{\"white\":"<<a.white_material<<",\"black\":"<<a.black_material<<"},\"development\":{\"white\":"<<a.white_development<<",\"black\":"<<a.black_development<<"},\"kingSafety\":{\"white\":"<<a.white_king_safety<<",\"black\":"<<a.black_king_safety<<"},\"hangingPieces\":{\"white\":"<<a.white_hanging_pieces<<",\"black\":"<<a.black_hanging_pieces<<"},\"pawnStructure\":[";for(size_t i=0;i<a.pawn_structure.size();++i){if(i)o<<',';o<<'\"'<<a.pawn_structure[i]<<'\"';}o<<"]}";return owned(o.str());}
extern "C" const char* cc_perft_json(const char* fen,int depth){if(depth<0||depth>8)return owned("{\"ok\":false,\"error\":\"depth must be between 0 and 8\"}");std::string error;auto p=chess_coach::Position::from_fen(fen?fen:"",&error);if(!p)return owned("{\"ok\":false,\"error\":\""+quote(error)+"\"}");std::ostringstream o;o<<"{\"ok\":true,\"depth\":"<<depth<<",\"nodes\":"<<p->perft(depth)<<"}";return owned(o.str());}
extern "C" const char* cc_parse_pgn_json(const char* pgn){std::string error;auto game=chess_coach::Game::from_pgn(pgn?pgn:"",&error);if(!game)return owned("{\"ok\":false,\"error\":\""+quote(error)+"\"}");std::ostringstream o;o<<"{\"ok\":true,\"result\":\""<<quote(game->metadata().result)<<"\",\"initialFen\":\""<<quote(game->initial_position().to_fen())<<"\",\"currentFen\":\""<<quote(game->current_position().to_fen())<<"\",\"moves\":[";for(size_t i=0;i<game->moves().size();++i){if(i)o<<',';o<<"{\"san\":\""<<quote(game->moves()[i].san)<<"\",\"uci\":\""<<game->positions()[i].move_to_uci(game->moves()[i].move)<<"\",\"fenAfter\":\""<<quote(game->positions()[i+1].to_fen())<<"\"}";}o<<"]}";return owned(o.str());}
extern "C" const char* cc_evaluate_training_attempt_json(const char* record,const char* player,const char* client,long long started,long long completed,int hints,const char* csv){
    using namespace chess_coach;using namespace training;using namespace training_result;std::string error;
    auto content=deserialize_training_content(record?record:"",&error);if(!content)return owned("{\"ok\":false,\"error\":\""+quote(error)+"\"}");
    TrainingSession session;session.player_id=player?player:"";session.primary_objective=content->skill;session.target_duration_minutes=5;session.generated_at_ms=started;
    session.coaching_decision_id="mobile-calibration-collection/1.0";session.model_snapshot_id="collection-unfused";session.model_version="player-model/1.1";
    session.taxonomy_version="skill-taxonomy/1.0";session.mapping_version="skill-mapping/1.0";session.coaching_policy_version="coaching-policy/1.0";
    session.training_engine_version="training-engine/1.0";session.training_config_fingerprint="mobile-single-attempt/1.0";session.catalog_version="foundation-starter/1.0";
    const auto seed=training_session_identity_seed(session);session.exercises.push_back({stable_training_exercise_id(seed,0,content->content_id),0,*content});session.session_id=stable_training_session_id(session);
    std::vector<std::string> moves;std::istringstream move_input(csv?csv:"");std::string move;while(std::getline(move_input,move,','))if(!move.empty())moves.push_back(move);
    TrainingAttemptInput input{session.player_id,session.session_id,session.exercises.front().exercise_id,0,started,completed,std::move(moves),static_cast<std::size_t>(std::max(0,hints)),{client?client:"android-local","0.2.0",TrainingInputMethod::Board}};
    auto attempt=make_training_attempt(std::move(input),&error);if(!attempt)return owned("{\"ok\":false,\"error\":\""+quote(error)+"\"}");
    auto result=TrainingEvaluator{}.evaluate(session,session.exercises.front().exercise_id,{*attempt},TrainingCompletionStatus::Completed,completed,&error);if(!result)return owned("{\"ok\":false,\"error\":\""+quote(error)+"\"}");
    auto evidence=adapt_learning_evidence(*result,&error);if(!evidence)return owned("{\"ok\":false,\"error\":\""+quote(error)+"\"}");
    std::ostringstream out;out<<"{\"ok\":true,\"solved\":"<<(result->evaluation().solved?"true":"false")<<",\"sessionId\":\""<<session.session_id<<"\",\"session\":\""<<serialize(session)<<"\",\"attempt\":\""<<training_result::serialize(*attempt)<<"\",\"result\":\""<<training_result::serialize(*result)<<"\",\"evidence\":\""<<training_result::serialize(*evidence)<<"\"}";return owned(out.str());}
