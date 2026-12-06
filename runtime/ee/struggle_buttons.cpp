#include "host/live_flags.h"
#include "host/debug_log.h"
#include "ee/struggle_buttons.h"
#include "ee/ee_runtime.h"
#include "ee/native_functions.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <unordered_map>

namespace {
// The push measure and its code (main executable), found 2026-11-03 by tracing a scripted struggle.
constexpr std::uint32_t measure_address=0x217E58,measure_size=0x2D0;
constexpr std::uint64_t measure_hash=0x4665A843B217A594;
// The fighter record: its side (+0x1534), the buttons the input reader wrote this frame (+0x20) and the
// previous frame's (+0x44). The side's record in the system structure (pointer at 0x3876A0) holds the
// byte the side setter writes: nonzero when the CPU plays that side.
constexpr std::uint32_t fighter_side=0x1534,fighter_held=0x20,fighter_previous=0x44;
constexpr std::uint32_t system_pointer=0x3876A0,side_records=0xE0,side_record_size=0x1D0,side_cpu=0x1C4;
constexpr std::uint32_t square=1u<<15; // PadScript::names order.
// Any face button mashes a struggle: triangle, circle, cross, square (bits 12..15).
constexpr std::uint32_t face_buttons=0xF000u;

// The exchange of blows (the melee clash): fighter state function 0x230768 (state at fighter +0x8E0, 0x18A to 0x18C while it lasts), which
// adds to the fighter's score (+0xA3C, at most 0x62) one for each frame the stick command bit 0x1E or 0x1F is on, and about one in seven
// frames without. The fight's winner is the higher score. A player's new press of a face button adds to it too.
constexpr std::uint32_t blows_address=0x230768,blows_size=0x348,fighter_state=0x8E0,fighter_score=0xA3C,score_cap=0x62;
constexpr std::uint32_t blows_first_state=0x18A,blows_last_state=0x18C;
// Parity with the stick (the user, 2026-12-05: the difficulty the same by stick or by button): the stick gives one point a frame at most (while
// its command bit is on) and the player mashes about 7 presses a second, in 30 frames: a press is worth four (about 28 a second, the stick's
// most is 30), and a frame never pays more than the stick's one. The CPU's score is the game's own, whichever the player uses.
constexpr float blows_press_value=4.0f,blows_frame_most=1.0f; // A press's worth (at 100% strength), and the most a frame pays.
PS2Runtime::RecompiledFunction generated_measure=nullptr,generated_blows=nullptr;
std::unordered_map<std::uint32_t,float> blows_owed;
struct Owed {float turn=0;std::uint64_t flip=0;};
std::unordered_map<std::uint32_t,Owed> owed_by_fighter;

std::uint32_t word(std::span<const std::uint8_t> ram,std::uint32_t address) {
    address&=0x1FFFFFF;
    if(std::uint64_t(address)+4>ram.size())return 0;
    std::uint32_t value;std::memcpy(&value,ram.data()+address,4);return value;
}

void measure(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    const std::uint32_t fighter=ctx->r[4].low;
    static unsigned calls_seen=0;if(++calls_seen==1 || calls_seen%1200==0)std::cerr<<"Struggle measure: call "<<calls_seen<<" at flip "<<rt.gs_display_flips<<std::endl;
    generated_measure(rdram,ctx,base);
    const auto ram=rt.memory();
    const std::uint32_t side=word(ram,fighter+fighter_side),system=word(ram,system_pointer)&0x1FFFFFF;
    const std::uint64_t cpu_flag=std::uint64_t(system)+side_records+side_record_size*side+side_cpu;
    const bool cpu=side>1 || !system || cpu_flag>=ram.size() || ram[cpu_flag];
    const std::uint32_t held=word(ram,fighter+fighter_held),previous=word(ram,fighter+fighter_previous);
    const float sticks=ctx->f[0];
    float result=sticks;
    if(!cpu) {
        auto& owed=owed_by_fighter[fighter];
        if(rt.gs_display_flips>owed.flip+2)owed.turn=0; // A new struggle starts without presses owed.
        owed.flip=rt.gs_display_flips;
        result=struggle_buttons::push(held,previous,sticks,owed.turn);
        ctx->f[0]=result;
    }
    if(debug_log::enabled()) { // The struggle's story, one line a second while it lasts (debug log).
        static std::uint64_t last_flip=0,calls=0,presses=0;static float top_sticks=0,top_result=0;
        ++calls;if((held&~previous)&face_buttons)++presses;top_sticks=std::max(top_sticks,sticks);top_result=std::max(top_result,result);
        if(rt.gs_display_flips>=last_flip+60) {
            char line[200];
            std::snprintf(line,sizeof line,"Struggle: fighter %08X side %u %s, %llu measures, %llu face presses, sticks up to %.2f, result up to %.2f, held %04X",
                fighter,side,cpu?"CPU":"player",(unsigned long long)calls,(unsigned long long)presses,top_sticks,top_result,held&0xFFFF);
            debug_log::event(line);
            last_flip=rt.gs_display_flips;calls=presses=0;top_sticks=top_result=0;
        }
    }
}
void blows(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    const std::uint32_t fighter=ctx->r[4].low;
    generated_blows(rdram,ctx,base);
    const auto ram=rt.memory();
    const std::uint32_t state=word(ram,fighter+fighter_state);
    {   // The fighter's state changes while in 0x180..0x1A0 (an exchange's states), written once each (debug log and tool runs).
        static std::unordered_map<std::uint32_t,std::uint32_t> last_state;
        auto& last=last_state[fighter];
        if(state!=last) {
            if(state>=0x180 && state<0x1A0) {
                const std::string line="Exchange of blows: fighter "+std::to_string(fighter)+" state "+std::to_string(state)+" at flip "+std::to_string(rt.gs_display_flips)+", score "+std::to_string(word(ram,fighter+fighter_score));
                if(debug_log::enabled())debug_log::event(line);
                std::cerr<<line<<std::endl;
            }
            last=state;
        }
    }
    if(state<blows_first_state || state>blows_last_state){blows_owed.erase(fighter);return;}
    const std::uint32_t side=word(ram,fighter+fighter_side),system=word(ram,system_pointer)&0x1FFFFFF;
    const std::uint64_t cpu_flag=std::uint64_t(system)+side_records+side_record_size*side+side_cpu;
    if(side>1 || !system || cpu_flag>=ram.size() || ram[cpu_flag])return; // The CPU's fighter: as the game scores it.
    const std::uint32_t held=word(ram,fighter+fighter_held),previous=word(ram,fighter+fighter_previous);
    const int power=live_flags::struggle_power.load();
    float& owed=blows_owed[fighter];
    if((held&~previous)&face_buttons)owed+=blows_press_value*(power<0?1.0f:float(power)/100.0f);
    const float paid=std::floor(std::min(owed,blows_frame_most));
    if(paid>=1.0f) {
        owed-=paid;
        std::uint32_t score=word(ram,fighter+fighter_score)+std::uint32_t(paid);
        if(score>score_cap)score=score_cap;
        std::memcpy(rt.memory().data()+((fighter+fighter_score)&0x1FFFFFF),&score,4);
        static unsigned shown=0;
        if(shown<40) {
            ++shown;const std::string line="Exchange of blows: a press counted, score "+std::to_string(score)+" at flip "+std::to_string(rt.gs_display_flips);
            if(debug_log::enabled())debug_log::event(line);
            std::cerr<<line<<std::endl;
        }
    }
}
}

