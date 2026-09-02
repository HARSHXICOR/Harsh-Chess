#include "chess_coach/player/player_model.h"
#include "chess_coach/training_result/training_evaluator.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>

using namespace chess_coach;
using namespace chess_coach::diagnosis;
using namespace chess_coach::player;
using namespace chess_coach::player_evidence;
using namespace chess_coach::training;
using namespace chess_coach::training_result;

namespace {
constexpr std::int64_t day=24LL*60*60*1000,now=500LL*day;

PlayerEvidence game_failure(std::size_t index) {
    const std::string game="investigation-game-"+std::to_string(index);EvidenceSource source;
    source.diagnosis_version="chess-diagnosis/1.0";source.diagnosis_report_version="chess-diagnosis/1.0";
    source.game_hash="hash-"+game;source.engine_identity="investigation-engine";source.engine_config="fixed";
    source.game_analyzer_version="game-analyzer/1.0";source.conclusion_index=index;
    const auto timestamp=now-day+static_cast<std::int64_t>(index);const std::string key=source.game_hash+"|"+
        source.engine_identity+"|"+source.engine_config+"|"+source.game_analyzer_version+"|"+source.diagnosis_report_version;
    const auto id=stable_evidence_id("player-evidence/1.0","investigation-player",game,0,timestamp,
        DiagnosisType::HangingPiece,EvidenceRole::Primary,index,source.diagnosis_version,key);ChessContext context;
    context.moved_piece=PieceType::Queen;context.from_square="d1";context.to_square="h5";context.played_move="d1h5";
    return {id,"investigation-player",game,0,timestamp,DiagnosisType::HangingPiece,DiagnosisSeverity::Major,
        0.9,EvidenceRole::Primary,std::move(context),std::move(source)};
}

TrainingLearningEvidence training_success(std::size_t session_coordinate,std::size_t content_coordinate,
    TrainingDifficulty difficulty=TrainingDifficulty::Intermediate) {
    const auto observed=now-day+static_cast<std::int64_t>(session_coordinate);TrainingContent item;
    item.fen="rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    item.skill=SkillId::ThreatRecognition;item.task_type=TrainingTaskType::IdentifyThreat;item.difficulty=difficulty;
    item.solution_moves={"e2e4"};item.acceptable_moves={"e2e4"};item.explanation_reference="investigation://threat";
    item.source={TrainingContentSourceKind::Curated,"source-investigation","1.0"};
    item.metadata={{"content",std::to_string(content_coordinate)}};item.content_id=stable_training_content_id(item);
    TrainingSession session;session.player_id="investigation-player";session.primary_objective=SkillId::ThreatRecognition;
    session.target_duration_minutes=10;session.generated_at_ms=observed-1000;
    session.coaching_decision_id="decision-"+std::to_string(session_coordinate);session.model_snapshot_id="source-model";
    session.model_version="player-model/1.0";session.taxonomy_version="skill-taxonomy/1.0";
    session.mapping_version="skill-mapping/1.0";session.coaching_policy_version="coaching-policy/1.0";
    session.training_engine_version="training-engine/1.0";session.training_config_fingerprint="investigation";
    session.catalog_version="investigation-catalog/1.0";const auto seed=training_session_identity_seed(session);
    session.exercises.push_back({stable_training_exercise_id(seed,0,item.content_id),0,item});
    session.session_id=stable_training_session_id(session);const auto& exercise=session.exercises.front();
    TrainingAttemptInput input{"investigation-player",session.session_id,exercise.exercise_id,0,observed-300,observed-100,
        {"e2e4"},0,{"source-investigation","1.0",TrainingInputMethod::ImportedTest}};
    const auto attempt=make_training_attempt(std::move(input));assert(attempt);
    const auto result=TrainingEvaluator{}.evaluate(session,exercise.exercise_id,{*attempt},TrainingCompletionStatus::Completed,observed);assert(result);
    const auto evidence=adapt_learning_evidence(*result);assert(evidence);return *evidence;
}

const PlayerSkillState& threat(const ModelSnapshot& snapshot){const auto found=std::find_if(snapshot.skills.begin(),snapshot.skills.end(),
    [](const auto& state){return state.skill==SkillId::ThreatRecognition;});assert(found!=snapshot.skills.end());return *found;}

struct AuditSignal {
    bool training{false};std::string cluster,content;double base{0.0},capability{1.0},difficulty{1.0};
    double retry_term{0.0},hint_term{0.0},exactness{1.0},outcome_factor{1.0},engagement{1.0};
    double raw{0.0},recency{1.0},content_scale{1.0},cluster_scale{1.0},effective{0.0},outcome{0.0};
};

struct Ledger {double prior_numerator{0.0},prior_denominator{0.0};double game_weight{0.0},training_weight{0.0};
    double game_numerator{0.0},training_numerator{0.0},estimate{0.0},confidence{0.0};
    double game_only_confidence{0.0},training_only_confidence{0.0},game_confidence_attribution{0.0},training_confidence_attribution{0.0};
    std::size_t games{0},training{0},sessions{0},contents{0};std::vector<AuditSignal> signals;};

double confidence(double weight,std::size_t independent,const PlayerModelConfig& config){
    if(independent==0)return 0.0;const double amount=weight/(weight+config.confidence_scale);
    const double independence=0.5+0.5*(1.0-std::exp(-static_cast<double>(independent)/3.0));return amount*independence;
}

Ledger audit(const std::vector<PlayerEvidence>& games,const std::vector<TrainingLearningEvidence>& training,const PlayerModel& model) {
    Ledger ledger;const auto& config=model.config();ledger.prior_numerator=config.prior_strength*config.neutral_prior;
    ledger.prior_denominator=config.prior_strength;std::set<std::string> game_ids,sessions,contents;
    for(const auto& item:games)for(const auto* rule:model.mapping().rules_for(item.diagnosis_type()))if(rule->skill==SkillId::ThreatRecognition){
        AuditSignal signal;signal.cluster="game:"+item.game_id();signal.base=rule->weight*item.confidence()*0.8;
        signal.raw=signal.base;signal.recency=std::exp2(-static_cast<double>(now-item.timestamp_ms())/config.recency_half_life_ms);
        signal.effective=signal.raw*signal.recency;signal.outcome=rule->direction==MappingDirection::Supports?1.0:0.0;
        ledger.signals.push_back(signal);game_ids.insert(item.game_id());}
    const auto& policy=model.training_policy().config();for(const auto& item:training){AuditSignal signal;signal.training=true;
        signal.cluster="session:"+item.session_id();signal.content=item.content_id();signal.base=policy.base_weight;
        signal.capability=policy.recognition_weight;const double level=static_cast<double>(static_cast<int>(item.difficulty())-1)/4.0;
        signal.difficulty=item.solved()?0.55+0.45*level:1.0-0.45*level;
        signal.retry_term=policy.retry_penalty*static_cast<double>(item.attempt_count()-1);
        signal.hint_term=policy.hint_penalty*static_cast<double>(item.hints_used());signal.exactness=item.exact_solution()?1.0:policy.accepted_move_factor;
        signal.outcome_factor=item.outcome()==TrainingOutcome::Abandoned?policy.abandoned_weight:1.0;
        signal.engagement=item.elapsed_time_ms()>0?0.5+0.5*static_cast<double>(item.active_time_ms())/item.elapsed_time_ms():1.0;
        signal.raw=signal.base*signal.capability*signal.difficulty*signal.exactness*signal.outcome_factor*signal.engagement/
            (1.0+signal.retry_term+signal.hint_term);signal.recency=std::exp2(-static_cast<double>(now-item.observed_at_ms())/config.recency_half_life_ms);
        signal.effective=signal.raw*signal.recency;signal.outcome=item.solved()?1.0:0.0;ledger.signals.push_back(signal);
        sessions.insert(item.session_id());contents.insert(item.content_id());}
    std::map<std::string,double> content_totals;for(const auto& signal:ledger.signals)if(signal.training)content_totals[signal.content]+=signal.effective;
    for(auto& signal:ledger.signals)if(signal.training&&content_totals[signal.content]>config.per_training_content_weight_cap){
        signal.content_scale=config.per_training_content_weight_cap/content_totals[signal.content];signal.effective*=signal.content_scale;}
    std::map<std::string,double> cluster_totals;for(const auto& signal:ledger.signals)cluster_totals[signal.cluster]+=signal.effective;
    for(auto& signal:ledger.signals){const double cap=signal.training?config.per_training_session_weight_cap:config.per_game_weight_cap;
        if(cluster_totals[signal.cluster]>cap){signal.cluster_scale=cap/cluster_totals[signal.cluster];signal.effective*=signal.cluster_scale;}
        if(signal.training){ledger.training_weight+=signal.effective;ledger.training_numerator+=signal.effective*signal.outcome;}
        else{ledger.game_weight+=signal.effective;ledger.game_numerator+=signal.effective*signal.outcome;}}
    ledger.games=game_ids.size();ledger.training=training.size();ledger.sessions=sessions.size();ledger.contents=contents.size();
    const double weight=ledger.game_weight+ledger.training_weight;
    ledger.estimate=(ledger.prior_numerator+ledger.game_numerator+ledger.training_numerator)/(ledger.prior_denominator+weight);
    const std::size_t training_independence=std::min(sessions.size(),contents.size());
    ledger.confidence=confidence(weight,game_ids.size()+training_independence,config);
    ledger.game_only_confidence=confidence(ledger.game_weight,game_ids.size(),config);
    ledger.training_only_confidence=confidence(ledger.training_weight,training_independence,config);
    ledger.game_confidence_attribution=0.5*(ledger.game_only_confidence+ledger.confidence-ledger.training_only_confidence);
    ledger.training_confidence_attribution=ledger.confidence-ledger.game_confidence_attribution;return ledger;
}

struct Case {std::string name;std::size_t game_count,training_count;bool repeated_content{false};double estimate{0.0},confidence{0.0};Ledger ledger;};

Case run_case(std::string name,std::size_t game_count,std::size_t training_count,bool repeated=false) {
    std::vector<PlayerEvidence> games;for(std::size_t i=0;i<game_count;++i)games.push_back(game_failure(100+i));
    std::vector<TrainingLearningEvidence> training;for(std::size_t i=0;i<training_count;++i)
        training.push_back(training_success(1000+i,repeated?9000:9000+i));PlayerModel model;
    const auto snapshot=model.build("investigation-player",now,games,training);const auto& state=threat(snapshot);
    const auto ledger=audit(games,training,model);assert(std::abs(ledger.estimate-state.estimated_level)<1e-12);
    assert(std::abs(ledger.confidence-state.confidence)<1e-12);
    const std::vector<PlayerEvidence> reversed_games(games.rbegin(),games.rend());
    const std::vector<TrainingLearningEvidence> reversed_training(training.rbegin(),training.rend());
    const auto reordered=model.build("investigation-player",now,reversed_games,reversed_training);
    assert(snapshot==reordered);
    assert(serialize(snapshot)==serialize(reordered));
    return {std::move(name),game_count,training_count,repeated,state.estimated_level,state.confidence,ledger};
}

std::string report(const std::vector<Case>& cases) {
    const auto& baseline=*std::find_if(cases.begin(),cases.end(),[](const auto& item){return item.name=="100 training / 10 game";});
    const auto& ledger=baseline.ledger;const auto& first_training=*std::find_if(ledger.signals.begin(),ledger.signals.end(),[](const auto& s){return s.training;});
    const auto& first_game=*std::find_if(ledger.signals.begin(),ledger.signals.end(),[](const auto& s){return !s.training;});
    const PlayerModel model;const auto& config=model.config();const auto& policy=model.training_policy();
    std::ostringstream out;out<<std::fixed<<std::setprecision(8)
        <<"# PM1.1 Source Separation Investigation 1.0\n\n## Baseline\n\n"
        <<"- Training observations: 100\n- Independent game failures: 10\n- Threat Recognition: "<<baseline.estimate
        <<"\n- Confidence: "<<baseline.confidence<<"\n- Transfer: Unknown\n\n## Counterfactuals\n\n"
        <<"| Case | Estimate | Confidence |\n|---|---:|---:|\n";
    for(const auto& item:cases)out<<"| "<<item.name<<" | "<<item.estimate<<" | "<<item.confidence<<" |\n";
    out<<"\n## Contribution ledger — baseline\n\n"
        <<"| Input | Game | Training |\n|---|---:|---:|\n"
        <<"| Raw observations | "<<baseline.game_count<<" | "<<baseline.training_count<<" |\n"
        <<"| Qualified independent units | "<<ledger.games<<" | "<<std::min(ledger.sessions,ledger.contents)<<" |\n"
        <<"| Distinct sessions | n/a | "<<ledger.sessions<<" |\n"
        <<"| Distinct content | n/a | "<<ledger.contents<<" |\n"
        <<"| Effective weight | "<<ledger.game_weight<<" | "<<ledger.training_weight<<" |\n"
        <<"| Weighted signal numerator | "<<ledger.game_numerator<<" | "<<ledger.training_numerator<<" |\n"
        <<"| Source-only confidence | "<<ledger.game_only_confidence<<" | "<<ledger.training_only_confidence<<" |\n"
        <<"| Shapley confidence attribution | "<<ledger.game_confidence_attribution<<" | "<<ledger.training_confidence_attribution<<" |\n\n"
        <<"Prior numerator = "<<ledger.prior_numerator<<"  \nPrior denominator = "<<ledger.prior_denominator
        <<"  \nFinal numerator = "<<ledger.prior_numerator+ledger.game_numerator+ledger.training_numerator
        <<"  \nFinal denominator = "<<ledger.prior_denominator+ledger.game_weight+ledger.training_weight
        <<"  \nEstimate = numerator / denominator = "<<ledger.estimate<<"\n\n"
        <<"### Per-observation adjustments\n\n"
        <<"Game raw reliability = mapping(1.0) × confidence(0.9) × severity(0.8) × primary-role(1.0) = 0.72.  \n"
        <<"Training raw reliability = base("<<first_training.base<<") × capability("<<first_training.capability
        <<") × difficulty("<<first_training.difficulty<<") × exactness("<<first_training.exactness
        <<") × outcome("<<first_training.outcome_factor<<") × engagement("<<first_training.engagement<<") ÷ assistance(1 + "<<first_training.retry_term
        <<" + "<<first_training.hint_term<<") = "<<first_training.raw<<".  \n"
        <<"Representative recency factor: game="<<first_game.recency<<", training="<<first_training.recency<<".  \n"
        <<"Configured caps: per-game="<<config.per_game_weight_cap<<", per-session="<<config.per_training_session_weight_cap
        <<", per-content="<<config.per_training_content_weight_cap<<". Baseline applied cap scales are all 1.0 because every observation has a distinct game, session, and content identity.\n\n"
        <<"### Provenance\n\nModel="<<config.model_version<<"; taxonomy="<<model.graph().version()
        <<"; mapping="<<model.mapping().version()<<"; training policy="<<policy.config().version
        <<"; policy fingerprint="<<policy.config().fingerprint()<<".\n\n"
        <<"Confidence is not used in the estimate numerator and is not conflated with estimated skill. It is a nonlinear function of total effective weight and qualified independence. Shapley values above are diagnostic attribution, not production inputs.\n\n"
        <<"## Root cause\n\n**Classification: INCONCLUSIVE — REQUIRES HUMAN DATA**\n\n"
        <<"The ledger reconciles exactly with production, so no implementation defect or unintended aggregation interaction was found. "
        <<"The high estimate follows the current policy: about "<<ledger.training_weight<<" positive training weight competes with "
        <<ledger.game_weight<<" negative game weight. The synthetic design intentionally creates a large source imbalance. "
        <<"Whether a fused latent skill should behave this way when transfer is Unknown is an unsupported semantic/calibration question.\n\n"
        <<"## Production change\n\nNone.\n\nCalibration candidates, not approved changes: source-specific performance estimates, "
        <<"cross-source balance caps, capability-specific latent estimates, and explicit transfer semantics.\n\n"
        <<"## Remaining question\n\nWhat relationship between controlled recognition performance and over-the-board Threat Recognition should PM1.1 represent?\n";
    return out.str();
}
} // namespace

int main(){std::vector<Case> cases;
    cases.push_back(run_case("game only",10,0));cases.push_back(run_case("training only",0,100));
    cases.push_back(run_case("50/50 mixture",50,50));cases.push_back(run_case("100 training / 10 game",10,100));
    cases.push_back(run_case("10 training / 100 game",100,10));cases.push_back(run_case("repeated identical content",0,50,true));
    cases.push_back(run_case("diverse independent training",0,50,false));
    const auto repeated=cases[5],diverse=cases[6];assert(repeated.estimate<diverse.estimate&&repeated.confidence<diverse.confidence);
    std::cout<<report(cases);return 0;}
