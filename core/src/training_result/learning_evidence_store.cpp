#include "chess_coach/training_result/learning_evidence_store.h"

#include <algorithm>
#include <fstream>

namespace chess_coach::training_result {

bool MemoryTrainingLearningEvidenceStore::append(const TrainingLearningEvidence& evidence,std::string* error) {
    std::string validation_error;auto canonical=deserialize_learning_evidence(serialize(evidence),&validation_error);
    if(!canonical||*canonical!=evidence){if(error)*error=validation_error.empty()?"learning evidence is not canonical":validation_error;return false;}
    std::lock_guard lock(mutex_);const auto found=std::find_if(evidence_.begin(),evidence_.end(),[&evidence](const auto& value){return value.evidence_id()==evidence.evidence_id();});
    if(found!=evidence_.end()){if(*found==evidence){if(error)error->clear();return true;}
        if(error)*error="conflicting learning evidence ID";return false;}evidence_.push_back(evidence);if(error)error->clear();return true;
}

std::optional<TrainingLearningEvidence> MemoryTrainingLearningEvidenceStore::get(std::string_view id) const {
    std::lock_guard lock(mutex_);
    const auto found=std::find_if(evidence_.begin(),evidence_.end(),[id](const auto& value){return value.evidence_id()==id;});
    return found==evidence_.end()?std::nullopt:std::optional<TrainingLearningEvidence>(*found);
}

std::vector<TrainingLearningEvidence> MemoryTrainingLearningEvidenceStore::for_player(std::string_view player) const {
    std::lock_guard lock(mutex_);
    std::vector<const TrainingLearningEvidence*> ordered;for(const auto& value:evidence_)if(value.player_id()==player)ordered.push_back(&value);
    std::sort(ordered.begin(),ordered.end(),[](const auto* a,const auto* b){return a->observed_at_ms()!=b->observed_at_ms()?a->observed_at_ms()<b->observed_at_ms():a->evidence_id()<b->evidence_id();});
    std::vector<TrainingLearningEvidence> values;values.reserve(ordered.size());for(const auto* value:ordered)values.push_back(*value);return values;
}

std::size_t MemoryTrainingLearningEvidenceStore::size() const {std::lock_guard lock(mutex_);return evidence_.size();}

FileTrainingLearningEvidenceStore::FileTrainingLearningEvidenceStore(std::filesystem::path path,std::string* error):path_(std::move(path)) {
    std::ifstream input(path_);if(!input){if(std::filesystem::exists(path_)){if(error)*error="cannot read learning evidence store";}else if(error)error->clear();return;}
    std::string line;while(std::getline(input,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty())continue;
        std::string decode_error;auto evidence=deserialize_learning_evidence(line,&decode_error);if(!evidence||!memory_.append(*evidence,&decode_error)){if(error)*error=decode_error;return;}}
    if(error)error->clear();
}

bool FileTrainingLearningEvidenceStore::append(const TrainingLearningEvidence& evidence,std::string* error) {
    std::lock_guard lock(mutex_);
    std::string validation_error;auto canonical=deserialize_learning_evidence(serialize(evidence),&validation_error);
    if(!canonical||*canonical!=evidence){if(error)*error=validation_error.empty()?"learning evidence is not canonical":validation_error;return false;}
    const auto existing=memory_.get(evidence.evidence_id());if(existing){if(*existing==evidence){if(error)error->clear();return true;}
        if(error)*error="conflicting learning evidence ID";return false;}
    std::ofstream output(path_,std::ios::app);if(!output){if(error)*error="cannot append learning evidence store";return false;}
    output<<serialize(evidence)<<'\n';output.flush();if(!output){if(error)*error="cannot write learning evidence store";return false;}
    return memory_.append(evidence,error);
}
std::optional<TrainingLearningEvidence> FileTrainingLearningEvidenceStore::get(std::string_view id) const{return memory_.get(id);}
std::vector<TrainingLearningEvidence> FileTrainingLearningEvidenceStore::for_player(std::string_view id) const{return memory_.for_player(id);}
std::size_t FileTrainingLearningEvidenceStore::size() const {return memory_.size();}

} // namespace chess_coach::training_result
