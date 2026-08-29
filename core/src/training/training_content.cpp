#include "chess_coach/training/training_content.h"

#include "chess_coach/chess_core.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <iomanip>
#include <set>
#include <sstream>

namespace chess_coach::training {
namespace {

std::uint64_t fnv64(std::string_view value,std::uint64_t seed) {
    std::uint64_t hash=seed;for(const unsigned char byte:value){hash^=byte;hash*=1099511628211ULL;}
    return hash;
}

std::string digest128(std::string_view value) {
    const auto first=fnv64(value,14695981039346656037ULL);
    const auto second=fnv64(value,1099511628211ULL^first);
    std::ostringstream out;out<<"tc1_"<<std::hex<<std::setfill('0')
                              <<std::setw(16)<<first<<std::setw(16)<<second;
    return out.str();
}

std::vector<std::string> semantic_tokens(const TrainingContent& content) {
    std::vector<std::string> tokens{
        content.content_version,content.fen,std::to_string(static_cast<int>(content.skill)),
        std::to_string(static_cast<int>(content.task_type)),
        std::to_string(static_cast<int>(content.difficulty)),
        std::to_string(content.solution_moves.size())};
    tokens.insert(tokens.end(),content.solution_moves.begin(),content.solution_moves.end());
    tokens.push_back(std::to_string(content.acceptable_moves.size()));
    tokens.insert(tokens.end(),content.acceptable_moves.begin(),content.acceptable_moves.end());
    tokens.push_back(content.explanation_reference);
    tokens.push_back(std::to_string(static_cast<int>(content.source.kind)));
    tokens.push_back(content.source.source_id);tokens.push_back(content.source.source_version);
    tokens.push_back(std::to_string(content.metadata.size()));
    for(const auto& [key,value]:content.metadata){tokens.push_back(key);tokens.push_back(value);}
    return tokens;
}

std::string canonical_payload(const TrainingContent& content) {
    std::string result;
    for(const auto& token:semantic_tokens(content)){
        result+=std::to_string(token.size());result.push_back(':');result+=token;
    }
    return result;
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
        if(end==std::string_view::npos)break;begin=end+1;}
    return output;
}

template<class Integer>
bool parse_integer(std::string_view token,Integer& value) {
    const auto parsed=std::from_chars(token.data(),token.data()+token.size(),value);
    return parsed.ec==std::errc{}&&parsed.ptr==token.data()+token.size();
}

} // namespace

std::string stable_training_content_id(const TrainingContent& content) {
    return digest128(canonical_payload(content));
}

bool validate_training_content(const TrainingContent& content,std::string* error) {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    if(content.content_version!="training-content/1.0")return fail("unsupported training content version");
    if(!player::skill_definition(content.skill))return fail("training content skill is invalid");
    if(content.task_type<TrainingTaskType::FindBestMove||
       content.task_type>TrainingTaskType::CalculateSequence||
       content.difficulty<TrainingDifficulty::Foundation||
       content.difficulty>TrainingDifficulty::Expert)return fail("training content enum is invalid");
    if(content.source.kind<TrainingContentSourceKind::Bundled||
       content.source.kind>TrainingContentSourceKind::PlayerDerived||
       content.source.source_id.empty()||content.source.source_version.empty())
        return fail("training content source is incomplete");
    if(content.explanation_reference.empty())return fail("training explanation reference is empty");
    if(content.solution_moves.empty()||content.solution_moves.size()>64||
       content.acceptable_moves.empty()||content.acceptable_moves.size()>64)
        return fail("training solution size is invalid");
    if(!std::is_sorted(content.acceptable_moves.begin(),content.acceptable_moves.end())||
       std::adjacent_find(content.acceptable_moves.begin(),content.acceptable_moves.end())!=
           content.acceptable_moves.end())return fail("acceptable moves are not canonical");
    std::string position_error;auto initial=Position::from_fen(content.fen,&position_error);
    if(!initial||initial->to_fen()!=content.fen)return fail("training FEN is invalid or non-canonical");
    for(const auto& acceptable:content.acceptable_moves){
        auto move=Position::move_from_uci(acceptable);Position copy=*initial;
        if(!move||!copy.apply(*move))return fail("acceptable training move is illegal");
    }
    Position line=*initial;
    for(const auto& move_text:content.solution_moves){
        auto move=Position::move_from_uci(move_text);
        if(!move||!line.apply(*move))return fail("training solution contains an illegal move");
    }
    if(!std::binary_search(content.acceptable_moves.begin(),content.acceptable_moves.end(),
                           content.solution_moves.front()))
        return fail("solution first move is not acceptable");
    for(const auto& [key,value]:content.metadata){
        static_cast<void>(value);if(key.empty())return fail("training metadata key is empty");
    }
    if(content.content_id.size()!=36||!content.content_id.starts_with("tc1_")||
       content.content_id!=stable_training_content_id(content))
        return fail("training content ID is not canonical");
    if(error)error->clear();return true;
}

