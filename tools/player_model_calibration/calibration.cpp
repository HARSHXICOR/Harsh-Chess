#include "calibration.h"

#include "chess_coach/analysis/game_analyzer.h"
#include "chess_coach/game.h"
#include "chess_coach/player/player_model.h"
#include "chess_coach/player_evidence/serialization.h"
#include "chess_coach/training_result/learning_evidence.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string_view>

namespace chess_coach::calibration {
namespace {

using player_evidence::PlayerEvidence;
using training_result::TrainingLearningEvidence;

struct GameInput {
    std::string game_id;
    std::int64_t timestamp_ms{0};
    std::filesystem::path path;
    std::string hash;
    std::string bytes;
};

struct SourceLedger {
    double game_weight{0.0};
    double training_weight{0.0};
    double game_weighted{0.0};
    double training_weighted{0.0};
};

bool fail(std::string* error,std::string message) {
    if(error)*error=std::move(message);
    return false;
}

std::optional<std::string> read_file(const std::filesystem::path& path,std::string* error) {
    std::ifstream input(path,std::ios::binary);
    if(!input){fail(error,"cannot open file: "+path.string());return std::nullopt;}
    std::ostringstream contents;contents<<input.rdbuf();
    if(!input.good()&&!input.eof()){fail(error,"cannot read file: "+path.string());return std::nullopt;}
    return contents.str();
}

std::vector<std::string_view> split(std::string_view value,char delimiter) {
    std::vector<std::string_view> result;std::size_t start=0;
    while(start<=value.size()){
        const auto end=value.find(delimiter,start);
        result.push_back(value.substr(start,end==std::string_view::npos?value.size()-start:end-start));
        if(end==std::string_view::npos)break;start=end+1;
    }
    return result;
}

template<class Integer>
bool parse_integer(std::string_view value,Integer& output) {
    if(value.empty())return false;
    const auto [end,error]=std::from_chars(value.data(),value.data()+value.size(),output);
    return error==std::errc{}&&end==value.data()+value.size();
}

bool parse_double(std::string_view value,double& output) {
    if(value.empty())return false;
    std::string owned(value);char* end=nullptr;output=std::strtod(owned.c_str(),&end);
    return end==owned.c_str()+owned.size()&&std::isfinite(output);
}

std::optional<std::string> hex_decode(std::string_view value) {
    auto nibble=[](char value)->int{if(value>='0'&&value<='9')return value-'0';
        if(value>='a'&&value<='f')return value-'a'+10;if(value>='A'&&value<='F')return value-'A'+10;return -1;};
    if(value.size()%2!=0)return std::nullopt;std::string result;result.reserve(value.size()/2);
    for(std::size_t index=0;index<value.size();index+=2){const int high=nibble(value[index]),low=nibble(value[index+1]);
        if(high<0||low<0)return std::nullopt;result.push_back(static_cast<char>((high<<4)|low));}
    return result;
}

std::string json_escape(std::string_view value) {
    std::ostringstream output;
    for(const unsigned char byte:value){switch(byte){case '"':output<<"\\\"";break;case '\\':output<<"\\\\";break;
        case '\b':output<<"\\b";break;case '\f':output<<"\\f";break;case '\n':output<<"\\n";break;
        case '\r':output<<"\\r";break;case '\t':output<<"\\t";break;default:
        if(byte<0x20)output<<"\\u"<<std::hex<<std::setw(4)<<std::setfill('0')<<static_cast<int>(byte)<<std::dec;
        else output<<static_cast<char>(byte);}}
    return output.str();
}

struct FlatJsonValue {std::string text;bool is_string{false};};

class FlatJsonParser {
public:
    explicit FlatJsonParser(std::string_view input):input_(input){}
    std::optional<std::map<std::string,FlatJsonValue>> parse(std::string* error) {
        std::map<std::string,FlatJsonValue> result;space();if(!take('{'))return failure(error,"manifest must be a JSON object");
        space();if(take('}'))return result;
        while(true){auto key=string(error);if(!key)return std::nullopt;space();if(!take(':'))return failure(error,"expected ':'");
            space();auto value=scalar(error);if(!value)return std::nullopt;
            if(!result.emplace(std::move(*key),std::move(*value)).second)return failure(error,"duplicate manifest key");
            space();if(take('}'))break;if(!take(','))return failure(error,"expected ',' or '}'");space();}
        space();if(position_!=input_.size())return failure(error,"trailing manifest data");return result;
    }
private:
    std::optional<std::map<std::string,FlatJsonValue>> failure(std::string* error,std::string message){fail(error,std::move(message));return std::nullopt;}
    void space(){while(position_<input_.size()&&(input_[position_]==' '||input_[position_]=='\n'||input_[position_]=='\r'||input_[position_]=='\t'))++position_;}
    bool take(char expected){if(position_<input_.size()&&input_[position_]==expected){++position_;return true;}return false;}
    std::optional<std::string> string(std::string* error){space();if(!take('"')){fail(error,"expected JSON string");return std::nullopt;}
        std::string result;while(position_<input_.size()){char value=input_[position_++];if(value=='"')return result;
            if(static_cast<unsigned char>(value)<0x20){fail(error,"control character in JSON string");return std::nullopt;}
            if(value!='\\'){result.push_back(value);continue;}if(position_==input_.size()){fail(error,"truncated JSON escape");return std::nullopt;}
            switch(value=input_[position_++]){case '"':case '\\':case '/':result.push_back(value);break;case 'b':result.push_back('\b');break;
            case 'f':result.push_back('\f');break;case 'n':result.push_back('\n');break;case 'r':result.push_back('\r');break;
            case 't':result.push_back('\t');break;default:fail(error,"unsupported JSON escape");return std::nullopt;}}
        fail(error,"unterminated JSON string");return std::nullopt;}
    std::optional<FlatJsonValue> scalar(std::string* error){space();if(position_<input_.size()&&input_[position_]=='"'){
        auto value=string(error);if(!value)return std::nullopt;return FlatJsonValue{std::move(*value),true};}
        const auto start=position_;if(position_<input_.size()&&input_[position_]=='-')++position_;
        while(position_<input_.size()&&input_[position_]>='0'&&input_[position_]<='9')++position_;
        if(position_==start||(position_==start+1&&input_[start]=='-')){fail(error,"manifest values must be strings or integers");return std::nullopt;}
        return FlatJsonValue{std::string(input_.substr(start,position_-start)),false};}
    std::string_view input_;std::size_t position_{0};
};

std::string digest(std::string_view value) {
    auto fnv=[](std::string_view bytes,std::uint64_t seed){for(const unsigned char byte:bytes){seed^=byte;seed*=1099511628211ULL;}return seed;};
    const auto first=fnv(value,14695981039346656037ULL);const auto second=fnv(value,1099511628211ULL^first);
    std::ostringstream output;output<<"cal1_"<<std::hex<<std::setfill('0')<<std::setw(16)<<first<<std::setw(16)<<second;return output.str();
}

std::string canonical_double(double value) {
    std::ostringstream output;output<<std::setprecision(std::numeric_limits<double>::max_digits10)<<value;return output.str();
}

std::optional<std::filesystem::path> relative_input_path(const std::filesystem::path& base,
    const std::filesystem::path& value,std::string_view field,std::string* error) {
    if(value.empty()||value.is_absolute()){
        fail(error,std::string(field)+" must be a non-empty relative path");return std::nullopt;}
    for(const auto& component:value)if(component==".."){
        fail(error,std::string(field)+" must not escape the dataset directory");return std::nullopt;}
    std::error_code filesystem_error;const auto root=std::filesystem::weakly_canonical(base,filesystem_error);
    if(filesystem_error){fail(error,"cannot resolve dataset directory");return std::nullopt;}
    const auto resolved=std::filesystem::weakly_canonical(base/value,filesystem_error);
    if(filesystem_error){fail(error,std::string("cannot resolve ")+std::string(field));return std::nullopt;}
    const auto relative=resolved.lexically_relative(root);
    if(relative.empty()||(!relative.empty()&&*relative.begin()=="..")){
        fail(error,std::string(field)+" must remain inside the dataset directory");return std::nullopt;}
    return resolved;
}

std::optional<std::vector<GameInput>> load_games(const CalibrationManifest& manifest,
    const std::filesystem::path& base,std::size_t minimum,std::string* error) {
    auto index_path=relative_input_path(base,manifest.games_index,"games_index",error);if(!index_path)return std::nullopt;
    auto bytes=read_file(*index_path,error);if(!bytes)return std::nullopt;
    std::vector<GameInput> result;std::set<std::string> ids,hashes;std::istringstream lines(*bytes);std::string line;std::size_t line_number=0;
    while(std::getline(lines,line)){++line_number;if(line.empty())continue;const auto fields=split(line,'\t');
        if(fields.size()!=3||fields[0].empty())return fail(error,"invalid games index line "+std::to_string(line_number)),std::nullopt;
        std::int64_t timestamp=0;if(!parse_integer(fields[1],timestamp)||timestamp<0||timestamp>manifest.as_of_timestamp_ms)
            return fail(error,"invalid game timestamp on line "+std::to_string(line_number)),std::nullopt;
        if(!ids.insert(std::string(fields[0])).second)return fail(error,"duplicate game ID"),std::nullopt;
        auto path=relative_input_path(base,std::filesystem::path(fields[2]),"PGN path",error);if(!path)return std::nullopt;
        auto pgn=read_file(*path,error);if(!pgn)return std::nullopt;std::string parse_error;auto game=Game::from_pgn(*pgn,&parse_error);
        if(!game)return fail(error,"invalid PGN for "+std::string(fields[0])+": "+parse_error),std::nullopt;
        const auto hash=analysis::game_analysis_hash(*game);if(!hashes.insert(hash).second)return fail(error,"duplicate canonical game"),std::nullopt;
        result.push_back({std::string(fields[0]),timestamp,*path,hash,std::move(*pgn)});
    }
    if(result.size()<minimum)return fail(error,"dataset has fewer than "+std::to_string(minimum)+" games"),std::nullopt;
    std::sort(result.begin(),result.end(),[](const auto& left,const auto& right){return left.game_id<right.game_id;});return result;
}

std::optional<std::vector<PlayerEvidence>> load_game_evidence(const CalibrationManifest& manifest,
    const std::filesystem::path& base,const std::vector<GameInput>& games,std::string* error) {
    auto path=relative_input_path(base,manifest.game_evidence,"game_evidence",error);if(!path)return std::nullopt;
    auto bytes=read_file(*path,error);if(!bytes)return std::nullopt;std::map<std::string,const GameInput*> by_id;
    for(const auto& game:games)by_id.emplace(game.game_id,&game);std::vector<PlayerEvidence> result;std::istringstream lines(*bytes);std::string line;std::size_t number=0;
    while(std::getline(lines,line)){++number;if(line.empty())continue;std::string decode_error;auto evidence=player_evidence::deserialize(line,&decode_error);
        if(!evidence)return fail(error,"invalid game evidence line "+std::to_string(number)+": "+decode_error),std::nullopt;
        const auto game=by_id.find(evidence->game_id());if(game==by_id.end())return fail(error,"game evidence references an unlisted game"),std::nullopt;
        if(evidence->player_id()!=manifest.player_id||evidence->timestamp_ms()<game->second->timestamp_ms||
           evidence->source().game_hash!=game->second->hash||evidence->source().engine_identity!=manifest.engine_identity||
           evidence->source().engine_config!=manifest.engine_config||evidence->source().game_analyzer_version!=manifest.game_analyzer_version)
            return fail(error,"game evidence provenance does not match the manifest"),std::nullopt;
        result.push_back(std::move(*evidence));
    }
    return result;
}

std::optional<std::vector<TrainingLearningEvidence>> load_training_evidence(const CalibrationManifest& manifest,
    const std::filesystem::path& base,std::string* error) {
    auto path=relative_input_path(base,manifest.training_evidence,"training_evidence",error);if(!path)return std::nullopt;
    auto bytes=read_file(*path,error);if(!bytes)return std::nullopt;std::vector<TrainingLearningEvidence> result;
    std::istringstream lines(*bytes);std::string line;std::size_t number=0;
    while(std::getline(lines,line)){++number;if(line.empty())continue;std::string decode_error;
        auto evidence=training_result::deserialize_learning_evidence(line,&decode_error);
        if(!evidence)return fail(error,"invalid training evidence line "+std::to_string(number)+": "+decode_error),std::nullopt;
        if(evidence->player_id()!=manifest.player_id||evidence->observed_at_ms()>manifest.as_of_timestamp_ms)
            return fail(error,"training evidence provenance does not match the manifest"),std::nullopt;
        result.push_back(std::move(*evidence));}
    if(result.empty())return fail(error,"calibration requires training evidence"),std::nullopt;return result;
}

double severity_weight(diagnosis::DiagnosisSeverity severity) {
    using diagnosis::DiagnosisSeverity;switch(severity){case DiagnosisSeverity::Minor:return 0.35;case DiagnosisSeverity::Moderate:return 0.55;
    case DiagnosisSeverity::Major:return 0.8;case DiagnosisSeverity::Critical:return 1.0;case DiagnosisSeverity::None:return 0.0;}return 0.0;
}

struct AuditSignal {std::string cluster,content;double weight{0.0},outcome{0.0};bool training{false};};

SourceLedger ledger_for(player::SkillId skill,const std::vector<PlayerEvidence>& games,
    const std::vector<TrainingLearningEvidence>& training,const player::PlayerModel& model,std::int64_t as_of) {
    std::vector<AuditSignal> signals;
    for(const auto& evidence:games)for(const auto* rule:model.mapping().rules_for(evidence.diagnosis_type()))if(rule->skill==skill){
        const double role=evidence.role()==player_evidence::EvidenceRole::Primary?1.0:0.75;
        const double recency=std::exp2(-static_cast<double>(as_of-evidence.timestamp_ms())/model.config().recency_half_life_ms);
        signals.push_back({"game:"+evidence.game_id(),"",rule->weight*evidence.confidence()*severity_weight(evidence.severity())*role*recency,
            rule->direction==player::MappingDirection::Supports?1.0:0.0,false});}
    for(const auto& evidence:training)if(evidence.skill()==skill){const auto interpreted=model.training_policy().interpret(evidence);if(!interpreted)continue;
        const double recency=std::exp2(-static_cast<double>(as_of-evidence.observed_at_ms())/model.config().recency_half_life_ms);
        signals.push_back({"session:"+evidence.session_id(),evidence.content_id(),interpreted->reliability*recency,interpreted->outcome,true});}
    std::map<std::string,double> content_weights;for(const auto& signal:signals)if(signal.training)content_weights[signal.content]+=signal.weight;
    for(auto& signal:signals)if(signal.training&&content_weights[signal.content]>model.config().per_training_content_weight_cap)
        signal.weight*=model.config().per_training_content_weight_cap/content_weights[signal.content];
    struct Total {double weight{0.0},weighted{0.0};bool training{false};};std::map<std::string,Total> clusters;
    for(const auto& signal:signals){auto& total=clusters[signal.cluster];total.weight+=signal.weight;total.weighted+=signal.weight*signal.outcome;total.training=signal.training;}
    SourceLedger result;for(const auto& [id,total]:clusters){static_cast<void>(id);const double cap=total.training?
        model.config().per_training_session_weight_cap:model.config().per_game_weight_cap;const double scale=total.weight>cap?cap/total.weight:1.0;
        if(total.training){result.training_weight+=total.weight*scale;result.training_weighted+=total.weighted*scale;}
        else{result.game_weight+=total.weight*scale;result.game_weighted+=total.weighted*scale;}}
    return result;
}

const player::PlayerSkillState& skill_state(const player::ModelSnapshot& snapshot,player::SkillId skill) {
    return *std::find_if(snapshot.skills.begin(),snapshot.skills.end(),[skill](const auto& value){return value.skill==skill;});
}

std::string transfer_name(TransferAssessment value) {switch(value){case TransferAssessment::Supported:return "Supported";
    case TransferAssessment::NotSupported:return "NotSupported";case TransferAssessment::Unknown:return "Unknown";}return "Unknown";}

std::string agreement(const HumanSkillAssessment& human,double model) {
    if(!human.estimated_level)return "INSUFFICIENT_HUMAN_KNOWLEDGE";const double difference=std::abs(*human.estimated_level-model);
    if(difference<=0.10)return "AGREE";if(difference<=0.20)return "PARTIAL";return "DISAGREE";
}

std::string markdown_report(const CalibrationManifest& manifest,const CalibrationReport& report) {
    std::ostringstream out;out<<"# PM1.1 Human Calibration Report\n\n"
        <<"- Dataset: `"<<manifest.dataset_id<<"`\n- Dataset digest: `"<<report.dataset_digest<<"`\n"
        <<"- Player pseudonym: `"<<manifest.player_id<<"`\n- As-of timestamp: `"<<manifest.as_of_timestamp_ms<<"`\n"
        <<"- Games: "<<report.game_count<<"\n- Game evidence: "<<report.game_evidence_count<<"\n- Training evidence: "<<report.training_evidence_count<<"\n"
        <<"- Snapshot: `"<<report.fused_snapshot.snapshot_id<<"`\n- Human assessment: blind and completed before model comparison\n\n"
        <<"## Source-separated comparison\n\n| Skill | Game only | Training only | Fused | Confidence | Game weight | Training weight | Human | Agreement | Human transfer |\n"
        <<"|---|---:|---:|---:|---:|---:|---:|---:|---|---|\n"<<std::fixed<<std::setprecision(6);
    for(const auto& row:report.skills){out<<"| "<<player::skill_name(row.skill)<<" | "<<row.game_only_estimate<<" | "<<row.training_only_estimate
        <<" | "<<row.fused_estimate<<" | "<<row.fused_confidence<<" | "<<row.game_effective_weight<<" | "<<row.training_effective_weight<<" | ";
        if(row.human.estimated_level)out<<*row.human.estimated_level;else out<<"Unknown";
        out<<" | "<<row.agreement<<" | "<<transfer_name(row.human.transfer)<<" |\n";}
    out<<"\n## Provenance\n\n- Engine: `"<<manifest.engine_identity<<"`\n- Engine configuration: `"<<manifest.engine_config
       <<"`\n- Game analyzer: `"<<manifest.game_analyzer_version<<"`\n- Player Model: `"<<manifest.model_version
       <<"`\n- Taxonomy: `"<<manifest.taxonomy_version<<"`\n- Mapping: `"<<manifest.mapping_version
       <<"`\n- Training interpretation: `"<<manifest.training_policy_version<<"`\n\n"
       <<"## Decision boundary\n\nThis report compares evidence and human judgment. It does not tune PM1.1, infer transfer, or authorize Adaptive Training.\n";
    return out.str();
}

std::string json_report(const CalibrationManifest& manifest,const CalibrationReport& report) {
    std::ostringstream out;out<<std::fixed<<std::setprecision(8)<<"{\"schema\":\"pm-calibration-report/1.0\",\"datasetId\":\""
        <<json_escape(manifest.dataset_id)<<"\",\"datasetDigest\":\""<<report.dataset_digest<<"\",\"playerId\":\""
        <<json_escape(manifest.player_id)<<"\",\"asOfTimestampMs\":"<<manifest.as_of_timestamp_ms<<",\"gameCount\":"<<report.game_count
        <<",\"gameEvidenceCount\":"<<report.game_evidence_count<<",\"trainingEvidenceCount\":"<<report.training_evidence_count
        <<",\"snapshotId\":\""<<report.fused_snapshot.snapshot_id<<"\",\"skills\":[";
    for(std::size_t index=0;index<report.skills.size();++index){if(index)out<<',';const auto& row=report.skills[index];out<<"{\"skill\":\""
        <<player::skill_key(row.skill)<<"\",\"gameOnlyEstimate\":"<<row.game_only_estimate<<",\"trainingOnlyEstimate\":"<<row.training_only_estimate
        <<",\"fusedEstimate\":"<<row.fused_estimate<<",\"fusedConfidence\":"<<row.fused_confidence
        <<",\"gameEffectiveWeight\":"<<row.game_effective_weight<<",\"trainingEffectiveWeight\":"<<row.training_effective_weight
        <<",\"gameWeightedSignal\":"<<row.game_weighted_signal<<",\"trainingWeightedSignal\":"<<row.training_weighted_signal<<",\"humanEstimate\":";
        if(row.human.estimated_level)out<<*row.human.estimated_level;else out<<"null";out<<",\"humanConfidence\":";
        if(row.human.confidence)out<<*row.human.confidence;else out<<"null";out<<",\"agreement\":\""<<row.agreement
        <<"\",\"humanTransfer\":\""<<transfer_name(row.human.transfer)<<"\",\"supportingEvidenceIds\":[";
        const auto& ids=skill_state(report.fused_snapshot,row.skill).supporting_evidence_ids;for(std::size_t id=0;id<ids.size();++id){if(id)out<<',';out<<'"'<<json_escape(ids[id])<<'"';}
        out<<"],\"humanSupportingGameIds\":[";for(std::size_t id=0;id<row.human.supporting_game_ids.size();++id){if(id)out<<',';out<<'"'<<json_escape(row.human.supporting_game_ids[id])<<'"';}
        out<<"],\"notes\":\""<<json_escape(row.human.notes)<<"\"}";}
    out<<"]}\n";return out.str();
}

} // namespace

std::optional<CalibrationManifest> load_manifest(const std::filesystem::path& path,std::string* error) {
    if(error)error->clear();auto bytes=read_file(path,error);if(!bytes)return std::nullopt;
    auto fields=FlatJsonParser(*bytes).parse(error);if(!fields)return std::nullopt;
    const std::set<std::string> expected{"schema","dataset_id","player_id","as_of_timestamp_ms","games_index","game_evidence",
        "training_evidence","human_assessment","engine_identity","engine_config","game_analyzer_version","model_version",
        "taxonomy_version","mapping_version","training_policy_version"};
    for(const auto& [key,value]:*fields){static_cast<void>(value);if(!expected.contains(key)){fail(error,"unknown manifest key: "+key);return std::nullopt;}}
    for(const auto& key:expected)if(!fields->contains(key)||fields->at(key).text.empty()){fail(error,"missing manifest key: "+key);return std::nullopt;}
    for(const auto& key:expected)if((key=="as_of_timestamp_ms")==fields->at(key).is_string){fail(error,"manifest field has the wrong JSON type: "+key);return std::nullopt;}
    const auto value=[&](std::string_view key)->const std::string&{return fields->at(std::string(key)).text;};
    CalibrationManifest result;result.schema=value("schema");result.dataset_id=value("dataset_id");result.player_id=value("player_id");
    if(result.schema!="pm-calibration-manifest/1.0"||!parse_integer(value("as_of_timestamp_ms"),result.as_of_timestamp_ms)||result.as_of_timestamp_ms<0){
        fail(error,"invalid manifest schema or timestamp");return std::nullopt;}
    result.games_index=value("games_index");result.game_evidence=value("game_evidence");result.training_evidence=value("training_evidence");
    result.human_assessment=value("human_assessment");result.engine_identity=value("engine_identity");result.engine_config=value("engine_config");
    result.game_analyzer_version=value("game_analyzer_version");result.model_version=value("model_version");result.taxonomy_version=value("taxonomy_version");
    result.mapping_version=value("mapping_version");result.training_policy_version=value("training_policy_version");return result;
}

std::optional<HumanAssessment> load_human_assessment(const std::filesystem::path& path,std::string* error) {
    if(error)error->clear();auto bytes=read_file(path,error);if(!bytes)return std::nullopt;std::istringstream lines(*bytes);std::string line;
    if(!std::getline(lines,line)){fail(error,"human assessment is empty");return std::nullopt;}auto header=split(line,'\t');HumanAssessment result;
    if(header.size()!=5||header[0]!="HA1"||header[1].empty()||header[2].empty()||!parse_integer(header[3],result.assessed_at_ms)||result.assessed_at_ms<0||header[4]!="BLIND"){
        fail(error,"invalid HA1 header or missing blind attestation");return std::nullopt;}
    result.player_id=header[1];result.assessor_pseudonym=header[2];result.blind=true;std::set<player::SkillId> seen;std::size_t number=1;
    while(std::getline(lines,line)){++number;if(line.empty())continue;const auto fields=split(line,'\t');if(fields.size()!=6){fail(error,"invalid HA1 row "+std::to_string(number));return std::nullopt;}
        auto skill=player::skill_id_from_key(fields[0]);if(!skill||!seen.insert(*skill).second){fail(error,"unknown or duplicate HA1 skill");return std::nullopt;}
        HumanSkillAssessment item;item.skill=*skill;if(fields[1]!="NA"){double value=0.0;if(!parse_double(fields[1],value)||value<0.0||value>1.0){fail(error,"invalid human estimate");return std::nullopt;}item.estimated_level=value;}
        if(fields[2]!="NA"){double value=0.0;if(!parse_double(fields[2],value)||value<0.0||value>1.0){fail(error,"invalid human confidence");return std::nullopt;}item.confidence=value;}
        if(item.estimated_level.has_value()!=item.confidence.has_value()){
            fail(error,"human estimate and confidence must both be known or both be NA");return std::nullopt;}
        if(fields[3]=="SUPPORTED")item.transfer=TransferAssessment::Supported;else if(fields[3]=="NOT_SUPPORTED")item.transfer=TransferAssessment::NotSupported;
        else if(fields[3]!="UNKNOWN"){fail(error,"invalid transfer assessment");return std::nullopt;}
        if(!fields[4].empty()){for(const auto id:split(fields[4],',')){if(id.empty()){fail(error,"empty supporting game ID");return std::nullopt;}item.supporting_game_ids.emplace_back(id);}
            std::sort(item.supporting_game_ids.begin(),item.supporting_game_ids.end());if(std::adjacent_find(item.supporting_game_ids.begin(),item.supporting_game_ids.end())!=item.supporting_game_ids.end()){
                fail(error,"duplicate supporting game ID");return std::nullopt;}}
        auto notes=hex_decode(fields[5]);if(!notes){fail(error,"invalid hexadecimal HA1 notes");return std::nullopt;}item.notes=std::move(*notes);result.skills.push_back(std::move(item));}
    if(result.skills.size()!=player::skill_definitions_v1().size()){fail(error,"HA1 must assess every modeled skill");return std::nullopt;}
    std::sort(result.skills.begin(),result.skills.end(),[](const auto& left,const auto& right){return static_cast<int>(left.skill)<static_cast<int>(right.skill);});return result;
}

std::optional<CalibrationReport> run_calibration(const std::filesystem::path& manifest_path,CalibrationOptions options,std::string* error) {
    if(error)error->clear();if(options.minimum_games==0){fail(error,"minimum game count must be positive");return std::nullopt;}
    auto manifest=load_manifest(manifest_path,error);if(!manifest)return std::nullopt;const auto base=manifest_path.parent_path();
    const player::PlayerModel model;if(manifest->model_version!=model.config().model_version||manifest->taxonomy_version!=model.graph().version()||
       manifest->mapping_version!=model.mapping().version()||manifest->training_policy_version!=model.training_policy().config().version){
        fail(error,"manifest model coordinates are incompatible with this runner");return std::nullopt;}
    auto games=load_games(*manifest,base,options.minimum_games,error);if(!games)return std::nullopt;
    auto game_evidence=load_game_evidence(*manifest,base,*games,error);if(!game_evidence)return std::nullopt;
    auto training=load_training_evidence(*manifest,base,error);if(!training)return std::nullopt;
    auto assessment_path=relative_input_path(base,manifest->human_assessment,"human_assessment",error);if(!assessment_path)return std::nullopt;
    auto human=load_human_assessment(*assessment_path,error);if(!human)return std::nullopt;
    if(!human->blind||human->player_id!=manifest->player_id){fail(error,"human assessment does not match the manifest");return std::nullopt;}
    std::set<std::string> game_ids;for(const auto& game:*games)game_ids.insert(game.game_id);
    for(const auto& item:human->skills)for(const auto& id:item.supporting_game_ids)if(!game_ids.contains(id)){
        fail(error,"human assessment references an unlisted game");return std::nullopt;}
    std::string build_error;const auto game_snapshot=model.build(manifest->player_id,manifest->as_of_timestamp_ms,*game_evidence,{},&build_error);
    if(game_snapshot.snapshot_id.empty()){fail(error,"game-only model rebuild failed: "+build_error);return std::nullopt;}
    const auto training_snapshot=model.build(manifest->player_id,manifest->as_of_timestamp_ms,{},*training,&build_error);
    if(training_snapshot.snapshot_id.empty()){fail(error,"training-only model rebuild failed: "+build_error);return std::nullopt;}
    const auto fused=model.build(manifest->player_id,manifest->as_of_timestamp_ms,*game_evidence,*training,&build_error);
    if(fused.snapshot_id.empty()){fail(error,"fused model rebuild failed: "+build_error);return std::nullopt;}
    CalibrationReport report;report.dataset_id=manifest->dataset_id;report.game_count=games->size();report.game_evidence_count=game_evidence->size();
    report.training_evidence_count=training->size();report.fused_snapshot=fused;
    std::string canonical;auto add=[&](std::string_view value){canonical+=std::to_string(value.size());canonical+=':';canonical.append(value);};
    add(manifest->schema);add(manifest->dataset_id);add(manifest->player_id);add(std::to_string(manifest->as_of_timestamp_ms));
    add(manifest->engine_identity);add(manifest->engine_config);add(manifest->game_analyzer_version);add(manifest->model_version);
    add(manifest->taxonomy_version);add(manifest->mapping_version);add(manifest->training_policy_version);
    for(const auto& game:*games){add("game");add(game.game_id);add(std::to_string(game.timestamp_ms));add(game.hash);add(digest(game.bytes));}
    std::vector<std::string> serialized_games;for(const auto& item:*game_evidence)serialized_games.push_back(player_evidence::serialize(item));
    std::vector<std::string> serialized_training;for(const auto& item:*training)serialized_training.push_back(training_result::serialize(item));
    std::sort(serialized_games.begin(),serialized_games.end());std::sort(serialized_training.begin(),serialized_training.end());
    for(const auto& item:serialized_games){add("game-evidence");add(item);}
    for(const auto& item:serialized_training){add("training-evidence");add(item);}
    add("human");add(human->player_id);add(human->assessor_pseudonym);add(std::to_string(human->assessed_at_ms));add("blind");
    for(const auto& item:human->skills){add("skill");add(player::skill_key(item.skill));
        add(item.estimated_level?canonical_double(*item.estimated_level):"NA");add(item.confidence?canonical_double(*item.confidence):"NA");
        add(transfer_name(item.transfer));for(const auto& id:item.supporting_game_ids){add("game-id");add(id);}add("notes");add(item.notes);}
    report.dataset_digest=digest(canonical);
    for(const auto& definition:player::skill_definitions_v1()){const auto& game=skill_state(game_snapshot,definition.id);const auto& trained=skill_state(training_snapshot,definition.id);
        const auto& combined=skill_state(fused,definition.id);const auto human_it=std::find_if(human->skills.begin(),human->skills.end(),[&](const auto& value){return value.skill==definition.id;});
        const auto ledger=ledger_for(definition.id,*game_evidence,*training,model,manifest->as_of_timestamp_ms);
        const double reconstructed=(model.config().prior_strength*model.config().neutral_prior+ledger.game_weighted+ledger.training_weighted)/
            (model.config().prior_strength+ledger.game_weight+ledger.training_weight);
        if(std::abs(reconstructed-combined.estimated_level)>1e-12){fail(error,"calibration ledger does not reconcile with production");return std::nullopt;}
        report.skills.push_back({definition.id,game.estimated_level,trained.estimated_level,combined.estimated_level,combined.confidence,
            ledger.game_weight,ledger.training_weight,ledger.game_weighted,ledger.training_weighted,combined.game_evidence_count,
            combined.training_evidence_count,*human_it,agreement(*human_it,combined.estimated_level)});}
    report.markdown=markdown_report(*manifest,report);report.json=json_report(*manifest,report);return report;
}

bool write_report(const CalibrationReport& report,const std::filesystem::path& output_directory,std::string* error) {
    if(error)error->clear();std::error_code filesystem_error;std::filesystem::create_directories(output_directory,filesystem_error);
    if(filesystem_error)return fail(error,"cannot create report directory: "+filesystem_error.message());
    const std::vector<std::pair<std::filesystem::path,std::string>> outputs{{output_directory/"summary.md",report.markdown},
        {output_directory/"results.json",report.json},{output_directory/"snapshot.pm1",player::serialize(report.fused_snapshot)}};
    for(const auto& [path,contents]:outputs){std::ofstream output(path,std::ios::binary|std::ios::trunc);output<<contents;
        if(!output)return fail(error,"cannot write report file: "+path.string());}
    return true;
}

} // namespace chess_coach::calibration
