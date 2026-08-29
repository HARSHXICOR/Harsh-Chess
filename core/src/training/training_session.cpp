#include "chess_coach/training/training_session.h"

#include "chess_coach/player/skill.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <iomanip>
#include <set>
#include <sstream>

namespace chess_coach::training {
namespace {

std::uint64_t fnv64(std::string_view value,std::uint64_t seed) {
    for(const unsigned char byte:value){seed^=byte;seed*=1099511628211ULL;}return seed;
}

std::string digest128(std::string_view value) {
    const auto first=fnv64(value,14695981039346656037ULL);
    const auto second=fnv64(value,1099511628211ULL^first);
    std::ostringstream out;out<<"ts1_"<<std::hex<<std::setfill('0')
                              <<std::setw(16)<<first<<std::setw(16)<<second;
    return out.str();
}

std::vector<std::string> seed_tokens(const TrainingSession& session) {
    std::vector<std::string> tokens{
        session.session_version,session.player_id,std::to_string(static_cast<int>(session.primary_objective)),
        std::to_string(session.secondary_objectives.size())};
    for(const auto skill:session.secondary_objectives)tokens.push_back(std::to_string(static_cast<int>(skill)));
    tokens.push_back(std::to_string(session.target_duration_minutes));
    tokens.push_back(std::to_string(session.generated_at_ms));tokens.push_back(session.coaching_decision_id);
    tokens.push_back(session.model_snapshot_id);tokens.push_back(session.model_version);
    tokens.push_back(session.taxonomy_version);tokens.push_back(session.mapping_version);
    tokens.push_back(session.coaching_policy_version);tokens.push_back(session.training_engine_version);
    tokens.push_back(session.training_config_fingerprint);tokens.push_back(session.catalog_version);
    return tokens;
}

std::vector<std::string> semantic_tokens(const TrainingSession& session) {
    auto tokens=seed_tokens(session);tokens.push_back(std::to_string(session.exercises.size()));
    for(const auto& exercise:session.exercises){tokens.push_back(exercise.exercise_id);
        tokens.push_back(std::to_string(exercise.ordinal));tokens.push_back(serialize(exercise.content));}
    return tokens;
}

std::string canonical(const std::vector<std::string>& tokens) {
    std::string result;for(const auto& token:tokens){result+=std::to_string(token.size());
        result.push_back(':');result+=token;}return result;
}

std::string hex_encode(std::string_view value) {
    static constexpr char digits[]="0123456789abcdef";std::string output;output.reserve(value.size()*2);
    for(const unsigned char byte:value){output.push_back(digits[byte>>4]);output.push_back(digits[byte&15]);}
    return output;
}

std::optional<std::string> hex_decode(std::string_view value) {
    if(value.size()%2)return std::nullopt;
    auto nibble=[](char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;
        if(c>='A'&&c<='F')return c-'A'+10;return -1;};
    std::string output;output.reserve(value.size()/2);
    for(std::size_t index=0;index<value.size();index+=2){const int high=nibble(value[index]),low=nibble(value[index+1]);
        if(high<0||low<0)return std::nullopt;output.push_back(static_cast<char>((high<<4)|low));}
    return output;
}

std::vector<std::string_view> split(std::string_view value) {
    std::vector<std::string_view> output;std::size_t begin=0;
    while(begin<=value.size()){const auto end=value.find('|',begin);
        output.push_back(value.substr(begin,end==std::string_view::npos?value.size()-begin:end-begin));
        if(end==std::string_view::npos)break;begin=end+1;}return output;
}

template<class Integer>
bool parse_integer(std::string_view token,Integer& value) {
    const auto parsed=std::from_chars(token.data(),token.data()+token.size(),value);
    return parsed.ec==std::errc{}&&parsed.ptr==token.data()+token.size();
}

bool valid_skill(int skill) {
    return skill>=static_cast<int>(player::SkillId::ThreatRecognition)&&
        skill<=static_cast<int>(player::SkillId::PawnStructure)&&
        player::skill_definition(static_cast<player::SkillId>(skill));
}

} // namespace

std::string training_session_identity_seed(const TrainingSession& session) {
    return canonical(seed_tokens(session));
}

std::string stable_training_session_id(const TrainingSession& session) {
    return digest128(canonical(semantic_tokens(session)));
}

std::string serialize(const TrainingSession& session) {
    std::string output="TS1|"+hex_encode(session.session_id);
    for(const auto& token:semantic_tokens(session)){output.push_back('|');output+=hex_encode(token);}
    return output;
}

std::optional<TrainingSession> deserialize_training_session(std::string_view encoded,std::string* error) {
    auto fail=[error](std::string message)->std::optional<TrainingSession>{
        if(error)*error=std::move(message);return std::nullopt;};
    const auto encoded_tokens=split(encoded);
    if(encoded_tokens.size()<18||encoded_tokens.front()!="TS1")return fail("unsupported training session format");
    std::vector<std::string> tokens;tokens.reserve(encoded_tokens.size()-1);
    for(std::size_t index=1;index<encoded_tokens.size();++index){auto token=hex_decode(encoded_tokens[index]);
        if(!token)return fail("invalid training session token");tokens.push_back(std::move(*token));}
    std::size_t cursor=0;auto next=[&]()->const std::string*{
        if(cursor>=tokens.size())return nullptr;return &tokens[cursor++];};
    TrainingSession session;const auto* id=next();const auto* version=next();const auto* player_id=next();
    const auto* primary_token=next();const auto* secondary_count_token=next();
    int primary=0;std::size_t secondary_count=0;
    if(!id||!version||!player_id||!primary_token||!secondary_count_token||
       !parse_integer(*primary_token,primary)||!valid_skill(primary)||
       !parse_integer(*secondary_count_token,secondary_count)||secondary_count>32)
        return fail("invalid training session header");
    session.session_id=*id;session.session_version=*version;session.player_id=*player_id;
    session.primary_objective=static_cast<player::SkillId>(primary);
    std::set<player::SkillId> objectives{session.primary_objective};
    for(std::size_t index=0;index<secondary_count;++index){const auto* token=next();int skill=0;
        if(!token||!parse_integer(*token,skill)||!valid_skill(skill)||
           !objectives.insert(static_cast<player::SkillId>(skill)).second)
            return fail("invalid secondary training objective");
        session.secondary_objectives.push_back(static_cast<player::SkillId>(skill));}
    const auto* duration=next();const auto* generated=next();
    const auto* decision=next();const auto* model_id=next();const auto* model_version=next();
    const auto* taxonomy=next();const auto* mapping=next();const auto* policy=next();
    const auto* engine=next();const auto* config=next();const auto* catalog=next();
    if(!duration||!generated||!decision||!model_id||!model_version||!taxonomy||!mapping||
       !policy||!engine||!config||!catalog||!parse_integer(*duration,session.target_duration_minutes)||
       !parse_integer(*generated,session.generated_at_ms))return fail("invalid training session provenance");
    session.coaching_decision_id=*decision;session.model_snapshot_id=*model_id;
    session.model_version=*model_version;session.taxonomy_version=*taxonomy;session.mapping_version=*mapping;
    session.coaching_policy_version=*policy;session.training_engine_version=*engine;
    session.training_config_fingerprint=*config;session.catalog_version=*catalog;
    const auto* exercise_count_token=next();std::size_t exercise_count=0;
    if(!exercise_count_token||!parse_integer(*exercise_count_token,exercise_count)||
       exercise_count==0||exercise_count>100)return fail("invalid training exercise count");
    const std::string seed=training_session_identity_seed(session);
    std::set<std::string> exercise_ids,content_ids;bool has_primary=false;
    for(std::size_t index=0;index<exercise_count;++index){const auto* exercise_id=next();
        const auto* ordinal_token=next();const auto* content_token=next();std::size_t ordinal=0;
        if(!exercise_id||!ordinal_token||!content_token||!parse_integer(*ordinal_token,ordinal)||ordinal!=index)
            return fail("invalid training exercise identity");
        std::string content_error;auto content=deserialize_training_content(*content_token,&content_error);
        if(!content)return fail(content_error);
        if(!objectives.contains(content->skill)||!exercise_ids.insert(*exercise_id).second||
           !content_ids.insert(content->content_id).second||
           *exercise_id!=stable_training_exercise_id(seed,ordinal,content->content_id))
            return fail("non-canonical training exercise");
        if(content->skill==session.primary_objective)has_primary=true;
        session.exercises.push_back({*exercise_id,ordinal,std::move(*content)});
    }
    if(cursor!=tokens.size())return fail("trailing training session data");
    if(session.session_version!="training-session/1.0"||session.player_id.empty()||
       session.target_duration_minutes<=0||session.generated_at_ms<0||!has_primary||
       session.coaching_decision_id.empty()||session.model_snapshot_id.empty()||
       session.model_version.empty()||session.taxonomy_version.empty()||session.mapping_version.empty()||
       session.coaching_policy_version.empty()||session.training_engine_version.empty()||
       session.training_config_fingerprint.empty()||session.catalog_version.empty()||
       session.session_id.size()!=36||!session.session_id.starts_with("ts1_")||
       session.session_id!=stable_training_session_id(session))
        return fail("training session is outside its domain");
    if(error)error->clear();return session;
}

} // namespace chess_coach::training
