#include "chess_coach/training/training_catalog.h"

#include <algorithm>
#include <fstream>
#include <set>

namespace chess_coach::training {

MemoryTrainingContentCatalog::MemoryTrainingContentCatalog(
    std::vector<TrainingContent> content,std::string version,std::string initial_error)
    :version_(std::move(version)),content_(std::move(content)),error_(std::move(initial_error)){
    if(!error_.empty())return;
    if(version_.empty()){error_="training catalog version is empty";return;}
    std::set<std::string> identifiers;
    for(const auto& item:content_){
        if(!validate_training_content(item,&error_))return;
        if(!identifiers.insert(item.content_id).second){error_="duplicate training content ID";return;}
    }
    std::sort(content_.begin(),content_.end(),[](const auto& left,const auto& right){
        if(left.skill!=right.skill)return left.skill<right.skill;
        if(left.difficulty!=right.difficulty)return left.difficulty<right.difficulty;
        return left.content_id<right.content_id;
    });
}

std::vector<TrainingContent> MemoryTrainingContentCatalog::all() const {
    return valid()?content_:std::vector<TrainingContent>{};
}

std::vector<TrainingContent> MemoryTrainingContentCatalog::for_skill(player::SkillId skill) const {
    std::vector<TrainingContent> result;
    if(!valid())return result;
    for(const auto& item:content_)if(item.skill==skill)result.push_back(item);
    return result;
}

std::optional<TrainingContent> MemoryTrainingContentCatalog::find(std::string_view content_id) const {
    if(!valid())return std::nullopt;
    const auto found=std::find_if(content_.begin(),content_.end(),
        [content_id](const auto& item){return item.content_id==content_id;});
    if(found==content_.end())return std::nullopt;return *found;
}

MemoryTrainingContentCatalog FileTrainingContentCatalog::load(
    const std::filesystem::path& path,std::string version) {
    std::ifstream input(path);
    if(!input)return MemoryTrainingContentCatalog({},std::move(version),"cannot open training catalog");
    std::vector<TrainingContent> content;std::string line;std::size_t line_number=0;
    while(std::getline(input,line)){
        ++line_number;if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line.empty())continue;
        std::string error;auto item=deserialize_training_content(line,&error);
        if(!item)return MemoryTrainingContentCatalog({},std::move(version),
            "invalid training content at line "+std::to_string(line_number)+": "+error);
        content.push_back(std::move(*item));
    }
    if(input.bad())return MemoryTrainingContentCatalog({},std::move(version),"cannot read training catalog");
    return MemoryTrainingContentCatalog(std::move(content),std::move(version));
}

FileTrainingContentCatalog::FileTrainingContentCatalog(const std::filesystem::path& path,
                                                       std::string version)
    :memory_(load(path,std::move(version))){}

} // namespace chess_coach::training
