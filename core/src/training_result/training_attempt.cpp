#include "chess_coach/training_result/training_attempt.h"

#include "codec.h"

#include <utility>

namespace chess_coach::training_result {
namespace {

std::vector<std::string> semantic_tokens(const TrainingAttemptInput& input,std::string_view schema) {
    std::vector<std::string> tokens{std::string(schema),input.player_id,input.session_id,input.exercise_id,
        std::to_string(input.attempt_index),std::to_string(input.started_at_ms),
        std::to_string(input.completed_at_ms),std::to_string(input.submitted_moves.size())};
    tokens.insert(tokens.end(),input.submitted_moves.begin(),input.submitted_moves.end());
    tokens.push_back(std::to_string(input.hints_used_before));tokens.push_back(input.source.client_instance_id);
    tokens.push_back(input.source.client_version);tokens.push_back(std::to_string(static_cast<int>(input.source.input_method)));
    return tokens;
}

bool validate(const TrainingAttempt& attempt,std::string* error) {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    const auto& input=attempt.input();
    if(attempt.schema_version()!="training-attempt/1.0")return fail("unsupported training attempt version");
    if(input.player_id.empty()||input.session_id.empty()||input.exercise_id.empty())return fail("training attempt identity is incomplete");
    if(input.started_at_ms<0||input.completed_at_ms<input.started_at_ms)return fail("training attempt timestamps are invalid");
    if(input.submitted_moves.empty()||input.submitted_moves.size()>64)return fail("training attempt response size is invalid");
    for(const auto& move:input.submitted_moves)if(move.empty()||move.size()>64)return fail("training attempt response token is invalid");
    if(input.source.client_instance_id.empty()||input.source.client_version.empty()||
       input.source.input_method<TrainingInputMethod::Board||input.source.input_method>TrainingInputMethod::ImportedTest)
        return fail("training attempt source is incomplete");
    if(attempt.attempt_id().size()!=36||!attempt.attempt_id().starts_with("ta1_")||
       attempt.attempt_id()!=stable_training_attempt_id(input,attempt.schema_version()))
        return fail("training attempt ID is not canonical");
    if(error)error->clear();return true;
}

} // namespace

TrainingAttempt::TrainingAttempt(std::string attempt_id,TrainingAttemptInput input,std::string schema_version)
    :attempt_id_(std::move(attempt_id)),input_(std::move(input)),schema_version_(std::move(schema_version)){}

std::string stable_training_attempt_id(const TrainingAttemptInput& input,std::string_view schema_version) {
    return detail::digest128("ta1_",detail::canonical(semantic_tokens(input,schema_version)));
}

std::optional<TrainingAttempt> make_training_attempt(TrainingAttemptInput input,std::string* error) {
    // Compute before moving input: constructor argument evaluation order differs
    // between compilers, and hashing a moved-from input produces a non-canonical ID.
    const std::string attempt_id=stable_training_attempt_id(input);
    TrainingAttempt attempt(attempt_id,std::move(input));
    if(!validate(attempt,error))return std::nullopt;return attempt;
}

std::string serialize(const TrainingAttempt& attempt) {
    auto tokens=semantic_tokens(attempt.input(),attempt.schema_version());tokens.insert(tokens.begin(),attempt.attempt_id());
    return detail::encode_record("TA1",tokens);
}

std::optional<TrainingAttempt> deserialize_training_attempt(std::string_view encoded,std::string* error) {
    auto fail=[error](std::string message)->std::optional<TrainingAttempt>{if(error)*error=std::move(message);return std::nullopt;};
    std::vector<std::string> tokens;if(!detail::decode_record(encoded,"TA1",tokens)||tokens.size()<13)
        return fail("unsupported or invalid training attempt format");
    std::size_t cursor=0;auto next=[&]()->const std::string*{return cursor<tokens.size()?&tokens[cursor++]:nullptr;};
    const auto* id=next();const auto* schema=next();TrainingAttemptInput input;
    const auto* player=next();const auto* session=next();const auto* exercise=next();
    const auto* index=next();const auto* started=next();const auto* completed=next();const auto* move_count=next();
    std::size_t count=0;if(!id||!schema||!player||!session||!exercise||!index||!started||!completed||!move_count||
       !detail::parse_integer(*index,input.attempt_index)||!detail::parse_integer(*started,input.started_at_ms)||
       !detail::parse_integer(*completed,input.completed_at_ms)||!detail::parse_integer(*move_count,count)||count==0||count>64)
        return fail("invalid training attempt header");
    input.player_id=*player;input.session_id=*session;input.exercise_id=*exercise;
    for(std::size_t i=0;i<count;++i){const auto* move=next();if(!move)return fail("missing submitted move");input.submitted_moves.push_back(*move);}
    const auto* hints=next();const auto* client=next();const auto* version=next();const auto* method=next();int method_value=0;
    if(!hints||!client||!version||!method||cursor!=tokens.size()||!detail::parse_integer(*hints,input.hints_used_before)||
       !detail::parse_integer(*method,method_value))return fail("invalid training attempt source");
    input.source={*client,*version,static_cast<TrainingInputMethod>(method_value)};
    TrainingAttempt attempt(*id,std::move(input),*schema);if(!validate(attempt,error))return std::nullopt;
    if(error)error->clear();return attempt;
}

} // namespace chess_coach::training_result
