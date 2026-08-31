#pragma once

#include <charconv>
#include <cstdint>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace chess_coach::training_result::detail {

inline std::uint64_t fnv64(std::string_view value,std::uint64_t seed) {
    for(const unsigned char byte:value){seed^=byte;seed*=1099511628211ULL;}return seed;
}

inline std::string digest128(std::string_view prefix,std::string_view value) {
    const auto first=fnv64(value,14695981039346656037ULL);
    const auto second=fnv64(value,1099511628211ULL^first);
    std::ostringstream out;out<<prefix<<std::hex<<std::setfill('0')
        <<std::setw(16)<<first<<std::setw(16)<<second;return out.str();
}

inline std::string canonical(const std::vector<std::string>& tokens) {
    std::string result;for(const auto& token:tokens){result+=std::to_string(token.size());
        result.push_back(':');result+=token;}return result;
}

inline std::string hex_encode(std::string_view value) {
    static constexpr char digits[]="0123456789abcdef";std::string output;output.reserve(value.size()*2);
    for(const unsigned char byte:value){output.push_back(digits[byte>>4]);output.push_back(digits[byte&15]);}
    return output;
}

inline std::optional<std::string> hex_decode(std::string_view value) {
    if(value.size()%2)return std::nullopt;
    auto nibble=[](char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;
        if(c>='A'&&c<='F')return c-'A'+10;return -1;};
    std::string output;output.reserve(value.size()/2);
    for(std::size_t index=0;index<value.size();index+=2){const int high=nibble(value[index]),low=nibble(value[index+1]);
        if(high<0||low<0)return std::nullopt;output.push_back(static_cast<char>((high<<4)|low));}
    return output;
}

inline std::vector<std::string_view> split(std::string_view value) {
    std::vector<std::string_view> output;std::size_t begin=0;
    while(begin<=value.size()){const auto end=value.find('|',begin);
        output.push_back(value.substr(begin,end==std::string_view::npos?value.size()-begin:end-begin));
        if(end==std::string_view::npos)break;begin=end+1;}return output;
}

template<class Integer> inline bool parse_integer(std::string_view token,Integer& value) {
    const auto parsed=std::from_chars(token.data(),token.data()+token.size(),value);
    return parsed.ec==std::errc{}&&parsed.ptr==token.data()+token.size();
}

inline bool decode_record(std::string_view encoded,std::string_view tag,
                          std::vector<std::string>& tokens) {
    const auto encoded_tokens=split(encoded);if(encoded_tokens.empty()||encoded_tokens.front()!=tag)return false;
    tokens.clear();tokens.reserve(encoded_tokens.size()-1);
    for(std::size_t i=1;i<encoded_tokens.size();++i){auto token=hex_decode(encoded_tokens[i]);
        if(!token)return false;tokens.push_back(std::move(*token));}return true;
}

inline std::string encode_record(std::string_view tag,const std::vector<std::string>& tokens) {
    std::string output(tag);for(const auto& token:tokens){output.push_back('|');output+=hex_encode(token);}return output;
}

} // namespace chess_coach::training_result::detail
