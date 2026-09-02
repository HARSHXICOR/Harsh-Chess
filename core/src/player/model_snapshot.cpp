#include "chess_coach/player/model_snapshot.h"

#include "chess_coach/player/skill.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>

namespace chess_coach::player {
namespace {

std::uint64_t fnv64(std::string_view value,std::uint64_t seed) {
    std::uint64_t hash=seed;
    for(const unsigned char byte:value){hash^=byte;hash*=1099511628211ULL;}
    return hash;
}

std::string digest128(std::string_view value,std::string_view prefix) {
    const std::uint64_t first=fnv64(value,14695981039346656037ULL);
    const std::uint64_t second=fnv64(value,1099511628211ULL^first);
    std::ostringstream out;
    out<<prefix<<std::hex<<std::setfill('0')<<std::setw(16)<<first<<std::setw(16)<<second;
    return out.str();
}

void append_length_delimited(std::string& target,std::string_view value) {
    target+=std::to_string(value.size());target.push_back(':');target.append(value);
}

std::string hex_encode(std::string_view value) {
    static constexpr char digits[]="0123456789abcdef";
    std::string result;result.reserve(value.size()*2);
    for(const unsigned char byte:value){result.push_back(digits[byte>>4]);result.push_back(digits[byte&15]);}
    return result;
}

std::optional<std::string> hex_decode(std::string_view value) {
    if(value.size()%2!=0)return std::nullopt;
    auto nibble=[](char c)->int{
        if(c>='0'&&c<='9')return c-'0';
        if(c>='a'&&c<='f')return c-'a'+10;
        if(c>='A'&&c<='F')return c-'A'+10;
        return -1;
    };
    std::string result;result.reserve(value.size()/2);
    for(std::size_t index=0;index<value.size();index+=2){
        const int high=nibble(value[index]);const int low=nibble(value[index+1]);
        if(high<0||low<0)return std::nullopt;
        result.push_back(static_cast<char>((high<<4)|low));
    }
    return result;
}

std::string precise(double value) {
    std::ostringstream out;
    out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<value;
    return out.str();
}

std::string canonical_payload(const ModelSnapshot& snapshot) {
    std::string result;
    auto add=[&](std::string_view value){append_length_delimited(result,value);};
    add(snapshot.player_id);add(std::to_string(snapshot.as_of_timestamp_ms));
    add(snapshot.model_version);add(snapshot.taxonomy_version);add(snapshot.mapping_version);
    add(snapshot.config_fingerprint);add(snapshot.source_evidence_digest);
    add(std::to_string(snapshot.skills.size()));
    for(const auto& state:snapshot.skills){
        add(std::to_string(static_cast<int>(state.skill)));
        add(precise(state.estimated_level));add(precise(state.confidence));
        add(std::to_string(state.evidence_count));add(std::to_string(state.independent_game_count));
        add(state.recent_performance?"1":"0");add(precise(state.recent_performance.value_or(0.0)));
        add(state.historical_performance?"1":"0");add(precise(state.historical_performance.value_or(0.0)));
        add(std::to_string(static_cast<int>(state.trend)));
        add(std::to_string(static_cast<int>(state.retention)));
        add(state.last_observed_at_ms?"1":"0");
        add(std::to_string(state.last_observed_at_ms.value_or(0)));
        add(state.model_version);add(state.mapping_version);
        add(std::to_string(state.supporting_evidence_ids.size()));
        for(const auto& id:state.supporting_evidence_ids)add(id);
    }
    if(!snapshot.training_interpretation_version.empty()){
        add("PM11");add(snapshot.training_interpretation_version);
        add(snapshot.training_interpretation_fingerprint);add(snapshot.source_game_evidence_digest);
        add(snapshot.source_training_evidence_digest);add(std::to_string(snapshot.game_evidence_count));
        add(std::to_string(snapshot.training_evidence_count));
        for(const auto& state:snapshot.skills){
            add(std::to_string(state.game_evidence_count));add(std::to_string(state.training_evidence_count));
            add(std::to_string(state.independent_training_session_count));
            add(std::to_string(state.distinct_training_content_count));
            add(std::to_string(state.recognition_evidence_count));
            add(std::to_string(state.calculation_evidence_count));
            add(std::to_string(state.execution_evidence_count));
        }
    }
    return result;
}

void append_token(std::string& output,std::string_view token) {
    output.push_back('|');output.append(token);
}

template<class Integer>
bool parse_integer(std::string_view token,Integer& result) {
    const char* begin=token.data();const char* end=begin+token.size();
    const auto parsed=std::from_chars(begin,end,result);
    return parsed.ec==std::errc{}&&parsed.ptr==end;
}

bool parse_double(std::string_view token,double& result) {
    std::istringstream input{std::string(token)};
    input>>result;
    return input&&input.peek()==std::char_traits<char>::eof()&&std::isfinite(result);
}

std::vector<std::string_view> split(std::string_view value) {
    std::vector<std::string_view> tokens;
    std::size_t begin=0;
    while(begin<=value.size()){
        const std::size_t end=value.find('|',begin);
        tokens.push_back(value.substr(begin,end==std::string_view::npos?value.size()-begin:end-begin));
        if(end==std::string_view::npos)break;
        begin=end+1;
    }
    return tokens;
}

} // namespace

bool ModelSnapshot::is_compatible(std::string_view expected_model_version,
                                  std::string_view expected_taxonomy_version,
                                  std::string_view expected_mapping_version,
                                  std::string_view expected_config_fingerprint,
                                  std::string_view expected_training_version,
                                  std::string_view expected_training_fingerprint) const {
    return model_version==expected_model_version&&taxonomy_version==expected_taxonomy_version&&
        mapping_version==expected_mapping_version&&config_fingerprint==expected_config_fingerprint&&
        (expected_training_version.empty()||training_interpretation_version==expected_training_version)&&
        (expected_training_fingerprint.empty()||training_interpretation_fingerprint==expected_training_fingerprint);
}

std::string stable_source_evidence_digest(const std::vector<std::string>& sorted_evidence_ids) {
    std::string canonical;
    for(const auto& id:sorted_evidence_ids)append_length_delimited(canonical,id);
    return digest128(canonical,"pes1_");
}

std::string stable_training_evidence_digest(const std::vector<std::string>& sorted_evidence_ids) {
    std::string canonical;for(const auto& id:sorted_evidence_ids)append_length_delimited(canonical,id);
    return digest128(canonical,"tes1_");
}

std::string stable_snapshot_id(const ModelSnapshot& snapshot) {
    return digest128(canonical_payload(snapshot),"pm1_");
}

std::string serialize(const ModelSnapshot& snapshot) {
    std::string output="PM1";
    append_token(output,hex_encode(snapshot.snapshot_id));
    append_token(output,hex_encode(snapshot.player_id));
    append_token(output,std::to_string(snapshot.as_of_timestamp_ms));
    append_token(output,hex_encode(snapshot.model_version));
    append_token(output,hex_encode(snapshot.taxonomy_version));
    append_token(output,hex_encode(snapshot.mapping_version));
    append_token(output,hex_encode(snapshot.config_fingerprint));
    append_token(output,hex_encode(snapshot.source_evidence_digest));
    append_token(output,std::to_string(snapshot.skills.size()));
    for(const auto& state:snapshot.skills){
        append_token(output,std::to_string(static_cast<int>(state.skill)));
        append_token(output,precise(state.estimated_level));
        append_token(output,precise(state.confidence));
        append_token(output,std::to_string(state.evidence_count));
        append_token(output,std::to_string(state.independent_game_count));
        append_token(output,state.recent_performance?"1":"0");
        append_token(output,precise(state.recent_performance.value_or(0.0)));
        append_token(output,state.historical_performance?"1":"0");
        append_token(output,precise(state.historical_performance.value_or(0.0)));
        append_token(output,std::to_string(static_cast<int>(state.trend)));
        append_token(output,std::to_string(static_cast<int>(state.retention)));
        append_token(output,state.last_observed_at_ms?"1":"0");
        append_token(output,std::to_string(state.last_observed_at_ms.value_or(0)));
        append_token(output,hex_encode(state.model_version));
        append_token(output,hex_encode(state.mapping_version));
        append_token(output,std::to_string(state.supporting_evidence_ids.size()));
        for(const auto& id:state.supporting_evidence_ids)append_token(output,hex_encode(id));
    }
    if(!snapshot.training_interpretation_version.empty()){
        append_token(output,"PM11");append_token(output,hex_encode(snapshot.training_interpretation_version));
        append_token(output,hex_encode(snapshot.training_interpretation_fingerprint));
        append_token(output,hex_encode(snapshot.source_game_evidence_digest));
        append_token(output,hex_encode(snapshot.source_training_evidence_digest));
        append_token(output,std::to_string(snapshot.game_evidence_count));
        append_token(output,std::to_string(snapshot.training_evidence_count));
        for(const auto& state:snapshot.skills){
            append_token(output,std::to_string(state.game_evidence_count));
            append_token(output,std::to_string(state.training_evidence_count));
            append_token(output,std::to_string(state.independent_training_session_count));
            append_token(output,std::to_string(state.distinct_training_content_count));
            append_token(output,std::to_string(state.recognition_evidence_count));
            append_token(output,std::to_string(state.calculation_evidence_count));
            append_token(output,std::to_string(state.execution_evidence_count));
        }
    }
    return output;
}

std::optional<ModelSnapshot> deserialize_model_snapshot(
    std::string_view encoded,std::string* error) {
    auto fail=[error](std::string message)->std::optional<ModelSnapshot>{
        if(error)*error=std::move(message);return std::nullopt;
    };
    const auto tokens=split(encoded);
    std::size_t cursor=0;
    auto next=[&]()->std::optional<std::string_view>{
        if(cursor>=tokens.size())return std::nullopt;return tokens[cursor++];
    };
    auto next_string=[&]()->std::optional<std::string>{
        const auto token=next();return token?hex_decode(*token):std::nullopt;
    };
    const auto magic=next();
    if(!magic||*magic!="PM1")return fail("unsupported model snapshot format");
    ModelSnapshot snapshot;
    auto snapshot_id=next_string();auto player_id=next_string();auto as_of=next();
    auto model_version=next_string();auto taxonomy_version=next_string();
    auto mapping_version=next_string();auto config=next_string();auto source_digest=next_string();
    std::size_t skill_count=0;const auto skill_count_token=next();
    if(!snapshot_id||!player_id||!as_of||!model_version||!taxonomy_version||!mapping_version||
       !config||!source_digest||!skill_count_token||
       !parse_integer(*as_of,snapshot.as_of_timestamp_ms)||
       !parse_integer(*skill_count_token,skill_count))return fail("invalid model snapshot header");
    snapshot.snapshot_id=std::move(*snapshot_id);snapshot.player_id=std::move(*player_id);
    snapshot.model_version=std::move(*model_version);snapshot.taxonomy_version=std::move(*taxonomy_version);
    snapshot.mapping_version=std::move(*mapping_version);snapshot.config_fingerprint=std::move(*config);
    snapshot.source_evidence_digest=std::move(*source_digest);
    if(snapshot.player_id.empty()||snapshot.as_of_timestamp_ms<0||snapshot.model_version.empty()||
       snapshot.taxonomy_version.empty()||snapshot.mapping_version.empty()||
       snapshot.snapshot_id.size()!=36||!snapshot.snapshot_id.starts_with("pm1_")||
       snapshot.source_evidence_digest.size()!=37||!snapshot.source_evidence_digest.starts_with("pes1_")||
       skill_count!=skill_definitions_v1().size())
        return fail("incomplete model snapshot header");

    std::set<SkillId> skills;
    for(std::size_t index=0;index<skill_count;++index){
        PlayerSkillState state;
        int skill=0,trend=0,retention=0,recent_present=0,historical_present=0,last_present=0;
        std::size_t evidence_count=0,game_count=0,id_count=0;
        double recent=0.0,historical=0.0;
        const auto skill_token=next();const auto estimate_token=next();const auto confidence_token=next();
        const auto evidence_count_token=next();const auto game_count_token=next();
        const auto recent_present_token=next();const auto recent_token=next();
        const auto historical_present_token=next();const auto historical_token=next();
        const auto trend_token=next();const auto retention_token=next();
        const auto last_present_token=next();const auto last_token=next();
        auto state_model=next_string();auto state_mapping=next_string();const auto id_count_token=next();
        std::int64_t last=0;
        if(!skill_token||!estimate_token||!confidence_token||!evidence_count_token||!game_count_token||
           !recent_present_token||!recent_token||!historical_present_token||!historical_token||
           !trend_token||!retention_token||!last_present_token||!last_token||!state_model||
           !state_mapping||!id_count_token||!parse_integer(*skill_token,skill)||
           !parse_double(*estimate_token,state.estimated_level)||
           !parse_double(*confidence_token,state.confidence)||
           !parse_integer(*evidence_count_token,evidence_count)||
           !parse_integer(*game_count_token,game_count)||
           !parse_integer(*recent_present_token,recent_present)||!parse_double(*recent_token,recent)||
           !parse_integer(*historical_present_token,historical_present)||
           !parse_double(*historical_token,historical)||!parse_integer(*trend_token,trend)||
           !parse_integer(*retention_token,retention)||!parse_integer(*last_present_token,last_present)||
           !parse_integer(*last_token,last)||!parse_integer(*id_count_token,id_count))
            return fail("invalid skill state");
        if(skill<static_cast<int>(SkillId::ThreatRecognition)||
           skill>static_cast<int>(SkillId::PawnStructure)||!skill_definition(static_cast<SkillId>(skill))||
           static_cast<SkillId>(skill)!=skill_definitions_v1()[index].id||
           trend<static_cast<int>(SkillTrend::Unknown)||trend>static_cast<int>(SkillTrend::Declining)||
           retention!=static_cast<int>(RetentionEstimate::Unknown)||
           (recent_present!=0&&recent_present!=1)||(historical_present!=0&&historical_present!=1)||
           (last_present!=0&&last_present!=1)||state.estimated_level<0.0||state.estimated_level>1.0||
           state.confidence<0.0||state.confidence>1.0||game_count>evidence_count||id_count!=evidence_count)
            return fail("skill state is outside its domain");
        state.skill=static_cast<SkillId>(skill);state.evidence_count=evidence_count;
        state.independent_game_count=game_count;if(recent_present)state.recent_performance=recent;
        if(historical_present)state.historical_performance=historical;
        if((state.recent_performance&&(*state.recent_performance<0.0||*state.recent_performance>1.0))||
           (state.historical_performance&&(*state.historical_performance<0.0||*state.historical_performance>1.0)))
            return fail("performance window is outside [0,1]");
        state.trend=static_cast<SkillTrend>(trend);state.retention=static_cast<RetentionEstimate>(retention);
        if(last_present)state.last_observed_at_ms=last;
        state.model_version=std::move(*state_model);state.mapping_version=std::move(*state_mapping);
        for(std::size_t id_index=0;id_index<id_count;++id_index){
            auto id=next_string();if(!id||id->empty())return fail("invalid supporting evidence ID");
            state.supporting_evidence_ids.push_back(std::move(*id));
        }
        if(!std::is_sorted(state.supporting_evidence_ids.begin(),state.supporting_evidence_ids.end())||
           std::adjacent_find(state.supporting_evidence_ids.begin(),state.supporting_evidence_ids.end())!=
               state.supporting_evidence_ids.end()||
           state.model_version!=snapshot.model_version||state.mapping_version!=snapshot.mapping_version||
           (state.last_observed_at_ms&&(*state.last_observed_at_ms<0||
                                        *state.last_observed_at_ms>snapshot.as_of_timestamp_ms))||
           !skills.insert(state.skill).second)
            return fail("non-canonical skill state");
        if(evidence_count==0&&(state.confidence!=0.0||state.last_observed_at_ms||
           state.recent_performance||state.historical_performance||state.trend!=SkillTrend::Unknown))
            return fail("empty skill state contains inferred data");
        if(evidence_count>0&&!state.last_observed_at_ms)
            return fail("observed skill state has no last-observed time");
        snapshot.skills.push_back(std::move(state));
    }
    if(cursor<tokens.size()){
        const auto extension=next();if(!extension||*extension!="PM11")return fail("unknown model snapshot extension");
        auto training_version=next_string();auto training_fingerprint=next_string();
        auto game_digest=next_string();auto training_digest=next_string();
        const auto game_count_token=next();const auto training_count_token=next();
        if(!training_version||!training_fingerprint||!game_digest||!training_digest||!game_count_token||!training_count_token||
           !parse_integer(*game_count_token,snapshot.game_evidence_count)||
           !parse_integer(*training_count_token,snapshot.training_evidence_count))return fail("invalid PM1.1 snapshot extension");
        snapshot.training_interpretation_version=std::move(*training_version);
        snapshot.training_interpretation_fingerprint=std::move(*training_fingerprint);
        snapshot.source_game_evidence_digest=std::move(*game_digest);
        snapshot.source_training_evidence_digest=std::move(*training_digest);
        std::set<std::string> unique_game_ids,unique_training_ids;
        for(auto& state:snapshot.skills){
            const auto game=next();const auto training=next();const auto sessions=next();const auto contents=next();
            const auto recognition=next();const auto calculation=next();const auto execution=next();
            if(!game||!training||!sessions||!contents||!recognition||!calculation||!execution||
               !parse_integer(*game,state.game_evidence_count)||!parse_integer(*training,state.training_evidence_count)||
               !parse_integer(*sessions,state.independent_training_session_count)||
               !parse_integer(*contents,state.distinct_training_content_count)||
               !parse_integer(*recognition,state.recognition_evidence_count)||
               !parse_integer(*calculation,state.calculation_evidence_count)||
               !parse_integer(*execution,state.execution_evidence_count))return fail("invalid PM1.1 skill extension");
            std::size_t state_game_ids=0,state_training_ids=0;
            for(const auto& id:state.supporting_evidence_ids){
                if(id.starts_with("pe1_")){++state_game_ids;unique_game_ids.insert(id);}
                else if(id.starts_with("tle1_")){++state_training_ids;unique_training_ids.insert(id);}
                else return fail("PM1.1 supporting evidence type is unknown");
            }
            if(state.game_evidence_count+state.training_evidence_count!=state.evidence_count||
               state_game_ids!=state.game_evidence_count||state_training_ids!=state.training_evidence_count||
               state.independent_game_count>state.game_evidence_count||
               state.independent_training_session_count>state.training_evidence_count||
               state.distinct_training_content_count>state.training_evidence_count||
               state.recognition_evidence_count+state.calculation_evidence_count+state.execution_evidence_count!=state.training_evidence_count)
                return fail("PM1.1 skill evidence counts are inconsistent");
        }
        std::vector<std::string> game_ids(unique_game_ids.begin(),unique_game_ids.end());
        std::vector<std::string> training_ids(unique_training_ids.begin(),unique_training_ids.end());
        std::vector<std::string> all_ids=game_ids;all_ids.insert(all_ids.end(),training_ids.begin(),training_ids.end());
        std::sort(all_ids.begin(),all_ids.end());
        if(snapshot.training_interpretation_version.empty()||snapshot.training_interpretation_fingerprint.empty()||
           snapshot.source_game_evidence_digest.size()!=37||!snapshot.source_game_evidence_digest.starts_with("pes1_")||
           snapshot.source_training_evidence_digest.size()!=37||!snapshot.source_training_evidence_digest.starts_with("tes1_")||
           unique_game_ids.size()!=snapshot.game_evidence_count||unique_training_ids.size()!=snapshot.training_evidence_count||
           snapshot.source_game_evidence_digest!=stable_source_evidence_digest(game_ids)||
           snapshot.source_training_evidence_digest!=stable_training_evidence_digest(training_ids)||
           snapshot.source_evidence_digest!=stable_source_evidence_digest(all_ids))
            return fail("PM1.1 snapshot provenance is invalid");
    }
    if(cursor!=tokens.size())return fail("trailing model snapshot data");
    if(snapshot.model_version=="player-model/1.1"&&snapshot.training_interpretation_version.empty())
        return fail("Player Model 1.1 snapshot has no training interpretation policy");
    if(snapshot.snapshot_id!=stable_snapshot_id(snapshot))return fail("model snapshot identity mismatch");
    if(error)error->clear();
    return snapshot;
}

} // namespace chess_coach::player
