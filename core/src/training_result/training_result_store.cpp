#include "chess_coach/training_result/training_result_store.h"

#include <algorithm>
#include <fstream>

namespace chess_coach::training_result {

bool MemoryTrainingResultStore::append(const TrainingResult& result,std::string* error) {
    std::string validation_error;auto canonical=deserialize_training_result(serialize(result),&validation_error);
    if(!canonical||*canonical!=result){if(error)*error=validation_error.empty()?"training result is not canonical":validation_error;return false;}
    std::lock_guard lock(mutex_);const auto found=std::find_if(results_.begin(),results_.end(),[&result](const auto& value){return value.result_id()==result.result_id();});
    if(found!=results_.end()){if(*found==result){if(error)error->clear();return true;}
        if(error)*error="conflicting training result ID";return false;}results_.push_back(result);if(error)error->clear();return true;
}

std::optional<TrainingResult> MemoryTrainingResultStore::get(std::string_view id) const {
    std::lock_guard lock(mutex_);
    const auto found=std::find_if(results_.begin(),results_.end(),[id](const auto& value){return value.result_id()==id;});
    return found==results_.end()?std::nullopt:std::optional<TrainingResult>(*found);
}

std::vector<TrainingResult> MemoryTrainingResultStore::for_player(std::string_view player) const {
    std::lock_guard lock(mutex_);
    std::vector<const TrainingResult*> ordered;for(const auto& value:results_)if(value.player_id()==player)ordered.push_back(&value);
    std::sort(ordered.begin(),ordered.end(),[](const auto* a,const auto* b){return a->completed_at_ms()!=b->completed_at_ms()?a->completed_at_ms()<b->completed_at_ms():a->result_id()<b->result_id();});
    std::vector<TrainingResult> values;values.reserve(ordered.size());for(const auto* value:ordered)values.push_back(*value);return values;
}

std::size_t MemoryTrainingResultStore::size() const {std::lock_guard lock(mutex_);return results_.size();}

FileTrainingResultStore::FileTrainingResultStore(std::filesystem::path path,std::string* error):path_(std::move(path)) {
    std::ifstream input(path_);if(!input){if(std::filesystem::exists(path_)){if(error)*error="cannot read training result store";}else if(error)error->clear();return;}
    std::string line;while(std::getline(input,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty())continue;
        std::string decode_error;auto result=deserialize_training_result(line,&decode_error);if(!result||!memory_.append(*result,&decode_error)){if(error)*error=decode_error;return;}}
    if(error)error->clear();
}

bool FileTrainingResultStore::append(const TrainingResult& result,std::string* error) {
    std::lock_guard lock(mutex_);
    std::string validation_error;auto canonical=deserialize_training_result(serialize(result),&validation_error);
    if(!canonical||*canonical!=result){if(error)*error=validation_error.empty()?"training result is not canonical":validation_error;return false;}
    const auto existing=memory_.get(result.result_id());if(existing){if(*existing==result){if(error)error->clear();return true;}
        if(error)*error="conflicting training result ID";return false;}
    std::ofstream output(path_,std::ios::app);if(!output){if(error)*error="cannot append training result store";return false;}
    output<<serialize(result)<<'\n';output.flush();if(!output){if(error)*error="cannot write training result store";return false;}
    return memory_.append(result,error);
}
std::optional<TrainingResult> FileTrainingResultStore::get(std::string_view id) const{return memory_.get(id);}
std::vector<TrainingResult> FileTrainingResultStore::for_player(std::string_view id) const{return memory_.for_player(id);}
std::size_t FileTrainingResultStore::size() const {return memory_.size();}

} // namespace chess_coach::training_result
