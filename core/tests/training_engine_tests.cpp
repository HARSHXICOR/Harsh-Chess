#include "chess_coach/training/training_engine.h"

#include "chess_coach/coaching/coaching_policy.h"
#include "chess_coach/player/player_model.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>

using namespace chess_coach;
using namespace chess_coach::coaching;
using namespace chess_coach::diagnosis;
using namespace chess_coach::player;
using namespace chess_coach::player_evidence;
using namespace chess_coach::training;

namespace {

#ifndef BUNDLED_TRAINING_CATALOG_PATH
#error BUNDLED_TRAINING_CATALOG_PATH must identify the checked-in starter catalog
#endif

constexpr std::int64_t day=24LL*60*60*1000;
constexpr std::int64_t now=400LL*day;

PlayerEvidence observation(std::string seed,DiagnosisType type,std::string game,
                           double confidence=0.9,
                           DiagnosisSeverity severity=DiagnosisSeverity::Major) {
    EvidenceSource source;source.diagnosis_version="chess-diagnosis/1.0";
    source.diagnosis_report_version="chess-diagnosis/1.0";source.game_hash="hash-"+game;
    source.engine_identity="stockfish:test";source.engine_config="threads=1";
    source.game_analyzer_version="game-analyzer/1.0";
    for(const unsigned char byte:seed)source.conclusion_index=source.conclusion_index*131+byte;
    ChessContext context;context.moved_piece=PieceType::Queen;
    context.from_square="d1";context.to_square="h5";context.played_move="d1h5";
    const std::string source_key=source.game_hash+"|"+source.engine_identity+"|"+
        source.engine_config+"|"+source.game_analyzer_version+"|"+source.diagnosis_report_version;
    const std::string id=stable_evidence_id("player-evidence/1.0","player-1",game,0,now-day,
        type,EvidenceRole::Primary,source.conclusion_index,source.diagnosis_version,source_key);
    return {id,"player-1",std::move(game),0,now-day,type,severity,confidence,
            EvidenceRole::Primary,std::move(context),std::move(source)};
}

void append_observations(std::vector<PlayerEvidence>& target,DiagnosisType type,
                         std::string prefix,std::size_t count,double confidence=0.9,
                         DiagnosisSeverity severity=DiagnosisSeverity::Major) {
    for(std::size_t index=0;index<count;++index)target.push_back(observation(
        prefix+std::to_string(index),type,prefix+"-game-"+std::to_string(index),confidence,severity));
}

ModelSnapshot build_model(const std::vector<PlayerEvidence>& evidence) {
    std::string error;auto model=PlayerModel{}.build("player-1",now,evidence,&error);
    assert(error.empty());return model;
}

CoachingDecision selected_decision() {
    std::vector<PlayerEvidence> evidence;
    append_observations(evidence,DiagnosisType::HangingPiece,"threat",8,1.0,
                        DiagnosisSeverity::Critical);
    append_observations(evidence,DiagnosisType::KingExposure,"king",4,0.8,
                        DiagnosisSeverity::Moderate);
    const auto model=build_model(evidence);
    auto decision=CoachingPolicy{}.decide(model,{
        {SkillId::ThreatRecognition,true,1.0},{SkillId::KingSafety,true,1.0}});
    assert(decision.primary_skill==SkillId::ThreatRecognition);
    assert(decision.secondary_skills==std::vector<SkillId>{SkillId::KingSafety});
    return decision;
}

TrainingContent content(SkillId skill,std::size_t index,
                        TrainingDifficulty difficulty=TrainingDifficulty::Foundation) {
    static const std::vector<std::string> moves{"b1c3","d2d4","e2e4","g1f3"};
    TrainingContent result;
    result.fen="rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    result.skill=skill;
    result.task_type=index%2==0?TrainingTaskType::FindBestMove:TrainingTaskType::FindDefensiveMove;
    result.difficulty=difficulty;
    result.solution_moves={moves[index%moves.size()]};
    result.acceptable_moves=result.solution_moves;
    result.explanation_reference="concept://"+std::string(skill_key(skill));
    result.source={TrainingContentSourceKind::Curated,"test-source","1.0"};
    result.metadata={{"index",std::to_string(index)}};
    result.content_id=stable_training_content_id(result);
    assert(validate_training_content(result));return result;
}

std::vector<TrainingContent> catalog_content(std::size_t primary_count=15,
                                             std::size_t secondary_count=6) {
    std::vector<TrainingContent> result;
    for(std::size_t index=0;index<primary_count;++index)
        result.push_back(content(SkillId::ThreatRecognition,index,
            static_cast<TrainingDifficulty>(1+index%3)));
    for(std::size_t index=0;index<secondary_count;++index)
        result.push_back(content(SkillId::KingSafety,100+index,
            static_cast<TrainingDifficulty>(1+index%3)));
    return result;
}

void test_content_is_a_real_validated_chess_interaction() {
    auto item=content(SkillId::ThreatRecognition,1);
    std::string error;
    assert(validate_training_content(item,&error)&&error.empty());
    const std::string encoded=training::serialize(item);
    const auto decoded=deserialize_training_content(encoded,&error);
    assert(decoded&&*decoded==item&&error.empty());

    auto illegal=item;illegal.solution_moves={"e2e5"};illegal.acceptable_moves={"e2e5"};
    illegal.content_id=stable_training_content_id(illegal);
    assert(!validate_training_content(illegal,&error)&&!error.empty());
    auto tampered=item;tampered.fen="not a FEN";
    assert(!validate_training_content(tampered,&error));
    auto noncanonical=item;noncanonical.content_id="tc1_00000000000000000000000000000000";
    assert(!validate_training_content(noncanonical,&error));

    std::string damaged=encoded;const auto id=damaged.find("7463315f"); // tc1_ in hex
    assert(id!=std::string::npos);damaged[id]=damaged[id]=='7'?'6':'7';
    assert(!deserialize_training_content(damaged,&error));
    assert(!deserialize_training_content(encoded+"|00",&error));
}

void test_memory_and_file_catalogs_are_deterministic() {
    auto items=catalog_content(4,2);auto reversed=items;std::reverse(reversed.begin(),reversed.end());
    MemoryTrainingContentCatalog first(items),second(reversed);
    assert(first.valid()&&second.valid()&&first.all()==second.all());
    const auto threats=first.for_skill(SkillId::ThreatRecognition);
    assert(threats.size()==4&&std::is_sorted(threats.begin(),threats.end(),[](const auto& left,
        const auto& right){if(left.difficulty!=right.difficulty)return left.difficulty<right.difficulty;
            return left.content_id<right.content_id;}));
    assert(first.find(items.front().content_id)==items.front());

    auto duplicate=items;duplicate.push_back(items.front());
    assert(!MemoryTrainingContentCatalog(duplicate).valid());
    const auto unique=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto path=std::filesystem::temp_directory_path()/
        ("chess-coach-training-"+std::to_string(unique)+".tc1");
    {
        std::ofstream output(path);for(const auto& item:items)output<<training::serialize(item)<<'\n';
    }
    FileTrainingContentCatalog file(path);
    assert(file.valid()&&file.all()==first.all());
    {std::ofstream output(path);output<<"malformed\n";}
    assert(!FileTrainingContentCatalog(path).valid());
    std::error_code ignored;std::filesystem::remove(path,ignored);
}

void test_checked_in_starter_catalog_is_legal_and_covers_every_skill() {
    FileTrainingContentCatalog catalog(BUNDLED_TRAINING_CATALOG_PATH);
    assert(catalog.valid()&&catalog.all().size()==skill_definitions_v1().size());
    for(const auto& definition:skill_definitions_v1()){
        const auto items=catalog.for_skill(definition.id);assert(items.size()==1);
        assert(validate_training_content(items.front()));
    }
}

void test_deterministic_session_generation_and_allocation() {
    const auto decision=selected_decision();
    auto items=catalog_content();auto reversed=items;std::reverse(reversed.begin(),reversed.end());
    MemoryTrainingContentCatalog first(items),second(reversed);
    const TrainingSessionRequest request{"player-1",20,now+1};
    const TrainingEngine engine;
    std::string error;
    const auto a=engine.generate(decision,first,request,&error);
    const auto b=engine.generate(decision,second,request,&error);
    assert(a&&b&&error.empty()&&*a==*b&&engine.accepts(*a,decision,first));
    assert(a->exercises.size()==14); // ceil(20 minutes / 90 seconds)
    std::size_t primary=0,secondary=0;std::set<std::string> content_ids;
    for(std::size_t index=0;index<a->exercises.size();++index){
        const auto& exercise=a->exercises[index];assert(exercise.ordinal==index);
        assert(validate_training_content(exercise.content));
        assert(content_ids.insert(exercise.content.content_id).second);
        if(exercise.content.skill==SkillId::ThreatRecognition)++primary;
        if(exercise.content.skill==SkillId::KingSafety)++secondary;
    }
    assert(primary==10&&secondary==4);
    assert(a->coaching_decision_id==decision.decision_id&&
           a->model_snapshot_id==decision.model_snapshot_id);
}

void test_missing_content_and_duration_bounds() {
    const auto decision=selected_decision();const TrainingEngine engine;
    const TrainingSessionRequest request{"player-1",20,now+1};
    MemoryTrainingContentCatalog no_primary({content(SkillId::KingSafety,1)});
    std::string error;assert(!engine.generate(decision,no_primary,request,&error)&&!error.empty());
    MemoryTrainingContentCatalog primary_only(catalog_content(3,0));
    const auto short_session=engine.generate(decision,primary_only,request,&error);
    assert(short_session&&short_session->exercises.size()==3);
    for(const auto& exercise:short_session->exercises)
        assert(exercise.content.skill==SkillId::ThreatRecognition);
    MemoryTrainingContentCatalog large(catalog_content(30,10));
    const auto bounded=engine.generate(decision,large,{"player-1",1000,now+1},&error);
    assert(bounded&&bounded->exercises.size()==engine.config().maximum_exercises);
}

void test_session_serialization_and_invalidation() {
    const auto decision=selected_decision();MemoryTrainingContentCatalog catalog(catalog_content());
    const TrainingEngine engine;const auto session=engine.generate(decision,catalog,{"player-1",20,now+1});
    assert(session);
    const std::string encoded=training::serialize(*session);std::string error;
    const auto decoded=deserialize_training_session(encoded,&error);
    assert(decoded&&*decoded==*session&&engine.accepts(*decoded,decision,catalog));
    std::string damaged=encoded;const auto id=damaged.find("7473315f"); // ts1_ in hex
    assert(id!=std::string::npos);damaged[id]=damaged[id]=='7'?'6':'7';
    assert(!deserialize_training_session(damaged,&error));
    assert(!deserialize_training_session(encoded+"|00",&error));

    TrainingEngineConfig changed;changed.seconds_per_exercise=60;
    assert(!TrainingEngine(changed).accepts(*session,decision,catalog));
    MemoryTrainingContentCatalog changed_catalog(catalog.all(),"training-catalog/2.0");
    assert(!engine.accepts(*session,decision,changed_catalog));
    auto changed_decision=decision;changed_decision.policy_version="coaching-policy/2.0";
    assert(!engine.accepts(*session,changed_decision,catalog));
}

void test_invalid_requests_and_unknown_decisions_stop_generation() {
    const auto decision=selected_decision();MemoryTrainingContentCatalog catalog(catalog_content());
    const TrainingEngine engine;std::string error;
    assert(!engine.generate(decision,catalog,{"wrong-player",20,now+1},&error));
    assert(!engine.generate(decision,catalog,{"player-1",0,now+1},&error));
    assert(!engine.generate(decision,catalog,{"player-1",20,decision.decided_at_ms-1},&error));
    const auto empty_model=build_model({});
    const auto unknown=CoachingPolicy{}.decide(empty_model,{{SkillId::ThreatRecognition,true,1.0}});
    assert(unknown.status==CoachingDecisionStatus::InsufficientEvidence);
    assert(!engine.generate(unknown,catalog,{"player-1",20,now+1},&error));
    TrainingEngineConfig invalid;invalid.primary_objective_share=0.0;
    assert(!TrainingEngine(invalid).generate(decision,catalog,{"player-1",20,now+1},&error));
}

} // namespace

int main() {
    test_content_is_a_real_validated_chess_interaction();
    test_memory_and_file_catalogs_are_deterministic();
    test_checked_in_starter_catalog_is_legal_and_covers_every_skill();
    test_deterministic_session_generation_and_allocation();
    test_missing_content_and_duration_bounds();
    test_session_serialization_and_invalidation();
    test_invalid_requests_and_unknown_decisions_stop_generation();
    std::cout<<"all training engine tests passed\n";
}
