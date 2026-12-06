// Byte pair encoding as the game's compressed files use it (Philip Gage's scheme; tools/mods/bpe.py describes the format): the
// expanded size and the compressed size (32-bit words), then blocks of a pair table, a 16-bit big-endian length and the bytes.
#pragma once
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

namespace bpe {
// The expanded bytes of `data`; none if it is not such a file (sizes that do not agree, a table or block past its end).
inline std::optional<std::vector<std::uint8_t>> expand(const std::vector<std::uint8_t>& data) {
    if(data.size()<8)return std::nullopt;
    std::uint32_t size,packed;std::memcpy(&size,data.data(),4);std::memcpy(&packed,data.data()+4,4);
    if(packed>data.size()-8)return std::nullopt;
    const std::uint8_t* source=data.data()+8;std::size_t at=0;
    std::vector<std::uint8_t> out;out.reserve(size);
    while(at<packed) {
        std::uint8_t left[256],right[256]{};
        for(int c=0;c<256;++c)left[c]=std::uint8_t(c);
        for(unsigned code=0;code<256;) {
            if(at>=packed)return std::nullopt;
            unsigned count=source[at++];
            if(count>127){code+=count-127;count=0;if(code==256)break;}
            for(unsigned k=0;k<=count && code<256;++k,++code) {
                if(at>=packed)return std::nullopt;
                left[code]=source[at++];
                if(left[code]!=code){if(at>=packed)return std::nullopt;right[code]=source[at++];}
            }
        }
        if(at+2>packed)return std::nullopt;
        const unsigned length=unsigned(source[at])<<8|source[at+1];at+=2;
        if(at+length>packed)return std::nullopt;
        std::vector<std::uint8_t> stack;
        for(unsigned n=0;n<length;++n) {
            stack.push_back(source[at+n]);
            while(!stack.empty()) {
                const std::uint8_t value=stack.back();stack.pop_back();
                if(left[value]==value)out.push_back(value);
                else {stack.push_back(right[value]);stack.push_back(left[value]);}
            }
        }
        at+=length;
    }
    if(out.size()!=size)return std::nullopt;
    return out;
}
}
