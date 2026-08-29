#include "chess_coach/coaching/coaching_decision.h"

#include "chess_coach/player/skill.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <set>
#include <sstream>

namespace chess_coach::coaching {
namespace {

std::uint64_t fnv64(std::string_view value,std::uint64_t seed) {
    std::uint64_t hash=seed;
    for(const unsigned char byte:value){hash^=byte;hash*=1099511628211ULL;}
    return hash;
}

std::string digest128(std::string_view value) {
    const std::uint64_t first=fnv64(value,14695981039346656037ULL);
    const std::uint64_t second=fnv64(value,1099511628211ULL^first);
    std::ostringstream out;
    out<<"cd1_"<<std::hex<<std::setfill('0')<<std::setw(16)<<first<<std::setw(16)<<second;
    return out.str();
}

std::string precise(double value) {
    std::ostringstream out;
    out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<value;
    return out.str();
}

void add_rationale_tokens(std::vector<std::string>& tokens,
                          const std::vector<CoachingRationale>& rationales) {
    tokens.push_back(std::to_string(rationales.size()));
    for(const auto& rationale:rationales){
        tokens.push_back(std::to_string(static_cast<int>(rationale.code)));
        tokens.push_back(rationale.related_skill?"1":"0");
        tokens.push_back(std::to_string(static_cast<int>(
            rationale.related_skill.value_or(player::SkillId::ThreatRecognition))));
        tokens.push_back(rationale.value?"1":"0");
        tokens.push_back(precise(rationale.value.value_or(0.0)));
    }
}

std::vector<std::string> semantic_tokens(const CoachingDecision& decision) {
    std::vector<std::string> tokens;
    tokens.push_back(decision.schema_version);
    tokens.push_back(decision.player_id);
    tokens.push_back(std::to_string(static_cast<int>(decision.status)));
    tokens.push_back(decision.primary_skill?"1":"0");
    tokens.push_back(std::to_string(static_cast<int>(
        decision.primary_skill.value_or(player::SkillId::ThreatRecognition))));
    tokens.push_back(std::to_string(decision.secondary_skills.size()));
    for(const auto skill:decision.secondary_skills)tokens.push_back(std::to_string(static_cast<int>(skill)));
    tokens.push_back(precise(decision.confidence));tokens.push_back(precise(decision.priority));
    add_rationale_tokens(tokens,decision.rationale);
    tokens.push_back(std::to_string(decision.supporting_evidence_ids.size()));
    tokens.insert(tokens.end(),decision.supporting_evidence_ids.begin(),decision.supporting_evidence_ids.end());
    tokens.push_back(decision.model_snapshot_id);tokens.push_back(decision.model_version);
    tokens.push_back(decision.taxonomy_version);tokens.push_back(decision.mapping_version);
    tokens.push_back(decision.policy_version);tokens.push_back(decision.policy_config_fingerprint);
    tokens.push_back(std::to_string(decision.decided_at_ms));
    const auto& constraints=decision.constraints;
    tokens.push_back(std::to_string(constraints.minimum_evidence_count));
    tokens.push_back(std::to_string(constraints.minimum_independent_games));
    tokens.push_back(precise(constraints.minimum_model_confidence));
    tokens.push_back(precise(constraints.maximum_priority_estimate));
    tokens.push_back(precise(constraints.prerequisite_ready_estimate));
    tokens.push_back(std::to_string(constraints.maximum_secondary_skills));
    tokens.push_back(std::to_string(constraints.available_skills.size()));
    for(const auto skill:constraints.available_skills)tokens.push_back(std::to_string(static_cast<int>(skill)));
    tokens.push_back(std::to_string(decision.candidates.size()));
    for(const auto& candidate:decision.candidates){
        tokens.push_back(std::to_string(static_cast<int>(candidate.skill)));
        tokens.push_back(std::to_string(static_cast<int>(candidate.eligibility)));
        const auto& component=candidate.components;
        tokens.push_back(precise(component.weakness_signal));
        tokens.push_back(precise(component.model_confidence));
        tokens.push_back(precise(component.recency_factor));
        tokens.push_back(precise(component.trend_factor));
        tokens.push_back(precise(component.curriculum_value));
        tokens.push_back(precise(component.prerequisite_readiness));
        tokens.push_back(precise(component.recent_activity_factor));
        tokens.push_back(precise(component.dependency_factor));
        tokens.push_back(precise(candidate.priority_score));
        add_rationale_tokens(tokens,candidate.rationales);
        tokens.push_back(std::to_string(candidate.supporting_evidence_ids.size()));
        tokens.insert(tokens.end(),candidate.supporting_evidence_ids.begin(),
                      candidate.supporting_evidence_ids.end());
    }
    return tokens;
}

std::string canonical_payload(const CoachingDecision& decision) {
    std::string result;
    for(const auto& token:semantic_tokens(decision)){
        result+=std::to_string(token.size());result.push_back(':');result+=token;
    }
    return result;
}

std::string hex_encode(std::string_view value) {
    static constexpr char digits[]="0123456789abcdef";
    std::string output;output.reserve(value.size()*2);
    for(const unsigned char byte:value){output.push_back(digits[byte>>4]);output.push_back(digits[byte&15]);}
    return output;
}

std::optional<std::string> hex_decode(std::string_view value) {
    if(value.size()%2!=0)return std::nullopt;
    auto nibble=[](char c)->int{
        if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;
        if(c>='A'&&c<='F')return c-'A'+10;return -1;
    };
    std::string output;output.reserve(value.size()/2);
    for(std::size_t index=0;index<value.size();index+=2){
        const int high=nibble(value[index]),low=nibble(value[index+1]);
        if(high<0||low<0)return std::nullopt;output.push_back(static_cast<char>((high<<4)|low));
    }
    return output;
}

std::vector<std::string_view> split(std::string_view value) {
    std::vector<std::string_view> result;std::size_t begin=0;
    while(begin<=value.size()){
        const std::size_t end=value.find('|',begin);
        result.push_back(value.substr(begin,end==std::string_view::npos?value.size()-begin:end-begin));
        if(end==std::string_view::npos)break;begin=end+1;
    }
    return result;
}

template<class Integer>
bool parse_integer(std::string_view token,Integer& result) {
    const auto parsed=std::from_chars(token.data(),token.data()+token.size(),result);
    return parsed.ec==std::errc{}&&parsed.ptr==token.data()+token.size();
}

bool parse_double(std::string_view token,double& result) {
    std::istringstream input{std::string(token)};input>>result;
    return input&&input.peek()==std::char_traits<char>::eof()&&std::isfinite(result);
}

bool valid_skill(int value) {
    return value>=static_cast<int>(player::SkillId::ThreatRecognition)&&
        value<=static_cast<int>(player::SkillId::PawnStructure)&&
        player::skill_definition(static_cast<player::SkillId>(value));
}

bool read_rationales(const std::vector<std::string>& tokens,std::size_t& cursor,
                     std::vector<CoachingRationale>& output) {
    if(cursor>=tokens.size())return false;
    std::size_t count=0;if(!parse_integer(tokens[cursor++],count)||count>256)return false;
    for(std::size_t index=0;index<count;++index){
        if(cursor+5>tokens.size())return false;
        int code=0,related_present=0,related=0,value_present=0;double value=0.0;
        if(!parse_integer(tokens[cursor++],code)||!parse_integer(tokens[cursor++],related_present)||
           !parse_integer(tokens[cursor++],related)||!parse_integer(tokens[cursor++],value_present)||
           !parse_double(tokens[cursor++],value)||
           code<static_cast<int>(CoachingRationaleCode::CurriculumUnavailable)||
           code>static_cast<int>(CoachingRationaleCode::SelectedSecondary)||
           (related_present!=0&&related_present!=1)||(value_present!=0&&value_present!=1)||
           !valid_skill(related))return false;
        CoachingRationale rationale;rationale.code=static_cast<CoachingRationaleCode>(code);
        if(related_present)rationale.related_skill=static_cast<player::SkillId>(related);
        if(value_present)rationale.value=value;
        output.push_back(std::move(rationale));
    }
    return true;
}

bool sorted_unique(const std::vector<std::string>& values) {
    return std::is_sorted(values.begin(),values.end())&&
        std::adjacent_find(values.begin(),values.end())==values.end();
}

} // namespace

std::string stable_coaching_decision_id(const CoachingDecision& decision) {
    return digest128(canonical_payload(decision));
}

std::string serialize(const CoachingDecision& decision) {
    std::string output="CD1|"+hex_encode(decision.decision_id);
    for(const auto& token:semantic_tokens(decision)){output.push_back('|');output+=hex_encode(token);}
    return output;
}

std::optional<CoachingDecision> deserialize_coaching_decision(
    std::string_view encoded,std::string* error) {
    auto fail=[error](std::string message)->std::optional<CoachingDecision>{
        if(error)*error=std::move(message);return std::nullopt;
    };
    const auto encoded_tokens=split(encoded);
    if(encoded_tokens.size()<3||encoded_tokens.front()!="CD1")
        return fail("unsupported coaching decision format");
    std::vector<std::string> tokens;tokens.reserve(encoded_tokens.size()-1);
    for(std::size_t index=1;index<encoded_tokens.size();++index){
        auto decoded=hex_decode(encoded_tokens[index]);if(!decoded)return fail("invalid decision token encoding");
        tokens.push_back(std::move(*decoded));
    }
    std::size_t cursor=0;
    auto next=[&]()->const std::string*{
        if(cursor>=tokens.size())return nullptr;return &tokens[cursor++];
    };
    CoachingDecision decision;
    const auto* id=next();const auto* schema=next();const auto* player_id=next();const auto* status_token=next();
    const auto* primary_present_token=next();const auto* primary_token=next();
    int status=0,primary_present=0,primary=0;
    if(!id||!schema||!player_id||!status_token||!primary_present_token||!primary_token||
       !parse_integer(*status_token,status)||!parse_integer(*primary_present_token,primary_present)||
       !parse_integer(*primary_token,primary)||primary_present<0||primary_present>1||!valid_skill(primary)||
       status<static_cast<int>(CoachingDecisionStatus::PrioritiesSelected)||
       status>static_cast<int>(CoachingDecisionStatus::NoPriorityNeeded))
        return fail("invalid coaching decision header");
    decision.decision_id=*id;decision.schema_version=*schema;decision.player_id=*player_id;
    decision.status=static_cast<CoachingDecisionStatus>(status);
    if(primary_present)decision.primary_skill=static_cast<player::SkillId>(primary);
    const auto* secondary_count_token=next();std::size_t secondary_count=0;
    if(!secondary_count_token||!parse_integer(*secondary_count_token,secondary_count)||secondary_count>32)
        return fail("invalid secondary skill count");
    std::set<player::SkillId> selected;
    if(decision.primary_skill)selected.insert(*decision.primary_skill);
    for(std::size_t index=0;index<secondary_count;++index){
        const auto* token=next();int skill=0;
        if(!token||!parse_integer(*token,skill)||!valid_skill(skill)||
           !selected.insert(static_cast<player::SkillId>(skill)).second)
            return fail("invalid secondary skill");
        decision.secondary_skills.push_back(static_cast<player::SkillId>(skill));
    }
    const auto* confidence=next();const auto* priority=next();
    if(!confidence||!priority||!parse_double(*confidence,decision.confidence)||
       !parse_double(*priority,decision.priority)||decision.confidence<0.0||
       decision.confidence>1.0||decision.priority<0.0)
        return fail("invalid decision score");
    if(!read_rationales(tokens,cursor,decision.rationale))return fail("invalid decision rationale");
    const auto* evidence_count_token=next();std::size_t evidence_count=0;
    if(!evidence_count_token||!parse_integer(*evidence_count_token,evidence_count)||evidence_count>100000)
        return fail("invalid decision evidence count");
    for(std::size_t index=0;index<evidence_count;++index){
        const auto* token=next();if(!token||token->empty())return fail("invalid decision evidence ID");
        decision.supporting_evidence_ids.push_back(*token);
    }
    const auto* model_id=next();const auto* model_version=next();const auto* taxonomy=next();
    const auto* mapping=next();const auto* policy=next();const auto* fingerprint=next();const auto* decided=next();
    if(!model_id||!model_version||!taxonomy||!mapping||!policy||!fingerprint||!decided||
       !parse_integer(*decided,decision.decided_at_ms))return fail("invalid decision provenance");
    decision.model_snapshot_id=*model_id;decision.model_version=*model_version;
    decision.taxonomy_version=*taxonomy;decision.mapping_version=*mapping;
    decision.policy_version=*policy;decision.policy_config_fingerprint=*fingerprint;
    auto& constraints=decision.constraints;
    const auto* minimum_evidence=next();const auto* minimum_games=next();const auto* minimum_confidence=next();
    const auto* maximum_estimate=next();const auto* prerequisite_ready=next();const auto* maximum_secondary=next();
    if(!minimum_evidence||!minimum_games||!minimum_confidence||!maximum_estimate||
       !prerequisite_ready||!maximum_secondary||
       !parse_integer(*minimum_evidence,constraints.minimum_evidence_count)||
       !parse_integer(*minimum_games,constraints.minimum_independent_games)||
       !parse_double(*minimum_confidence,constraints.minimum_model_confidence)||
       !parse_double(*maximum_estimate,constraints.maximum_priority_estimate)||
       !parse_double(*prerequisite_ready,constraints.prerequisite_ready_estimate)||
       !parse_integer(*maximum_secondary,constraints.maximum_secondary_skills))
        return fail("invalid decision constraints");
    const auto* available_count_token=next();std::size_t available_count=0;
    if(!available_count_token||!parse_integer(*available_count_token,available_count)||available_count>32)
        return fail("invalid available skill count");
    int previous_skill=-1;
    for(std::size_t index=0;index<available_count;++index){
        const auto* token=next();int skill=0;
        if(!token||!parse_integer(*token,skill)||!valid_skill(skill)||skill<=previous_skill)
            return fail("available skills are not canonical");
        previous_skill=skill;constraints.available_skills.push_back(static_cast<player::SkillId>(skill));
    }
    const auto* candidate_count_token=next();std::size_t candidate_count=0;
    if(!candidate_count_token||!parse_integer(*candidate_count_token,candidate_count)||
       candidate_count!=player::skill_definitions_v1().size())
        return fail("invalid candidate count");
    for(std::size_t index=0;index<candidate_count;++index){
        CoachingCandidate candidate;int skill=0,eligibility=0;
        const auto* skill_token=next();const auto* eligibility_token=next();
        if(!skill_token||!eligibility_token||!parse_integer(*skill_token,skill)||
           !parse_integer(*eligibility_token,eligibility)||!valid_skill(skill)||
           static_cast<player::SkillId>(skill)!=player::skill_definitions_v1()[index].id||
           eligibility<static_cast<int>(CandidateEligibility::Eligible)||
           eligibility>static_cast<int>(CandidateEligibility::PrerequisiteNotReady))
            return fail("invalid coaching candidate identity");
        candidate.skill=static_cast<player::SkillId>(skill);
        candidate.eligibility=static_cast<CandidateEligibility>(eligibility);
        double* components[]{&candidate.components.weakness_signal,&candidate.components.model_confidence,
            &candidate.components.recency_factor,&candidate.components.trend_factor,
            &candidate.components.curriculum_value,&candidate.components.prerequisite_readiness,
            &candidate.components.recent_activity_factor,&candidate.components.dependency_factor,
            &candidate.priority_score};
        for(double* component:components){const auto* token=next();
            if(!token||!parse_double(*token,*component)||*component<0.0)
                return fail("invalid coaching candidate component");}
        if(candidate.components.weakness_signal>1.0||candidate.components.model_confidence>1.0||
           candidate.components.recency_factor>1.0||candidate.components.curriculum_value>1.0||
           candidate.components.prerequisite_readiness>1.0||
           candidate.components.recent_activity_factor>1.0)
            return fail("bounded coaching component is outside [0,1]");
        if(!read_rationales(tokens,cursor,candidate.rationales))return fail("invalid candidate rationale");
        const auto* count_token=next();std::size_t count=0;
        if(!count_token||!parse_integer(*count_token,count)||count>100000)
            return fail("invalid candidate evidence count");
        for(std::size_t evidence_index=0;evidence_index<count;++evidence_index){
            const auto* token=next();if(!token||token->empty())return fail("invalid candidate evidence ID");
            candidate.supporting_evidence_ids.push_back(*token);
        }
        if(!sorted_unique(candidate.supporting_evidence_ids)||
           (candidate.eligibility!=CandidateEligibility::Eligible&&candidate.priority_score!=0.0))
            return fail("non-canonical coaching candidate");
        decision.candidates.push_back(std::move(candidate));
    }
    if(cursor!=tokens.size())return fail("trailing coaching decision data");
    if(decision.schema_version!="coaching-decision/1.0"||decision.player_id.empty()||
       decision.decided_at_ms<0||
       decision.model_snapshot_id.empty()||decision.model_version.empty()||
       decision.taxonomy_version.empty()||decision.mapping_version.empty()||
       decision.policy_version.empty()||decision.policy_config_fingerprint.empty()||
       !sorted_unique(decision.supporting_evidence_ids)||
       constraints.minimum_evidence_count==0||constraints.minimum_independent_games==0||
       constraints.minimum_model_confidence<=0.0||constraints.minimum_model_confidence>1.0||
       constraints.maximum_priority_estimate<0.0||constraints.maximum_priority_estimate>1.0||
       constraints.prerequisite_ready_estimate<0.0||constraints.prerequisite_ready_estimate>1.0)
        return fail("coaching decision is outside its domain");
    const bool selected_status=decision.status==CoachingDecisionStatus::PrioritiesSelected;
    if(selected_status!=decision.primary_skill.has_value()||
       (!selected_status&&(!decision.secondary_skills.empty()||decision.confidence!=0.0||
                           decision.priority!=0.0||!decision.supporting_evidence_ids.empty()))||
       decision.secondary_skills.size()>constraints.maximum_secondary_skills)
        return fail("coaching selection does not match decision status");
    std::vector<const CoachingCandidate*> ranked;
    for(const auto& candidate:decision.candidates){
        const bool curriculum_available=std::binary_search(
            constraints.available_skills.begin(),constraints.available_skills.end(),candidate.skill);
        if((candidate.eligibility==CandidateEligibility::CurriculumUnavailable)==curriculum_available)
            return fail("candidate availability conflicts with constraints");
        if(candidate.eligibility==CandidateEligibility::Eligible){
            const auto& component=candidate.components;
            const double expected=component.weakness_signal*component.model_confidence*
                component.recency_factor*component.trend_factor*component.curriculum_value*
                component.prerequisite_readiness*component.recent_activity_factor*
                component.dependency_factor;
            if(candidate.priority_score!=expected)return fail("candidate priority is not canonical");
            ranked.push_back(&candidate);
        }
    }
    std::sort(ranked.begin(),ranked.end(),[](const auto* left,const auto* right){
        if(left->priority_score!=right->priority_score)return left->priority_score>right->priority_score;
        return player::skill_key(left->skill)<player::skill_key(right->skill);
    });
    if(selected_status){
        const std::size_t expected_secondary=std::min(
            constraints.maximum_secondary_skills,ranked.size()-1);
        if(ranked.empty()||*decision.primary_skill!=ranked.front()->skill||
           decision.priority!=ranked.front()->priority_score||
           decision.confidence!=ranked.front()->components.model_confidence||
           decision.rationale!=ranked.front()->rationales||
           decision.secondary_skills.size()!=expected_secondary)
            return fail("selected primary does not match candidate ranking");
        std::set<std::string> expected_evidence(ranked.front()->supporting_evidence_ids.begin(),
                                                ranked.front()->supporting_evidence_ids.end());
        for(std::size_t index=0;index<expected_secondary;++index){
            if(decision.secondary_skills[index]!=ranked[index+1]->skill)
                return fail("selected secondary does not match candidate ranking");
            expected_evidence.insert(ranked[index+1]->supporting_evidence_ids.begin(),
                                     ranked[index+1]->supporting_evidence_ids.end());
        }
        const std::vector<std::string> expected_ids(expected_evidence.begin(),expected_evidence.end());
        if(decision.supporting_evidence_ids!=expected_ids)
            return fail("selected evidence does not match selected candidates");
    }else if(!ranked.empty())return fail("unselected decision contains eligible candidates");
    if(decision.status==CoachingDecisionStatus::NoAvailableCurriculum&&
       !constraints.available_skills.empty())
        return fail("no-curriculum status conflicts with available skills");
    if(decision.status!=CoachingDecisionStatus::NoAvailableCurriculum&&
       constraints.available_skills.empty())
        return fail("decision status requires available curriculum");
    if(decision.decision_id.size()!=36||!decision.decision_id.starts_with("cd1_")||
       decision.decision_id!=stable_coaching_decision_id(decision))
        return fail("coaching decision identity mismatch");
    if(error)error->clear();return decision;
}

} // namespace chess_coach::coaching
