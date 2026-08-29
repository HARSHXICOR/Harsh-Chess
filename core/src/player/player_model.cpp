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
    using diagnosis::DiagnosisSeverity;
    switch(severity){
    case DiagnosisSeverity::None:return 0.0;
    case DiagnosisSeverity::Minor:return 0.35;
    case DiagnosisSeverity::Moderate:return 0.55;
    case DiagnosisSeverity::Major:return 0.8;
    case DiagnosisSeverity::Critical:return 1.0;
    }
    return 0.0;
}

double bounded(double value) { return std::clamp(value,0.0,1.0); }

struct Signal {
    std::string evidence_id;
    std::string game_id;
    std::int64_t timestamp_ms{0};
    double reliability{0.0};
    double outcome{0.0};
};

struct WindowEstimate {
    std::optional<double> performance;
    double effective_weight{0.0};
    std::size_t observation_count{0};
};

WindowEstimate estimate_window(const std::vector<Signal>& signals,
                               const PlayerModelConfig& config,
                               std::int64_t as_of_timestamp_ms,
                               bool apply_recency,
                               const auto& include) {
    struct Totals { double weight{0.0}; double weighted_outcome{0.0}; };
    std::map<std::string,Totals> games;
    std::size_t count=0;
    for(const auto& signal:signals){
        if(!include(signal))continue;
        double weight=signal.reliability;
        if(apply_recency){
            const double age=static_cast<double>(as_of_timestamp_ms-signal.timestamp_ms);
            weight*=std::exp2(-age/static_cast<double>(config.recency_half_life_ms));
        }
        auto& totals=games[signal.game_id];
        totals.weight+=weight;
        totals.weighted_outcome+=weight*signal.outcome;
        ++count;
    }
    double weight=0.0;
    double weighted_outcome=0.0;
    for(const auto& [game_id,totals]:games){
        static_cast<void>(game_id);
        const double scale=totals.weight>config.per_game_weight_cap?
            config.per_game_weight_cap/totals.weight:1.0;
        weight+=totals.weight*scale;
        weighted_outcome+=totals.weighted_outcome*scale;
    }
    WindowEstimate result;
    result.effective_weight=weight;
    result.observation_count=count;
    if(count>0)
        result.performance=bounded((config.prior_strength*config.neutral_prior+
            weighted_outcome)/(config.prior_strength+weight));
    return result;
}

} // namespace

std::string PlayerModelConfig::fingerprint() const {
    std::ostringstream out;
    out<<std::setprecision(std::numeric_limits<double>::max_digits10)
       <<"half-life="<<recency_half_life_ms
       <<";recent-window="<<recent_window_ms
       <<";neutral-prior="<<neutral_prior
       <<";prior-strength="<<prior_strength
       <<";per-game-cap="<<per_game_weight_cap
       <<";confidence-scale="<<confidence_scale
       <<";trend-threshold="<<trend_threshold
       <<";trend-minimum="<<minimum_trend_observations;
    return out.str();
}

bool PlayerModelConfig::validate(std::string* error) const {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    if(model_version.empty())return fail("player model version is empty");
    if(recency_half_life_ms<=0)return fail("recency half-life must be positive");
    if(recent_window_ms<=0)return fail("recent window must be positive");
    if(!(neutral_prior>=0.0&&neutral_prior<=1.0))return fail("neutral prior is outside [0,1]");
    if(!(prior_strength>0.0))return fail("prior strength must be positive");
    if(!(per_game_weight_cap>0.0))return fail("per-game weight cap must be positive");
    if(!(confidence_scale>0.0))return fail("confidence scale must be positive");
    if(!(trend_threshold>0.0&&trend_threshold<=1.0))return fail("trend threshold is outside (0,1]");
    if(minimum_trend_observations==0)return fail("trend minimum must be positive");
    if(error)error->clear();
    return true;
}

PlayerModel::PlayerModel(PlayerModelConfig config,const SkillGraph& graph,
                         const EvidenceMapping& mapping)
    :config_(std::move(config)),graph_(graph),mapping_(mapping){}

