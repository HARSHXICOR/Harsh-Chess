#include "chess_coach/player_evidence/store.h"

#include <algorithm>
#include <fstream>

namespace chess_coach::player_evidence {
namespace {

bool valid_identity(const PlayerEvidence& evidence) {
    const auto& source=evidence.source();
    const std::string source_key=source.game_hash+"|"+source.engine_identity+"|"+source.engine_config+"|"+
        source.game_analyzer_version+"|"+source.diagnosis_report_version;
    return evidence.evidence_id()==stable_evidence_id(evidence.schema_version(),evidence.player_id(),evidence.game_id(),
        evidence.move_index(),evidence.timestamp_ms(),evidence.diagnosis_type(),evidence.role(),
        source.conclusion_index,source.diagnosis_version,source_key);
}

std::vector<PlayerEvidence> player_entries(const std::unordered_map<std::string,PlayerEvidence>& entries,
                                           std::string_view player_id) {
    std::vector<const PlayerEvidence*> matching;
    for(const auto& [id,evidence]:entries){(void)id;if(evidence.player_id()==player_id)matching.push_back(&evidence);}
    std::sort(matching.begin(),matching.end(),[](const PlayerEvidence* left,const PlayerEvidence* right){
        if(left->timestamp_ms()!=right->timestamp_ms())return left->timestamp_ms()<right->timestamp_ms();
        if(left->game_id()!=right->game_id())return left->game_id()<right->game_id();
        if(left->move_index()!=right->move_index())return left->move_index()<right->move_index();
        return left->evidence_id()<right->evidence_id();
    });
    std::vector<PlayerEvidence> result;result.reserve(matching.size());
    for(const PlayerEvidence* evidence:matching)result.push_back(*evidence);
    return result;
}

} // namespace

bool MemoryPlayerEvidenceStore::append(const PlayerEvidence& evidence,std::string* error){
    if(error)error->clear();if(!valid_identity(evidence)){if(error)*error="evidence ID does not match canonical identity";return false;}
    std::lock_guard lock(mutex_);
    auto found=entries_.find(evidence.evidence_id());
    if(found!=entries_.end()){
        if(found->second==evidence)return true;
        if(error)*error="evidence ID collision with different immutable payload";return false;
    }
    entries_.emplace(evidence.evidence_id(),evidence);return true;
}

std::optional<PlayerEvidence> MemoryPlayerEvidenceStore::get(std::string_view id)const{
    std::lock_guard lock(mutex_);auto found=entries_.find(std::string(id));
    return found==entries_.end()?std::nullopt:std::optional<PlayerEvidence>(found->second);
}

std::vector<PlayerEvidence> MemoryPlayerEvidenceStore::for_player(std::string_view player)const{
    std::lock_guard lock(mutex_);return player_entries(entries_,player);
}

std::size_t MemoryPlayerEvidenceStore::size()const{std::lock_guard lock(mutex_);return entries_.size();}

FilePlayerEvidenceStore::FilePlayerEvidenceStore(std::filesystem::path path,std::string* error):path_(std::move(path)){load(error);}

void FilePlayerEvidenceStore::load(std::string* error){
    if(error)error->clear();std::lock_guard lock(mutex_);if(!std::filesystem::exists(path_))return;
    std::ifstream input(path_);if(!input){if(error)*error="unable to open player evidence store: "+path_.string();return;}
    std::string line;std::size_t invalid=0;
    while(std::getline(input,line)){
        std::string parse_error;auto evidence=deserialize(line,&parse_error);
        if(!evidence){++invalid;continue;}
        auto found=entries_.find(evidence->evidence_id());
        if(found==entries_.end())entries_.emplace(evidence->evidence_id(),*evidence);
        else if(!(found->second==*evidence))++invalid;
    }
    if(!input.eof()&&error)*error="unable to read player evidence store: "+path_.string();
    else if(invalid>0&&error)*error="ignored "+std::to_string(invalid)+" invalid player evidence record(s)";
}

bool FilePlayerEvidenceStore::append(const PlayerEvidence& evidence,std::string* error){
    if(error)error->clear();if(!valid_identity(evidence)){if(error)*error="evidence ID does not match canonical identity";return false;}
    std::lock_guard lock(mutex_);
    auto found=entries_.find(evidence.evidence_id());
    if(found!=entries_.end()){
        if(found->second==evidence)return true;
        if(error)*error="evidence ID collision with different immutable payload";return false;
    }
    if(!path_.parent_path().empty()){
        std::error_code directory_error;std::filesystem::create_directories(path_.parent_path(),directory_error);
        if(directory_error){if(error)*error="unable to create player evidence directory: "+directory_error.message();return false;}
    }
    std::ofstream output(path_,std::ios::app);
    if(!output||!(output<<serialize(evidence)<<'\n')||!output.flush()){
        if(error)*error="unable to persist player evidence: "+path_.string();return false;
    }
    entries_.emplace(evidence.evidence_id(),evidence);return true;
}

std::optional<PlayerEvidence> FilePlayerEvidenceStore::get(std::string_view id)const{
    std::lock_guard lock(mutex_);auto found=entries_.find(std::string(id));
    return found==entries_.end()?std::nullopt:std::optional<PlayerEvidence>(found->second);
}

std::vector<PlayerEvidence> FilePlayerEvidenceStore::for_player(std::string_view player)const{
    std::lock_guard lock(mutex_);return player_entries(entries_,player);
}

std::size_t FilePlayerEvidenceStore::size()const{std::lock_guard lock(mutex_);return entries_.size();}

} // namespace chess_coach::player_evidence
