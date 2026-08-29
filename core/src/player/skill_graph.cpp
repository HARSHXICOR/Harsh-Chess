#include "chess_coach/player/skill_graph.h"

#include <algorithm>
#include <set>

namespace chess_coach::player {

SkillGraph::SkillGraph(std::string version,std::vector<SkillGraphNode> nodes)
    :version_(std::move(version)),nodes_(std::move(nodes)){}

const SkillGraphNode* SkillGraph::find(std::string_view key) const {
    const auto found=std::find_if(nodes_.begin(),nodes_.end(),
        [key](const SkillGraphNode& node){return node.key==key;});
    return found==nodes_.end()?nullptr:&*found;
}

std::vector<const SkillGraphNode*> SkillGraph::children(std::string_view key) const {
    std::vector<const SkillGraphNode*> result;
    for(const auto& node:nodes_)
        if(node.parent_key&&*node.parent_key==key)result.push_back(&node);
    return result;
}

bool SkillGraph::validate(std::string* error) const {
    auto fail=[error](std::string message){if(error)*error=std::move(message);return false;};
    if(version_.empty())return fail("skill graph version is empty");
    if(nodes_.empty())return fail("skill graph is empty");
    std::set<std::string> keys;
    std::set<SkillId> skills;
    for(const auto& node:nodes_){
        if(node.key.empty()||node.display_name.empty())return fail("skill graph node is incomplete");
        if(!keys.insert(node.key).second)return fail("duplicate skill graph key");
        if(node.skill&&!skills.insert(*node.skill).second)return fail("duplicate skill leaf");
    }
    for(const auto& node:nodes_){
        if(node.parent_key&&(!find(*node.parent_key)||*node.parent_key==node.key))
            return fail("invalid skill graph parent");
        std::set<std::string> ancestry;
        const SkillGraphNode* cursor=&node;
        while(cursor->parent_key){
            if(!ancestry.insert(cursor->key).second)return fail("skill graph cycle");
            cursor=find(*cursor->parent_key);
            if(!cursor)return fail("missing skill graph parent");
        }
    }
    for(const auto& definition:skill_definitions_v1())
        if(!skills.contains(definition.id))return fail("skill definition missing from graph");
    for(const auto& node:nodes_){
        if(!node.skill)continue;
        const auto* definition=skill_definition(*node.skill);
        if(!definition||node.key!=definition->key||!node.parent_key||
           *node.parent_key!=definition->category_key)
            return fail("skill leaf does not match its definition");
        if(!children(node.key).empty())return fail("skill leaf cannot have children");
    }
    if(error)error->clear();
    return true;
}

const SkillGraph& skill_graph_v1() {
    static const SkillGraph graph("skill-taxonomy/1.0",{
        {"chess-ability","Chess Ability",std::nullopt,std::nullopt},
        {"tactics","Tactics",std::string("chess-ability"),std::nullopt},
        {"calculation-domain","Calculation",std::string("chess-ability"),std::nullopt},
        {"position","Position",std::string("chess-ability"),std::nullopt},
        {"threat-recognition","Threat Recognition",std::string("tactics"),SkillId::ThreatRecognition},
        {"tactical-vision","Tactical Vision",std::string("tactics"),SkillId::TacticalVision},
        {"tactical-awareness","Tactical Awareness",std::string("tactics"),SkillId::TacticalAwareness},
        {"material-safety","Material Safety",std::string("tactics"),SkillId::MaterialSafety},
        {"calculation","Calculation",std::string("calculation-domain"),SkillId::Calculation},
        {"king-safety","King Safety",std::string("position"),SkillId::KingSafety},
        {"development","Development",std::string("position"),SkillId::Development},
        {"pawn-structure","Pawn Structure",std::string("position"),SkillId::PawnStructure}
    });
    return graph;
}

} // namespace chess_coach::player
