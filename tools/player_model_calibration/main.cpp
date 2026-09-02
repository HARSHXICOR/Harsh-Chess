#include "calibration.h"

#include <filesystem>
#include <iostream>
#include <string>

int main(int argc,char** argv) {
    std::filesystem::path manifest;
    std::filesystem::path output;
    for(int index=1;index<argc;++index){const std::string argument=argv[index];
        if(argument=="--manifest"&&index+1<argc)manifest=argv[++index];
        else if(argument=="--output"&&index+1<argc)output=argv[++index];
        else{std::cerr<<"usage: player_model_calibration --manifest PATH --output DIRECTORY\n";return 2;}}
    if(manifest.empty()||output.empty()){
        std::cerr<<"usage: player_model_calibration --manifest PATH --output DIRECTORY\n";return 2;}
    std::string error;const auto report=chess_coach::calibration::run_calibration(manifest,{},&error);
    if(!report){std::cerr<<"calibration failed: "<<error<<'\n';return 1;}
    if(!chess_coach::calibration::write_report(*report,output,&error)){
        std::cerr<<"calibration failed: "<<error<<'\n';return 1;}
    std::cout<<report->markdown;return 0;
}
