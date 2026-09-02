#include "chess_coach/player/training_evidence_policy.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>
#include <utility>

namespace chess_coach::player {
namespace {

double capability_weight(training_result::TrainingCapability capability,
                         const TrainingEvidencePolicyConfig& config) {
    using training_result::TrainingCapability;
    switch(capability){
    case TrainingCapability::Recognition:return config.recognition_weight;
    case TrainingCapability::Calculation:return config.calculation_weight;
    case TrainingCapability::DecisionExecution:return config.execution_weight;
    }
    return 0.0;
}

double difficulty_information(training::TrainingDifficulty difficulty,bool solved) {
    const double level=static_cast<double>(static_cast<int>(difficulty)-1)/4.0;
    return solved?0.55+0.45*level:1.0-0.45*level;
}

} // namespace

std::string TrainingEvidencePolicyConfig::fingerprint() const {
    std::ostringstream out;out<<std::setprecision(std::numeric_limits<double>::max_digits10)
        <<"version="<<version<<";base="<<base_weight<<";recognition="<<recognition_weight
        <<";calculation="<<calculation_weight<<";execution="<<execution_weight
        <<";accepted="<<accepted_move_factor<<";retry="<<retry_penalty
        <<";hint="<<hint_penalty<<";abandoned="<<abandoned_weight;return out.str();
}

bool TrainingEvidencePolicyConfig::validate(std::string* error) const {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    if(version!="training-evidence-policy/1.0")return fail("unsupported training evidence policy version");
    if(!(base_weight>0.0&&base_weight<=1.0)||!(recognition_weight>0.0&&recognition_weight<=1.0)||
       !(calculation_weight>0.0&&calculation_weight<=1.0)||!(execution_weight>0.0&&execution_weight<=1.0)||
       !(accepted_move_factor>0.0&&accepted_move_factor<=1.0)||!std::isfinite(retry_penalty)||
       !std::isfinite(hint_penalty)||retry_penalty<0.0||hint_penalty<0.0||
       !(abandoned_weight>0.0&&abandoned_weight<=1.0))return fail("training evidence policy weight is invalid");
    if(error)error->clear();return true;
}

std::optional<InterpretedTrainingSignal> TrainingEvidencePolicy::interpret(
    const training_result::TrainingLearningEvidence& evidence,std::string* error) const {
    auto fail=[error](std::string message)->std::optional<InterpretedTrainingSignal>{if(error)*error=std::move(message);return std::nullopt;};
    std::string validation_error;if(!config_.validate(&validation_error))return fail(validation_error);
    auto canonical=training_result::deserialize_learning_evidence(training_result::serialize(evidence),&validation_error);
    if(!canonical||*canonical!=evidence)return fail(validation_error.empty()?"training evidence is not canonical":validation_error);
    const bool solved=evidence.solved();double reliability=config_.base_weight*
        capability_weight(evidence.capability(),config_)*difficulty_information(evidence.difficulty(),solved);
    if(solved){
        reliability/=1.0+config_.retry_penalty*static_cast<double>(evidence.attempt_count()-1)+
            config_.hint_penalty*static_cast<double>(evidence.hints_used());
        if(!evidence.exact_solution())reliability*=config_.accepted_move_factor;
    }else if(evidence.outcome()==training_result::TrainingOutcome::Abandoned){
        reliability*=config_.abandoned_weight;
    }
    // Timing has no calibrated task baseline in 1.1, so it affects only observation
    // reliability through active engagement; it never becomes a speed/skill claim.
    if(evidence.elapsed_time_ms()>0){
        const double engagement=std::clamp(static_cast<double>(evidence.active_time_ms())/
                                           static_cast<double>(evidence.elapsed_time_ms()),0.0,1.0);
        reliability*=0.5+0.5*engagement;
    }
    InterpretedTrainingSignal signal{evidence.skill(),evidence.capability(),
        std::clamp(reliability,0.0,1.0),solved?1.0:0.0};
    if(error)error->clear();return signal;
}

} // namespace chess_coach::player