namespace struggle_buttons {
float push(std::uint32_t held,std::uint32_t previous,float sticks,float& owed) {
    const std::uint32_t pressed=held&~previous;
    // The player's setting "Struggle strength": a press is worth that share of press_turn (live_flags; unset: as built). The most a frame pays
    // out stays the original's largest result, so a strong setting evens a human's mashing with the CPU's best, never more.
    const int power=live_flags::struggle_power.load();
    if(pressed&face_buttons)owed+=press_turn*(power<0?1.0f:float(power)/100.0f);
    const float paid=std::min(owed,frame_turn);
    owed-=paid;
    return std::max(sticks,paid);
}

bool install(EeRuntime& runtime) {
    const auto ram=runtime.memory();
    if(ram.size()<measure_address+measure_size || nativeCodeHash(ram.subspan(measure_address,measure_size))!=measure_hash)return false;
    owed_by_fighter.clear();
    generated_measure=runtime.replaceFunction(measure_address,measure);
    // The exchange of blows too, when its code is the expected one.
    const auto blows_hash=nativeCodeHash(ram.subspan(blows_address,blows_size));
    static constexpr std::uint64_t expected_blows_hash=0x870eac0769263641ull;
    if(!expected_blows_hash)std::cerr<<"Exchange of blows: code hash 0x"<<std::hex<<blows_hash<<std::dec<<std::endl;
    if(!expected_blows_hash || blows_hash==expected_blows_hash) {
        generated_blows=runtime.replaceFunction(blows_address,blows);
        blows_owed.clear();
    }
    return true;
}
}
