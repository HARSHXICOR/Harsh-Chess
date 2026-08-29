#include "chess_coach/training/training_exercise.h"

#include <cstdint>
#include <iomanip>
#include <sstream>

namespace chess_coach::training {

std::string stable_training_exercise_id(std::string_view session_identity_seed,
                                        std::size_t ordinal,
                                        std::string_view content_id) {
    std::string canonical=std::to_string(session_identity_seed.size())+":"+std::string(session_identity_seed)+
        std::to_string(ordinal)+":"+std::to_string(content_id.size())+":"+std::string(content_id);
    auto hash=[](std::string_view value,std::uint64_t seed){for(const unsigned char byte:value){
        seed^=byte;seed*=1099511628211ULL;}return seed;};
    const auto first=hash(canonical,14695981039346656037ULL);
    const auto second=hash(canonical,1099511628211ULL^first);
    std::ostringstream out;out<<"te1_"<<std::hex<<std::setfill('0')
                              <<std::setw(16)<<first<<std::setw(16)<<second;
    return out.str();
}

} // namespace chess_coach::training
