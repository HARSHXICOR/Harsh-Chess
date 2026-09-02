#include "chess_coach/player/player_model.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <utility>

namespace chess_coach::player {
namespace {

double severity_weight(diagnosis::DiagnosisSeverity severity) {
    using diagnosis::DiagnosisSeverity;switch(severity){case DiagnosisSeverity::None:return 0.0;
    case DiagnosisSeverity::Minor:return 0.35;case DiagnosisSeverity::Moderate:return 0.55;
    case DiagnosisSeverity::Major:return 0.8;case DiagnosisSeverity::Critical:return 1.0;}return 0.0;
}
double bounded(double value){return std::clamp(value,0.0,1.0);}

struct Signal {std::string evidence_id,cluster_id,content_id;std::int64_t timestamp_ms{0};
    double reliability{0.0},outcome{0.0};bool training{false};
    std::optional<training_result::TrainingCapability> capability;};
struct WindowEstimate {std::optional<double> performance;double effective_weight{0.0};std::size_t observation_count{0};};

WindowEstimate estimate_window(const std::vector<Signal>& signals,const PlayerModelConfig& config,
                               std::int64_t as_of,bool apply_recency,const auto& include) {
    struct Weighted{const Signal* signal;double weight;};std::vector<Weighted> included;std::map<std::string,double> contents;
    for(const auto& signal:signals){if(!include(signal))continue;double weight=signal.reliability;
        if(apply_recency)weight*=std::exp2(-static_cast<double>(as_of-signal.timestamp_ms)/config.recency_half_life_ms);
        included.push_back({&signal,weight});if(signal.training)contents[signal.content_id]+=weight;}
    for(auto& item:included)if(item.signal->training&&contents[item.signal->content_id]>config.per_training_content_weight_cap)
        item.weight*=config.per_training_content_weight_cap/contents[item.signal->content_id];
    struct Totals{double weight{0.0},weighted{0.0};bool training{false};};std::map<std::string,Totals> clusters;
    for(const auto& item:included){auto& total=clusters[item.signal->cluster_id];total.weight+=item.weight;
        total.weighted+=item.weight*item.signal->outcome;total.training=item.signal->training;}
    double weight=0.0,weighted=0.0;for(const auto& [id,total]:clusters){static_cast<void>(id);
        const double cap=total.training?config.per_training_session_weight_cap:config.per_game_weight_cap;
        const double scale=total.weight>cap?cap/total.weight:1.0;weight+=total.weight*scale;weighted+=total.weighted*scale;}
    WindowEstimate result{std::nullopt,weight,included.size()};if(!included.empty())
        result.performance=bounded((config.prior_strength*config.neutral_prior+weighted)/(config.prior_strength+weight));return result;
}

bool validate_game(const player_evidence::PlayerEvidence& item,std::string_view player,std::int64_t as_of,std::string* error){
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    if(item.player_id()!=player||item.evidence_id().empty()||item.game_id().empty()||item.timestamp_ms()<0||item.timestamp_ms()>as_of)
        return fail("game evidence occurrence metadata is invalid");
    if(item.schema_version()!="player-evidence/1.0"||item.diagnosis_type()==diagnosis::DiagnosisType::None||
       item.severity()==diagnosis::DiagnosisSeverity::None||!(item.confidence()>=0.0&&item.confidence()<=1.0))return fail("game evidence domain is invalid");
    const auto& source=item.source();if(source.diagnosis_version.empty()||source.diagnosis_report_version.empty()||source.game_hash.empty()||
       source.engine_identity.empty()||source.engine_config.empty()||source.game_analyzer_version.empty())return fail("game evidence provenance is incomplete");
    const std::string key=source.game_hash+"|"+source.engine_identity+"|"+source.engine_config+"|"+source.game_analyzer_version+"|"+source.diagnosis_report_version;
    if(item.evidence_id()!=player_evidence::stable_evidence_id(item.schema_version(),item.player_id(),item.game_id(),item.move_index(),
       item.timestamp_ms(),item.diagnosis_type(),item.role(),source.conclusion_index,source.diagnosis_version,key))return fail("game evidence ID is not canonical");return true;
}
} // namespace

std::string PlayerModelConfig::fingerprint() const {std::ostringstream out;out<<std::setprecision(std::numeric_limits<double>::max_digits10)
    <<"half-life="<<recency_half_life_ms<<";recent-window="<<recent_window_ms<<";neutral-prior="<<neutral_prior
    <<";prior-strength="<<prior_strength<<";per-game-cap="<<per_game_weight_cap
    <<";per-training-session-cap="<<per_training_session_weight_cap<<";per-training-content-cap="<<per_training_content_weight_cap
    <<";confidence-scale="<<confidence_scale<<";trend-threshold="<<trend_threshold<<";trend-minimum="<<minimum_trend_observations;return out.str();}

bool PlayerModelConfig::validate(std::string* error) const {auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    if(model_version!="player-model/1.1")return fail("unsupported player model version");
    if(recency_half_life_ms<=0||recent_window_ms<=0||!(neutral_prior>=0.0&&neutral_prior<=1.0)||!(prior_strength>0.0)||
       !(per_game_weight_cap>0.0)||!(per_training_session_weight_cap>0.0)||!(per_training_content_weight_cap>0.0)||!(confidence_scale>0.0))
        return fail("player model configuration is invalid");
    if(!(trend_threshold>0.0&&trend_threshold<=1.0)||minimum_trend_observations==0)return fail("player model trend configuration is invalid");
    if(error)error->clear();return true;}

PlayerModel::PlayerModel(PlayerModelConfig config,const SkillGraph& graph,const EvidenceMapping& mapping,TrainingEvidencePolicy policy)
    :config_(std::move(config)),graph_(graph),mapping_(mapping),training_policy_(std::move(policy)){}

ModelSnapshot PlayerModel::build(std::string player,std::int64_t as_of,const std::vector<player_evidence::PlayerEvidence>& evidence,
                                 std::string* error) const {return build(std::move(player),as_of,evidence,{},error);}

ModelSnapshot PlayerModel::build(std::string player,std::int64_t as_of,
    const std::vector<player_evidence::PlayerEvidence>& game_evidence,
    const std::vector<training_result::TrainingLearningEvidence>& training_evidence,std::string* error) const {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return ModelSnapshot{};};std::string validation_error;
    if(player.empty()||as_of<0)return fail("player model identity is invalid");
    if(!config_.validate(&validation_error)||!graph_.validate(&validation_error)||!mapping_.validate(&validation_error)||
       !training_policy_.config().validate(&validation_error))return fail(validation_error);
    std::map<std::string,const player_evidence::PlayerEvidence*> unique_games;
    for(const auto& item:game_evidence){if(!validate_game(item,player,as_of,&validation_error))return fail(validation_error);
        const auto [found,inserted]=unique_games.emplace(item.evidence_id(),&item);if(!inserted&&!(*found->second==item))return fail("conflicting game evidence shares an ID");}
    std::map<std::string,const training_result::TrainingLearningEvidence*> unique_training;
    for(const auto& item:training_evidence){if(item.player_id()!=player||item.observed_at_ms()>as_of)return fail("training evidence occurrence is invalid");
        auto canonical=training_result::deserialize_learning_evidence(training_result::serialize(item),&validation_error);
        if(!canonical||*canonical!=item)return fail(validation_error.empty()?"training evidence is not canonical":validation_error);
        const auto [found,inserted]=unique_training.emplace(item.evidence_id(),&item);if(!inserted&&!(*found->second==item))return fail("conflicting training evidence shares an ID");}
    std::vector<const player_evidence::PlayerEvidence*> games;for(const auto& [id,item]:unique_games){static_cast<void>(id);games.push_back(item);}
    std::sort(games.begin(),games.end(),[](const auto* a,const auto* b){return a->timestamp_ms()!=b->timestamp_ms()?a->timestamp_ms()<b->timestamp_ms():a->evidence_id()<b->evidence_id();});
    std::vector<const training_result::TrainingLearningEvidence*> training;for(const auto& [id,item]:unique_training){static_cast<void>(id);training.push_back(item);}
    std::sort(training.begin(),training.end(),[](const auto* a,const auto* b){return a->observed_at_ms()!=b->observed_at_ms()?a->observed_at_ms()<b->observed_at_ms():a->evidence_id()<b->evidence_id();});
    ModelSnapshot snapshot;snapshot.player_id=std::move(player);snapshot.as_of_timestamp_ms=as_of;snapshot.model_version=config_.model_version;
    snapshot.taxonomy_version=graph_.version();snapshot.mapping_version=mapping_.version();snapshot.config_fingerprint=config_.fingerprint();
    snapshot.training_interpretation_version=training_policy_.config().version;snapshot.training_interpretation_fingerprint=training_policy_.config().fingerprint();
    std::vector<std::string> game_ids,training_ids,all_ids;for(const auto* item:games)game_ids.push_back(item->evidence_id());
    for(const auto* item:training)training_ids.push_back(item->evidence_id());all_ids=game_ids;all_ids.insert(all_ids.end(),training_ids.begin(),training_ids.end());
    std::sort(game_ids.begin(),game_ids.end());std::sort(training_ids.begin(),training_ids.end());std::sort(all_ids.begin(),all_ids.end());
    snapshot.source_game_evidence_digest=stable_source_evidence_digest(game_ids);snapshot.source_training_evidence_digest=stable_training_evidence_digest(training_ids);
    snapshot.source_evidence_digest=stable_source_evidence_digest(all_ids);snapshot.game_evidence_count=games.size();snapshot.training_evidence_count=training.size();
    for(const auto& definition:skill_definitions_v1()){
        std::vector<Signal> signals;std::set<std::string> game_clusters,sessions,contents;std::optional<std::int64_t> last;
        std::size_t game_count=0,training_count=0,recognition=0,calculation=0,execution=0;
        for(const auto* item:games)for(const auto* rule:mapping_.rules_for(item->diagnosis_type()))if(rule->skill==definition.id){
            const double role=item->role()==player_evidence::EvidenceRole::Primary?1.0:0.75;
            const double reliability=rule->weight*item->confidence()*severity_weight(item->severity())*role;if(reliability<=0.0)continue;
            signals.push_back({item->evidence_id(),"game:"+item->game_id(),"",item->timestamp_ms(),reliability,
                rule->direction==MappingDirection::Supports?1.0:0.0,false,std::nullopt});game_clusters.insert(item->game_id());++game_count;
            if(!last||item->timestamp_ms()>*last)last=item->timestamp_ms();}
        for(const auto* item:training)if(item->skill()==definition.id){auto value=training_policy_.interpret(*item,&validation_error);if(!value)return fail(validation_error);
            signals.push_back({item->evidence_id(),"session:"+item->session_id(),item->content_id(),item->observed_at_ms(),value->reliability,value->outcome,true,value->capability});
            sessions.insert(item->session_id());contents.insert(item->content_id());++training_count;
            using training_result::TrainingCapability;switch(value->capability){case TrainingCapability::Recognition:++recognition;break;
            case TrainingCapability::Calculation:++calculation;break;case TrainingCapability::DecisionExecution:++execution;break;}
            if(!last||item->observed_at_ms()>*last)last=item->observed_at_ms();}
        const auto all=estimate_window(signals,config_,as_of,true,[](const Signal&){return true;});
        const auto recent=estimate_window(signals,config_,as_of,false,[&](const Signal& s){return as_of-s.timestamp_ms<=config_.recent_window_ms;});
        const auto historical=estimate_window(signals,config_,as_of,false,[&](const Signal& s){return as_of-s.timestamp_ms>config_.recent_window_ms;});
        PlayerSkillState state;state.skill=definition.id;state.estimated_level=all.performance.value_or(config_.neutral_prior);
        const double amount=all.effective_weight/(all.effective_weight+config_.confidence_scale);const std::size_t independent_training=std::min(sessions.size(),contents.size());
        const std::size_t independent=game_clusters.size()+independent_training;const double independence=independent==0?0.0:0.5+0.5*(1.0-std::exp(-static_cast<double>(independent)/3.0));
        state.confidence=bounded(amount*independence);state.evidence_count=signals.size();state.game_evidence_count=game_count;state.training_evidence_count=training_count;
        state.independent_game_count=game_clusters.size();state.independent_training_session_count=independent_training;state.distinct_training_content_count=contents.size();
        state.recognition_evidence_count=recognition;state.calculation_evidence_count=calculation;state.execution_evidence_count=execution;
        state.recent_performance=recent.performance;state.historical_performance=historical.performance;state.last_observed_at_ms=last;
        state.model_version=config_.model_version;state.mapping_version=mapping_.version();for(const auto& signal:signals)state.supporting_evidence_ids.push_back(signal.evidence_id);
        std::sort(state.supporting_evidence_ids.begin(),state.supporting_evidence_ids.end());state.supporting_evidence_ids.erase(
            std::unique(state.supporting_evidence_ids.begin(),state.supporting_evidence_ids.end()),state.supporting_evidence_ids.end());
        if(recent.observation_count>=config_.minimum_trend_observations&&historical.observation_count>=config_.minimum_trend_observations){
            const double delta=*recent.performance-*historical.performance;if(delta>config_.trend_threshold)state.trend=SkillTrend::Improving;
            else if(delta<-config_.trend_threshold)state.trend=SkillTrend::Declining;else state.trend=SkillTrend::Stable;}
        snapshot.skills.push_back(std::move(state));}
    snapshot.snapshot_id=stable_snapshot_id(snapshot);if(error)error->clear();return snapshot;
}

bool PlayerModel::accepts(const ModelSnapshot& snapshot) const {return snapshot.is_compatible(config_.model_version,graph_.version(),mapping_.version(),
    config_.fingerprint(),training_policy_.config().version,training_policy_.config().fingerprint());}

} // namespace chess_coach::player