std::string serialize(const TrainingContent& content) {
    std::string output="TC1|"+hex_encode(content.content_id);
    for(const auto& token:semantic_tokens(content)){output.push_back('|');output+=hex_encode(token);}
    return output;
}

std::optional<TrainingContent> deserialize_training_content(std::string_view encoded,std::string* error) {
    auto fail=[error](std::string message)->std::optional<TrainingContent>{
        if(error)*error=std::move(message);return std::nullopt;};
    const auto encoded_tokens=split(encoded);
    if(encoded_tokens.size()<8||encoded_tokens.front()!="TC1")return fail("unsupported training content format");
    std::vector<std::string> tokens;tokens.reserve(encoded_tokens.size()-1);
    for(std::size_t index=1;index<encoded_tokens.size();++index){auto token=hex_decode(encoded_tokens[index]);
        if(!token)return fail("invalid training content token");tokens.push_back(std::move(*token));}
    std::size_t cursor=0;auto next=[&]()->const std::string*{
        if(cursor>=tokens.size())return nullptr;return &tokens[cursor++];};
    TrainingContent content;const auto* id=next();const auto* version=next();const auto* fen=next();
    const auto* skill_token=next();const auto* task_token=next();const auto* difficulty_token=next();
    int skill=0,task=0,difficulty=0;
    if(!id||!version||!fen||!skill_token||!task_token||!difficulty_token||
       !parse_integer(*skill_token,skill)||!parse_integer(*task_token,task)||
       !parse_integer(*difficulty_token,difficulty))return fail("invalid training content header");
    content.content_id=*id;content.content_version=*version;content.fen=*fen;
    content.skill=static_cast<player::SkillId>(skill);content.task_type=static_cast<TrainingTaskType>(task);
    content.difficulty=static_cast<TrainingDifficulty>(difficulty);
    const auto* solution_count_token=next();std::size_t solution_count=0;
    if(!solution_count_token||!parse_integer(*solution_count_token,solution_count)||solution_count>64)
        return fail("invalid solution count");
    for(std::size_t index=0;index<solution_count;++index){const auto* token=next();
        if(!token)return fail("missing solution move");content.solution_moves.push_back(*token);}
    const auto* acceptable_count_token=next();std::size_t acceptable_count=0;
    if(!acceptable_count_token||!parse_integer(*acceptable_count_token,acceptable_count)||acceptable_count>64)
        return fail("invalid acceptable move count");
    for(std::size_t index=0;index<acceptable_count;++index){const auto* token=next();
        if(!token)return fail("missing acceptable move");content.acceptable_moves.push_back(*token);}
    const auto* explanation=next();const auto* source_kind_token=next();const auto* source_id=next();
    const auto* source_version=next();int source_kind=0;
    if(!explanation||!source_kind_token||!source_id||!source_version||
       !parse_integer(*source_kind_token,source_kind))return fail("invalid content source");
    content.explanation_reference=*explanation;
    content.source={static_cast<TrainingContentSourceKind>(source_kind),*source_id,*source_version};
    const auto* metadata_count_token=next();std::size_t metadata_count=0;
    if(!metadata_count_token||!parse_integer(*metadata_count_token,metadata_count)||metadata_count>256)
        return fail("invalid metadata count");
    for(std::size_t index=0;index<metadata_count;++index){const auto* key=next();const auto* value=next();
        if(!key||!value||!content.metadata.emplace(*key,*value).second)return fail("invalid training metadata");}
    if(cursor!=tokens.size())return fail("trailing training content data");
    std::string validation_error;if(!validate_training_content(content,&validation_error))return fail(validation_error);
    if(error)error->clear();return content;
}

} // namespace chess_coach::training
