#include "chess_coach/player/player_model.h"

#include <algorithm>
#include <cassert>
#include <iostream>

using namespace chess_coach;
using namespace chess_coach::diagnosis;
using namespace chess_coach::player;
using namespace chess_coach::player_evidence;

namespace {

constexpr std::int64_t day=24LL*60*60*1000;
constexpr std::int64_t now=200LL*day;

PlayerEvidence observation(std::string id,DiagnosisType type,std::string game,
                           std::int64_t timestamp,double confidence=0.9,
                           DiagnosisSeverity severity=DiagnosisSeverity::Major,
                           EvidenceRole role=EvidenceRole::Primary) {
    EvidenceSource source;
    source.diagnosis_version="chess-diagnosis/1.0";
    source.diagnosis_report_version="chess-diagnosis/1.0";
    source.game_hash="hash-"+game;
    source.engine_identity="stockfish:test";
    source.engine_config="threads=1";
    source.game_analyzer_version="game-analyzer/1.0";
    std::size_t identity_coordinate=0;
    for(const unsigned char byte:id)identity_coordinate=identity_coordinate*131+byte;
    source.conclusion_index=identity_coordinate;
    ChessContext context;
    context.moved_piece=PieceType::Queen;
    context.from_square="d1";context.to_square="h5";context.played_move="d1h5";
    const std::string source_version_key=source.game_hash+"|"+source.engine_identity+"|"+
        source.engine_config+"|"+source.game_analyzer_version+"|"+source.diagnosis_report_version;
    const std::string canonical_id=stable_evidence_id("player-evidence/1.0","player-1",game,0,
        timestamp,type,role,source.conclusion_index,source.diagnosis_version,source_version_key);
    return {canonical_id,"player-1",std::move(game),0,timestamp,type,severity,
            confidence,role,std::move(context),std::move(source)};
}

const PlayerSkillState& state(const ModelSnapshot& snapshot,SkillId skill) {
    const auto found=std::find_if(snapshot.skills.begin(),snapshot.skills.end(),
        [skill](const auto& candidate){return candidate.skill==skill;});
    assert(found!=snapshot.skills.end());return *found;
}

std::vector<PlayerEvidence> repeated(std::size_t count,bool independent_games,
                                     std::int64_t timestamp=now-day) {
    std::vector<PlayerEvidence> result;
    for(std::size_t index=0;index<count;++index)
        result.push_back(observation("e-"+std::to_string(index),DiagnosisType::HangingPiece,
            independent_games?"game-"+std::to_string(index):"one-game",timestamp));
    return result;
}

void test_taxonomy_and_mapping_are_explicit_and_versioned() {
    std::string error;
    assert(skill_graph_v1().validate(&error)&&error.empty());
    assert(evidence_mapping_v1().validate(&error)&&error.empty());
    assert(skill_graph_v1().version()=="skill-taxonomy/1.0");
    assert(evidence_mapping_v1().version()=="skill-mapping/1.0");
    for(const auto& definition:skill_definitions_v1()){
        bool mapped=false;
        for(const auto& rule:evidence_mapping_v1().rules())if(rule.skill==definition.id)mapped=true;
        assert(mapped);
    }
    const auto hanging=evidence_mapping_v1().rules_for(DiagnosisType::HangingPiece);
    assert(hanging.size()==2);
    assert(std::any_of(hanging.begin(),hanging.end(),[](const auto* rule){
        return rule->skill==SkillId::ThreatRecognition&&rule->weight==1.0&&
            rule->direction==MappingDirection::Challenges&&
            rule->evidence_type==MappedEvidenceType::GameDiagnosis;
    }));
}

void test_unknown_states_do_not_invent_knowledge() {
    std::string error;
    const auto snapshot=PlayerModel{}.build("player-1",now,{},&error);
    assert(error.empty()&&!snapshot.snapshot_id.empty());
    assert(snapshot.skills.size()==skill_definitions_v1().size());
    for(const auto& skill:snapshot.skills){
        assert(skill.estimated_level==0.5&&skill.confidence==0.0);
        assert(skill.evidence_count==0&&skill.independent_game_count==0);
        assert(!skill.recent_performance&&!skill.historical_performance);
        assert(skill.trend==SkillTrend::Unknown);
        assert(skill.retention==RetentionEstimate::Unknown);
        assert(!skill.last_observed_at_ms&&skill.supporting_evidence_ids.empty());
    }
}

void test_mapping_aggregation_and_audit_chain() {
    const std::vector<PlayerEvidence> evidence{
        observation("hang-1",DiagnosisType::HangingPiece,"game-a",now-day),
        observation("king-1",DiagnosisType::KingExposure,"game-b",now-day)
    };
    const auto snapshot=PlayerModel{}.build("player-1",now,evidence);
    const auto& threat=state(snapshot,SkillId::ThreatRecognition);
    const auto& material=state(snapshot,SkillId::MaterialSafety);
    const auto& king=state(snapshot,SkillId::KingSafety);
    assert(threat.evidence_count==1&&threat.supporting_evidence_ids==
        std::vector<std::string>{evidence[0].evidence_id()});
    assert(material.evidence_count==1&&material.supporting_evidence_ids==
        std::vector<std::string>{evidence[0].evidence_id()});
    assert(king.evidence_count==1&&king.supporting_evidence_ids==
        std::vector<std::string>{evidence[1].evidence_id()});
    assert(threat.estimated_level<0.5&&king.estimated_level<0.5);
}

void test_frequency_is_not_treated_as_exposure_or_independence() {
    const auto ten_in_one=PlayerModel{}.build("player-1",now,repeated(10,false));
    const auto three_independent=PlayerModel{}.build("player-1",now,repeated(3,true));
    const auto& one_game=state(ten_in_one,SkillId::ThreatRecognition);
    const auto& three_games=state(three_independent,SkillId::ThreatRecognition);
    assert(one_game.evidence_count==10&&one_game.independent_game_count==1);
    assert(three_games.evidence_count==3&&three_games.independent_game_count==3);
    assert(one_game.confidence<three_games.confidence);
    assert(one_game.estimated_level>three_games.estimated_level);
}

void test_confidence_increases_without_becoming_the_estimate() {
    const auto few=PlayerModel{}.build("player-1",now,repeated(3,true));
    const auto many=PlayerModel{}.build("player-1",now,repeated(40,true));
    const auto& few_state=state(few,SkillId::ThreatRecognition);
    const auto& many_state=state(many,SkillId::ThreatRecognition);
    assert(few_state.confidence<many_state.confidence);
    assert(few_state.confidence<0.4&&many_state.confidence>0.75);
    assert(many_state.confidence!=many_state.estimated_level);
}

void test_recency_and_trend() {
    std::vector<PlayerEvidence> improving;
    for(int index=0;index<3;++index){
        improving.push_back(observation("old-"+std::to_string(index),DiagnosisType::HangingPiece,
            "old-game-"+std::to_string(index),now-80*day,1.0,DiagnosisSeverity::Critical));
        improving.push_back(observation("new-"+std::to_string(index),DiagnosisType::HangingPiece,
            "new-game-"+std::to_string(index),now-5*day,0.5,DiagnosisSeverity::Minor));
    }
    const auto snapshot=PlayerModel{}.build("player-1",now,improving);
    const auto& threat=state(snapshot,SkillId::ThreatRecognition);
    assert(threat.recent_performance&&threat.historical_performance);
    assert(*threat.recent_performance>*threat.historical_performance);
    assert(threat.trend==SkillTrend::Improving);
    assert(threat.retention==RetentionEstimate::Unknown);

    const auto old=PlayerModel{}.build("player-1",now,
        {observation("old-only",DiagnosisType::HangingPiece,"game",now-120*day)});
    const auto recent=PlayerModel{}.build("player-1",now,
        {observation("recent-only",DiagnosisType::HangingPiece,"game",now-day)});
    assert(state(old,SkillId::ThreatRecognition).estimated_level>
           state(recent,SkillId::ThreatRecognition).estimated_level);

    std::vector<PlayerEvidence> declining;
    std::vector<PlayerEvidence> stable;
    for(int index=0;index<3;++index){
        declining.push_back(observation("declining-old-"+std::to_string(index),
            DiagnosisType::HangingPiece,"declining-old-game-"+std::to_string(index),
            now-80*day,0.5,DiagnosisSeverity::Minor));
        declining.push_back(observation("declining-new-"+std::to_string(index),
            DiagnosisType::HangingPiece,"declining-new-game-"+std::to_string(index),
            now-5*day,1.0,DiagnosisSeverity::Critical));
        stable.push_back(observation("stable-old-"+std::to_string(index),
            DiagnosisType::HangingPiece,"stable-old-game-"+std::to_string(index),
            now-80*day,0.8,DiagnosisSeverity::Major));
        stable.push_back(observation("stable-new-"+std::to_string(index),
            DiagnosisType::HangingPiece,"stable-new-game-"+std::to_string(index),
            now-5*day,0.8,DiagnosisSeverity::Major));
    }
    assert(state(PlayerModel{}.build("player-1",now,declining),SkillId::ThreatRecognition).trend==
           SkillTrend::Declining);
    assert(state(PlayerModel{}.build("player-1",now,stable),SkillId::ThreatRecognition).trend==
           SkillTrend::Stable);
}

void test_determinism_serialization_and_invalidation() {
    auto evidence=repeated(4,true);
    std::vector<PlayerEvidence> reversed(evidence.rbegin(),evidence.rend());
    const PlayerModel model;
    const auto first=model.build("player-1",now,evidence);
    const auto second=model.build("player-1",now,reversed);
    assert(first==second);
    const std::string encoded=serialize(first);
    std::string error;
    const auto decoded=deserialize_model_snapshot(encoded,&error);
    assert(decoded&&error.empty()&&*decoded==first&&model.accepts(*decoded));

    std::string tampered=encoded;
    const std::size_t id=tampered.find("706d315f"); // pm1_ in hex
    assert(id!=std::string::npos);tampered[id]=tampered[id]=='7'?'6':'7';
    assert(!deserialize_model_snapshot(tampered,&error)&&!error.empty());
    assert(!deserialize_model_snapshot(encoded+"|trailing",&error)&&!error.empty());

    PlayerModelConfig changed;changed.recency_half_life_ms+=day;
    assert(!PlayerModel{changed}.accepts(first));
    ModelSnapshot old_version=first;old_version.model_version="player-model/0.9";
    assert(!model.accepts(old_version));
    ModelSnapshot old_mapping=first;old_mapping.mapping_version="skill-mapping/0.9";
    assert(!model.accepts(old_mapping));
    ModelSnapshot old_taxonomy=first;old_taxonomy.taxonomy_version="skill-taxonomy/0.9";
    assert(!model.accepts(old_taxonomy));
}

void test_invalid_inputs_are_rejected_and_duplicates_are_idempotent() {
    const PlayerModel model;
    std::string error;
    auto item=observation("same",DiagnosisType::HangingPiece,"game",now-day);
    const auto duplicate=model.build("player-1",now,{item,item},&error);
    assert(error.empty()&&state(duplicate,SkillId::ThreatRecognition).evidence_count==1);
    ChessContext changed=item.context();changed.best_move="a1a8";
    PlayerEvidence conflicting(item.evidence_id(),item.player_id(),item.game_id(),item.move_index(),
        item.timestamp_ms(),item.diagnosis_type(),item.severity(),item.confidence(),item.role(),
        std::move(changed),item.source(),item.schema_version());
    assert(model.build("player-1",now,{item,conflicting},&error).snapshot_id.empty());
    assert(!error.empty());
    assert(model.build("another-player",now,{item},&error).snapshot_id.empty());
    assert(model.build("player-1",now,{observation("future",DiagnosisType::HangingPiece,
        "game",now+1)},&error).snapshot_id.empty());

    EvidenceMapping invalid("bad",{{DiagnosisType::None,SkillId::ThreatRecognition,1.0,
                                    MappingDirection::Challenges}});
    assert(!invalid.validate(&error)&&!error.empty());
    PlayerModelConfig invalid_config;invalid_config.recency_half_life_ms=0;
    assert(PlayerModel{invalid_config}.build("player-1",now,{},&error).snapshot_id.empty());
}

} // namespace

int main() {
    test_taxonomy_and_mapping_are_explicit_and_versioned();
    test_unknown_states_do_not_invent_knowledge();
    test_mapping_aggregation_and_audit_chain();
    test_frequency_is_not_treated_as_exposure_or_independence();
    test_confidence_increases_without_becoming_the_estimate();
    test_recency_and_trend();
    test_determinism_serialization_and_invalidation();
    test_invalid_inputs_are_rejected_and_duplicates_are_idempotent();
    std::cout<<"all player model tests passed\n";
}
