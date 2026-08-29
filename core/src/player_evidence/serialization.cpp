#include "chess_coach/player_evidence/serialization.h"

#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>

namespace chess_coach::player_evidence {
namespace {

std::string encode(std::string_view value) {
    if (value.empty()) return "-";
    static constexpr char digits[] = "0123456789abcdef";
    std::string result;
    result.reserve(value.size()*2);
    for (unsigned char byte : value) {
        result += digits[byte >> 4];
        result += digits[byte & 0x0f];
    }
    return result;
}

std::optional<std::string> decode(std::string_view value) {
    if (value == "-") return std::string{};
    if (value.size()%2 != 0) return std::nullopt;
    auto nibble=[](char character)->int {
        if(character>='0'&&character<='9')return character-'0';
        if(character>='a'&&character<='f')return character-'a'+10;
        if(character>='A'&&character<='F')return character-'A'+10;
        return -1;
    };
    std::string result;
    result.reserve(value.size()/2);
    for(std::size_t index=0;index<value.size();index+=2){
        int high=nibble(value[index]),low=nibble(value[index+1]);
        if(high<0||low<0)return std::nullopt;
        result+=static_cast<char>((high<<4)|low);
    }
    return result;
}

template <typename Enum>
bool enum_in_range(int value, Enum minimum, Enum maximum) {
    return value >= static_cast<int>(minimum) && value <= static_cast<int>(maximum);
}

bool read_encoded(std::istream& input, std::string& output) {
    std::string token;
    if (!(input >> token)) return false;
    auto decoded=decode(token);
    if(!decoded)return false;
    output=std::move(*decoded);
    return true;
}

} // namespace

std::string serialize(const PlayerEvidence& evidence) {
    const auto& source=evidence.source();
    const auto& context=evidence.context();
    std::ostringstream output;
    output << std::setprecision(std::numeric_limits<double>::max_digits10)
           << "PE1 " << encode(evidence.evidence_id()) << ' ' << encode(evidence.player_id()) << ' '
           << encode(evidence.game_id()) << ' ' << evidence.move_index() << ' ' << evidence.timestamp_ms() << ' '
           << static_cast<int>(evidence.diagnosis_type()) << ' ' << static_cast<int>(evidence.severity()) << ' '
           << evidence.confidence() << ' ' << static_cast<int>(evidence.role()) << ' '
           << encode(evidence.schema_version()) << ' ' << static_cast<int>(source.kind) << ' '
           << encode(source.diagnosis_version) << ' ' << encode(source.diagnosis_report_version) << ' '
           << encode(source.game_hash) << ' ' << source.analysis_id << ' ' << encode(source.engine_identity) << ' '
           << encode(source.engine_config) << ' ' << encode(source.game_analyzer_version) << ' '
           << source.conclusion_index << ' ' << static_cast<int>(source.diagnosis_domain) << ' '
           << encode(source.diagnosis_detail) << ' ' << source.supporting_fact_codes.size();
    for(auto code:source.supporting_fact_codes)output<<' '<<static_cast<int>(code);
    output << ' ' << static_cast<int>(context.moved_piece) << ' ' << encode(context.from_square) << ' '
           << encode(context.to_square) << ' ' << (context.captured_piece?1:0);
    if(context.captured_piece)output<<' '<<static_cast<int>(*context.captured_piece);
    output<<' '<<(context.material_delta?1:0);if(context.material_delta)output<<' '<<*context.material_delta;
    output<<' '<<(context.centipawn_loss?1:0);if(context.centipawn_loss)output<<' '<<*context.centipawn_loss;
    output << ' ' << static_cast<int>(context.phase) << ' ' << encode(context.played_move) << ' '
           << encode(context.best_move) << ' ' << encode(context.best_reply) << ' '
           << context.best_reply_gives_check << ' ' << context.forced_mate_before << ' '
           << context.forced_mate_after;
    return output.str();
}

std::optional<PlayerEvidence> deserialize(std::string_view serialized, std::string* error) {
    if(error)error->clear();
    std::istringstream input{std::string(serialized)};
    std::string format,id,player,game,schema;
    std::size_t move_index=0,conclusion_index=0;
    std::int64_t timestamp=0;
    int diagnosis_type=0,severity=0,role=0,source_kind=0,domain=0;
    double confidence=0;
    EvidenceSource source;
    if(!(input>>format)||format!="PE1"||!read_encoded(input,id)||!read_encoded(input,player)||
       !read_encoded(input,game)||!(input>>move_index>>timestamp>>diagnosis_type>>severity>>confidence>>role)||
       !read_encoded(input,schema)||(input>>source_kind).fail()||!read_encoded(input,source.diagnosis_version)||
       !read_encoded(input,source.diagnosis_report_version)||!read_encoded(input,source.game_hash)||
       !(input>>source.analysis_id)||!read_encoded(input,source.engine_identity)||
       !read_encoded(input,source.engine_config)||!read_encoded(input,source.game_analyzer_version)||
       !(input>>conclusion_index>>domain)||!read_encoded(input,source.diagnosis_detail)){
        if(error)*error="invalid PlayerEvidence header";return std::nullopt;
    }
    if(!enum_in_range(diagnosis_type,diagnosis::DiagnosisType::None,diagnosis::DiagnosisType::TacticalOversight)||
       !enum_in_range(severity,diagnosis::DiagnosisSeverity::None,diagnosis::DiagnosisSeverity::Critical)||
       !enum_in_range(role,EvidenceRole::Primary,EvidenceRole::Secondary)||source_kind!=0||
       !enum_in_range(domain,diagnosis::EvidenceDomain::Engine,diagnosis::EvidenceDomain::Positional)||
       !std::isfinite(confidence)||confidence<0||confidence>1){
        if(error)*error="invalid PlayerEvidence enum or confidence";return std::nullopt;
    }
    source.kind=static_cast<EvidenceSourceKind>(source_kind);
    source.conclusion_index=conclusion_index;
    source.diagnosis_domain=static_cast<diagnosis::EvidenceDomain>(domain);
    std::size_t fact_count=0;if(!(input>>fact_count)||fact_count>256){if(error)*error="invalid fact count";return std::nullopt;}
    for(std::size_t index=0;index<fact_count;++index){int code=0;if(!(input>>code)||
        !enum_in_range(code,diagnosis::EvidenceCode::EvaluationChange,diagnosis::EvidenceCode::DiagnosisInference)){
        if(error)*error="invalid fact code";return std::nullopt;}source.supporting_fact_codes.push_back(static_cast<diagnosis::EvidenceCode>(code));}
    ChessContext context;
    int moved_piece=0,captured_present=0,captured_piece=0,material_present=0,cp_present=0,phase=0;
    int best_reply_check=0,mate_before=0,mate_after=0;
    if(!(input>>moved_piece)||!read_encoded(input,context.from_square)||!read_encoded(input,context.to_square)||
       !(input>>captured_present)){if(error)*error="invalid chess context";return std::nullopt;}
    if(captured_present&&!(input>>captured_piece)){if(error)*error="invalid captured piece";return std::nullopt;}
    if(!(input>>material_present)){if(error)*error="invalid material context";return std::nullopt;}
    int material=0;if(material_present&&!(input>>material)){if(error)*error="invalid material value";return std::nullopt;}
    if(!(input>>cp_present)){if(error)*error="invalid evaluation context";return std::nullopt;}
    int cp_loss=0;if(cp_present&&!(input>>cp_loss)){if(error)*error="invalid centipawn value";return std::nullopt;}
    if(!(input>>phase)||!read_encoded(input,context.played_move)||!read_encoded(input,context.best_move)||
       !read_encoded(input,context.best_reply)||!(input>>best_reply_check>>mate_before>>mate_after)){
        if(error)*error="invalid remaining chess context";return std::nullopt;}
    std::string trailing;if(input>>trailing){if(error)*error="unexpected trailing PlayerEvidence data";return std::nullopt;}
    if(!enum_in_range(moved_piece,PieceType::None,PieceType::King)||
       (captured_present&&!enum_in_range(captured_piece,PieceType::None,PieceType::King))||
       !enum_in_range(phase,GamePhase::Opening,GamePhase::Endgame)||captured_present<0||captured_present>1||
       material_present<0||material_present>1||cp_present<0||cp_present>1||best_reply_check<0||best_reply_check>1||
       mate_before<0||mate_before>1||mate_after<0||mate_after>1){if(error)*error="invalid chess context values";return std::nullopt;}
    context.moved_piece=static_cast<PieceType>(moved_piece);
    if(captured_present)context.captured_piece=static_cast<PieceType>(captured_piece);
    if(material_present)context.material_delta=material;
    if(cp_present)context.centipawn_loss=cp_loss;
    context.phase=static_cast<GamePhase>(phase);
    context.best_reply_gives_check=best_reply_check!=0;
    context.forced_mate_before=mate_before!=0;
    context.forced_mate_after=mate_after!=0;
    const auto type=static_cast<diagnosis::DiagnosisType>(diagnosis_type);
    const auto evidence_role=static_cast<EvidenceRole>(role);
    const std::string source_version_key=source.game_hash+"|"+source.engine_identity+"|"+source.engine_config+"|"+
        source.game_analyzer_version+"|"+source.diagnosis_report_version;
    const std::string expected=stable_evidence_id(schema,player,game,move_index,timestamp,type,evidence_role,
                                                  source.conclusion_index,source.diagnosis_version,source_version_key);
    if(id!=expected){if(error)*error="PlayerEvidence ID does not match canonical identity";return std::nullopt;}
    return PlayerEvidence(std::move(id),std::move(player),std::move(game),move_index,timestamp,type,
                          static_cast<diagnosis::DiagnosisSeverity>(severity),confidence,evidence_role,
                          std::move(context),std::move(source),std::move(schema));
}

} // namespace chess_coach::player_evidence