ModelSnapshot PlayerModel::build(
    std::string player_id,std::int64_t as_of_timestamp_ms,
    const std::vector<player_evidence::PlayerEvidence>& evidence,
    std::string* error) const {
    auto fail=[error](std::string message){
        if(error)*error=std::move(message);
        return ModelSnapshot{};
    };
    std::string validation_error;
    if(player_id.empty())return fail("player ID is empty");
    if(as_of_timestamp_ms<0)return fail("as-of timestamp is negative");
    if(!config_.validate(&validation_error))return fail(validation_error);
    if(!graph_.validate(&validation_error))return fail(validation_error);
    if(!mapping_.validate(&validation_error))return fail(validation_error);

    std::map<std::string,const player_evidence::PlayerEvidence*> unique;
    for(const auto& item:evidence){
        if(item.player_id()!=player_id)return fail("evidence belongs to another player");
        if(item.evidence_id().empty()||item.game_id().empty()||item.timestamp_ms()<0)
            return fail("evidence identity or occurrence metadata is incomplete");
        if(item.timestamp_ms()>as_of_timestamp_ms)return fail("evidence occurs after snapshot time");
        if(item.schema_version()!="player-evidence/1.0")
            return fail("unsupported player evidence schema version");
        if(item.diagnosis_type()==diagnosis::DiagnosisType::None||
           item.severity()==diagnosis::DiagnosisSeverity::None)
            return fail("evidence does not contain a diagnosed problem");
        if(!(item.confidence()>=0.0&&item.confidence()<=1.0))
            return fail("evidence confidence is outside [0,1]");
        const auto& source=item.source();
        if(source.diagnosis_version.empty()||source.diagnosis_report_version.empty()||
           source.game_hash.empty()||source.engine_identity.empty()||source.engine_config.empty()||
           source.game_analyzer_version.empty())
            return fail("evidence source provenance is incomplete");
        const std::string source_version_key=source.game_hash+"|"+source.engine_identity+"|"+
            source.engine_config+"|"+source.game_analyzer_version+"|"+source.diagnosis_report_version;
        const std::string canonical_id=player_evidence::stable_evidence_id(
            item.schema_version(),item.player_id(),item.game_id(),item.move_index(),item.timestamp_ms(),
            item.diagnosis_type(),item.role(),source.conclusion_index,source.diagnosis_version,
            source_version_key);
        if(item.evidence_id()!=canonical_id)return fail("evidence ID is not canonical");
        const auto [found,inserted]=unique.emplace(item.evidence_id(),&item);
        if(!inserted&&!(*found->second==item))
            return fail("conflicting evidence shares an ID");
    }

    std::vector<const player_evidence::PlayerEvidence*> ordered;
    ordered.reserve(unique.size());
    for(const auto& [id,item]:unique){static_cast<void>(id);ordered.push_back(item);}
    std::sort(ordered.begin(),ordered.end(),[](const auto* left,const auto* right){
        if(left->timestamp_ms()!=right->timestamp_ms())return left->timestamp_ms()<right->timestamp_ms();
        if(left->game_id()!=right->game_id())return left->game_id()<right->game_id();
        if(left->move_index()!=right->move_index())return left->move_index()<right->move_index();
        return left->evidence_id()<right->evidence_id();
    });

    ModelSnapshot snapshot;
    snapshot.player_id=std::move(player_id);
    snapshot.as_of_timestamp_ms=as_of_timestamp_ms;
    snapshot.model_version=config_.model_version;
    snapshot.taxonomy_version=graph_.version();
    snapshot.mapping_version=mapping_.version();
    snapshot.config_fingerprint=config_.fingerprint();

    std::vector<std::string> source_ids;
    source_ids.reserve(ordered.size());
    for(const auto* item:ordered)source_ids.push_back(item->evidence_id());
    std::sort(source_ids.begin(),source_ids.end());
    snapshot.source_evidence_digest=stable_source_evidence_digest(source_ids);

    for(const auto& definition:skill_definitions_v1()){
        std::vector<Signal> signals;
        std::set<std::string> game_ids;
        std::optional<std::int64_t> last_observed;
        for(const auto* item:ordered){
            for(const auto* rule:mapping_.rules_for(item->diagnosis_type())){
                if(rule->skill!=definition.id)continue;
                const double role_weight=item->role()==player_evidence::EvidenceRole::Primary?1.0:0.75;
                const double reliability=rule->weight*item->confidence()*
                    severity_weight(item->severity())*role_weight;
                if(reliability<=0.0)continue;
                signals.push_back({item->evidence_id(),item->game_id(),item->timestamp_ms(),
                    reliability,rule->direction==MappingDirection::Supports?1.0:0.0});
                game_ids.insert(item->game_id());
                if(!last_observed||item->timestamp_ms()>*last_observed)
                    last_observed=item->timestamp_ms();
            }
        }

        const auto all=estimate_window(signals,config_,as_of_timestamp_ms,true,
            [](const Signal&){return true;});
        const auto recent=estimate_window(signals,config_,as_of_timestamp_ms,false,
            [&](const Signal& signal){
                return as_of_timestamp_ms-signal.timestamp_ms<=config_.recent_window_ms;
            });
        const auto historical=estimate_window(signals,config_,as_of_timestamp_ms,false,
            [&](const Signal& signal){
                return as_of_timestamp_ms-signal.timestamp_ms>config_.recent_window_ms;
            });

        PlayerSkillState state;
        state.skill=definition.id;
        state.estimated_level=all.performance.value_or(config_.neutral_prior);
        const double amount=all.effective_weight/(all.effective_weight+config_.confidence_scale);
        const double independence=game_ids.empty()?0.0:
            0.5+0.5*(1.0-std::exp(-static_cast<double>(game_ids.size())/3.0));
        state.confidence=bounded(amount*independence);
        state.evidence_count=signals.size();
        state.independent_game_count=game_ids.size();
        state.recent_performance=recent.performance;
        state.historical_performance=historical.performance;
        state.last_observed_at_ms=last_observed;
        state.model_version=config_.model_version;
        state.mapping_version=mapping_.version();
        for(const auto& signal:signals)state.supporting_evidence_ids.push_back(signal.evidence_id);
        std::sort(state.supporting_evidence_ids.begin(),state.supporting_evidence_ids.end());
        state.supporting_evidence_ids.erase(
            std::unique(state.supporting_evidence_ids.begin(),state.supporting_evidence_ids.end()),
            state.supporting_evidence_ids.end());

        if(recent.observation_count>=config_.minimum_trend_observations&&
           historical.observation_count>=config_.minimum_trend_observations){
            const double delta=*recent.performance-*historical.performance;
            if(delta>config_.trend_threshold)state.trend=SkillTrend::Improving;
            else if(delta<-config_.trend_threshold)state.trend=SkillTrend::Declining;
            else state.trend=SkillTrend::Stable;
        }
        snapshot.skills.push_back(std::move(state));
    }
    snapshot.snapshot_id=stable_snapshot_id(snapshot);
    if(error)error->clear();
    return snapshot;
}

bool PlayerModel::accepts(const ModelSnapshot& snapshot) const {
    return snapshot.is_compatible(config_.model_version,graph_.version(),mapping_.version(),
                                  config_.fingerprint());
}

} // namespace chess_coach::player
