#include "preparation.h"

#include "chess_coach/engine/stockfish_engine.h"

#include <filesystem>
#include <iostream>
#include <map>
#include <string>

int main(int argc,char** argv) {
    std::filesystem::path index,output,stockfish; chess_coach::calibration::EvidencePreparationConfig config;
    for(int i=1;i<argc;++i){std::string a=argv[i];auto take=[&](auto& target){if(i+1>=argc)return false;target=argv[++i];return true;};
        bool accepted=false;
        if(a=="--games-index") accepted=take(index); else if(a=="--output") accepted=take(output);
        else if(a=="--stockfish") accepted=take(stockfish); else if(a=="--player-id") accepted=take(config.player_id);
        else if(a=="--engine-identity") accepted=take(config.engine_identity);
        else if(a=="--depth"&&i+1<argc) { config.depth=std::stoi(argv[++i]); accepted=true; }
        if(!accepted){std::cerr<<"usage: player_model_calibration_prepare --games-index PATH --output PATH --stockfish PATH --player-id ID --engine-identity ID [--depth N]\n";return 2;}}
    if(index.empty()||output.empty()||stockfish.empty()||config.player_id.empty()||config.engine_identity.empty()){std::cerr<<"missing required arguments\n";return 2;}
    config.engine_config="depth="+std::to_string(config.depth)+";threads=1;hash=64;multipv=1";
    auto engine=std::make_shared<chess_coach::engine::StockfishEngine>(stockfish.string(),std::map<std::string,std::string>{{"Threads","1"},{"Hash","64"},{"MultiPV","1"}});
    chess_coach::calibration::EvidencePreparationReport report;std::string error;
    if(!chess_coach::calibration::prepare_game_evidence(index,output,std::move(engine),config,&report,&error)){std::cerr<<"preparation failed: "<<error<<'\n';return 1;}
    std::cout<<"Prepared "<<report.evidence_count<<" PE1 records from "<<report.game_count<<" games; digest="<<report.game_evidence_digest<<'\n';
}
