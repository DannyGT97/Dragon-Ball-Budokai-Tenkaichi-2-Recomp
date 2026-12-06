#include "autosave.h"
#include "ee/ee_runtime.h"
#include "ee/ps2_runtime_macros.h"
#include "host/debug_log.h"
#include "services/card_folder.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>

namespace {
// The message box (probe/quick_start.cpp): a question's Yes and No. Pointer at 0x387DA0 (gp-0x4050); +0x70 non-zero while it
// takes an answer, +0x58 its cursor (0 Yes, 1 No, which the game preselects). Watched once a field from the pad hook: the
// recompiled game calls the box's code directly, so a replaced function would not be seen.
constexpr std::uint32_t box_pointer=0x387DA0,box_answering=0x70,box_cursor=0x58,box_yes=0,box_no=1;
constexpr std::uint16_t left=1u<<7,cross=1u<<14; // PadScript::names order (PadInput::pressed).
constexpr unsigned press_fields=4,rhythm_fields=8;
constexpr unsigned saving_limit=600;   // Fields (10 seconds) after the answer: the card write and its messages are done by then.
constexpr unsigned question_limit=600; // Fields from the question to Yes being pressed.
constexpr std::uint32_t box_span=0x400;   // The box's structure examined for the question's text.
// What the debug log of 2026-12-04 (two manual saves, at 241 s and 449 s, the card written right after the second) showed: the box is
// real when its message bank (word +0x04) holds the game's text "Save game data" (the other "boxes" the pointer showed were garbage);
// the first question of a manual save has +0x54 = 4 and +0x5C = 0x1C, the second one (the data exists: overwrite?) 5 and 0x15; both
// start on No. Both are answered Yes.
constexpr std::uint32_t box_bank=0x04,box_lines=0x54,box_message=0x5C,bank_reach=0x8000;
struct Question {std::uint32_t lines,message;};
constexpr Question save_question{4,0x1C},overwrite_question{5,0x15};
constexpr unsigned unknown_limit=3; // Messages after the save's questions that are confirmed (OK), in one save.

enum class Stage {Idle,Answering,Saving};
Stage stage=Stage::Idle;
EeRuntime* runtime_=nullptr;
autosave::Hooks hooks;
bool answer_=false,census_=false;
std::function<std::uint16_t()> previous_presses;
unsigned fields=0,stage_fields=0,answered=0,stopped=0,state_lines=0;
bool was_answering=false;std::uint32_t last_pointer=0;unsigned unknown_confirms=0;bool confirm_only=false;
unsigned stores_start=0,stores_seen=0,last_activity=0,box_lines_logged=0;bool stored=false,message_done=false,tapped=false;unsigned tap_left=0;std::uint32_t box_hash=0; // The card layer's writes (services/card_folder.h): a save is done when the card was written.
// BT2_RAM_DUMP=<field>:<file>[;<field>:<file>...] (tool runs): main RAM written to the file at that field of the pad hook (finding the code and data of a menu).
std::vector<std::pair<unsigned,std::string>> ram_dumps,shots; // shots: BT2_SHOT=<field>:<file>.ppm[;...], the picture at that field.
std::ofstream calls_log;std::vector<std::uint8_t> seen_calls;unsigned new_calls=0;

std::uint32_t word(std::uint32_t address) {
    std::uint32_t v=0;
    if((address&0x1FFFFFF)+4<=runtime_->memory().size())std::memcpy(&v,runtime_->memory().data()+(address&0x1FFFFFF),4);
    return v;
}
// A UTF-16 text of printable characters at `address` (empty if there is none).
std::string wide(std::uint32_t address) {
    std::string out;
    if(address<0x100000 || address>=0x2000000)return out;
    for(unsigned i=0;i<64;++i) {
        std::uint16_t c=0;
        const std::uint32_t at=(address&0x1FFFFFF)+i*2;
        if(at+2>runtime_->memory().size())break;
        std::memcpy(&c,runtime_->memory().data()+at,2);
        if(!c)break;
        if(c<0x20 || c>0x7E)return i>=4?out:std::string();
        out+=static_cast<char>(c);
    }
    return out.size()>=4?out:std::string();
}
std::string lower(std::string s) {for(auto& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));return s;}
// The texts the box's structure points to (directly or through one more pointer), with where they were found.
std::string texts(std::uint32_t box) {
    std::string all;
    for(std::uint32_t at=0;at<box_span;at+=4) {
        const std::uint32_t v=word(box+at);
        std::string text=wide(v);
        if(text.empty())text=wide(word(v));
        if(!text.empty()) {char where[24];std::snprintf(where,sizeof where,"+0x%X:",at);all+="["+std::string(where)+text+"]";}
    }
    return all;
}
// Every place in main RAM that holds the UTF-16 text "Save game data" (the question's text as the game loaded it).
std::vector<std::uint32_t> saveTextPlaces() {
    static const char16_t needle[]=u"Save game data";
    std::vector<std::uint32_t> places;
    const auto ram=runtime_->memory();
    const std::size_t length=sizeof(needle)-sizeof(char16_t);
    for(std::size_t at=0;at+length<=std::min<std::size_t>(ram.size(),0x2000000);at+=2) {
        if(ram[at]=='S' && ram[at+1]==0 && std::memcmp(ram.data()+at,needle,length)==0)places.push_back(std::uint32_t(at));
        if(places.size()>=16)break;
    }
    return places;
}
// The box's message bank holds the game's own text "Save game data": a real box (not memory the pointer wrongly shows).
bool realBox(std::uint32_t box) {
    const std::uint32_t bank=word(box+box_bank);
    if(bank<0x100000 || bank>=0x2000000)return false;
    for(const std::uint32_t place:saveTextPlaces())
        if(place>=bank && place<bank+bank_reach)return true;
    return false;
}
bool is(std::uint32_t box,const Question& q) {return word(box+box_lines)==q.lines && word(box+box_message)==q.message;}

void end(const char* how) {
    stage=Stage::Idle;stage_fields=0;
    if(hooks.badge)hooks.badge(false);
    if(hooks.cover)hooks.cover(false);
    if(hooks.fast)hooks.fast(false);
    std::cerr<<"Autosave: "<<how<<" at field "<<fields<<std::endl;
    debug_log::event(std::string("Autosave: ")+how);
}
void stop(const char* why) {++stopped;end(why);}

// The box's structure and what its words point to, in the debug log, to find what tells one question from another (a question's text
// may be an index into a message table rather than a pointer to the string).
void dumpBox(std::uint32_t box) {
    if(!debug_log::enabled())return;
    const auto places=saveTextPlaces();
    std::string where;for(const std::uint32_t place:places){char t[16];std::snprintf(t,sizeof t," 0x%X",place);where+=t;}
    debug_log::event("Autosave: the text \"Save game data\" is in RAM at:"+(where.empty()?std::string(" nowhere"):where));
    for(std::uint32_t at=0;at<0x100;at+=0x10) {
        char line[160];
        std::snprintf(line,sizeof line,"Autosave: box+0x%02X: %08X %08X %08X %08X",at,word(box+at),word(box+at+4),word(box+at+8),word(box+at+12));
        debug_log::event(line);
    }
    // Words that point into RAM: the first bytes they point to, as text when it is.
    for(std::uint32_t at=0;at<0x100;at+=4) {
        const std::uint32_t v=word(box+at);
        if(v<0x100000 || v>=0x2000000)continue;
        char head[32];std::snprintf(head,sizeof head,"Autosave: box+0x%02X -> 0x%X: ",at,v);
        std::string bytes;
        for(unsigned i=0;i<24;++i) {const std::uint32_t b=word(v+(i&~3u));const unsigned c=(b>>((i&3)*8))&255;bytes+=(c>=0x20 && c<0x7F)?char(c):'.';}
        debug_log::event(head+bytes+"  | wide: "+wide(v));
    }
}

// What the game's own text says about the box now, once per field: logged when the box opens, closes or changes.
void watchBox() {
    const std::uint32_t pointer=word(box_pointer);
    const bool answering=pointer && word(pointer+box_answering);
    if((pointer!=last_pointer || answering!=was_answering) && state_lines<300) {
        ++state_lines;
        char head[96];std::snprintf(head,sizeof head,"Autosave: box 0x%X answering %d cursor %u at field %u",pointer,answering?1:0,pointer?word(pointer+box_cursor):0u,fields);
        std::string line=head;
        if(answering)line+=": "+texts(pointer);
        std::cerr<<line<<std::endl;debug_log::event(line);
        if(answering)dumpBox(pointer);
    }
    const bool opened=answering && !was_answering;
    // Only a real box counts (the pointer shows other memory at times): the dump above is what the debug log keeps of the rest.
    const bool real=opened && realBox(pointer);
    if(real && answer_) {
        char what[96];std::snprintf(what,sizeof what,"Autosave: a real question: lines %u, message 0x%X, cursor %u",word(pointer+box_lines),word(pointer+box_message),word(pointer+box_cursor));
        debug_log::event(what);
        const auto cover_on=[]{
            if(hooks.badge)hooks.badge(true);
            if(hooks.cover)hooks.cover(true);
            if(hooks.fast)hooks.fast(true);
        };
        if(stage==Stage::Idle) {
            if(is(pointer,save_question) || is(pointer,overwrite_question)) { // The second one too: a first question the player answered himself.
                stage=Stage::Answering;stage_fields=0;unknown_confirms=0;confirm_only=false;
                stores_start=stores_seen=card_stores_made.load();stored=false;message_done=false;tapped=false;tap_left=0;last_activity=fields;box_lines_logged=0;
                std::cerr<<"Autosave: the save question; answering Yes"<<std::endl;debug_log::event("Autosave: a save question opened; answering Yes");
                cover_on();
            } else if(state_lines<300)std::cerr<<"Autosave: this question is not the save question"<<std::endl;
        } else if(stage==Stage::Saving) {
            if(is(pointer,overwrite_question)) {
                stage=Stage::Answering;stage_fields=0;confirm_only=false;
                debug_log::event("Autosave: the overwrite question opened; answering Yes");
            } else if(unknown_confirms<unknown_limit) { // A message of the save (done, or the like): OK, when the game starts on it.
                ++unknown_confirms;stage=Stage::Answering;stage_fields=0;confirm_only=true;
                debug_log::event("Autosave: another message while saving; confirming it");
            } else stop("more messages than expected while saving; the player has the game");
        }
    } else if(opened && stage==Stage::Saving && !realBox(pointer)) {
        // Not a message of the game's bank: left alone.
    }
    was_answering=answering;last_pointer=pointer;
}

// Once per field: the box is watched, the presses are made.
std::uint16_t pressesFor() {
    ++fields;
    for(const auto& [at,file]:shots)if(at==fields && hooks.shot) {hooks.shot(file);std::cerr<<"Picture written at field "<<fields<<" to "<<file<<std::endl;}
    for(const auto& [at,file]:ram_dumps)if(at==fields) {
        std::ofstream out(file,std::ios::binary);
        out.write(reinterpret_cast<const char*>(runtime_->memory().data()),std::streamsize(std::min<std::size_t>(runtime_->memory().size(),0x2000000)));
        std::cerr<<"RAM dumped at field "<<fields<<" to "<<file<<std::endl;
    }
    std::uint16_t other=previous_presses?previous_presses():std::uint16_t(0);
    watchBox();
    if(stage==Stage::Idle)return other;
    ++stage_fields;
    if(stage==Stage::Answering) {
        if(stage_fields>question_limit) {stop("the question was not answered in time");return other;}
        const std::uint32_t pointer=word(box_pointer);
        if(pointer && word(pointer+box_answering)) {
            const std::uint32_t cursor=word(pointer+box_cursor);
            // A message of the save (OK) or a question not known: Cross, never Left (a question's default answer is the safe one).
            const std::uint16_t button=confirm_only?cross:cursor==box_no?left:cursor==box_yes?cross:std::uint16_t(0);
            if(button && stage_fields%rhythm_fields<press_fields)return std::uint16_t(other|button);
        } else if(stage_fields>30) { // The box closed: Yes was pressed; the game writes the card.
            ++answered;stage=Stage::Saving;stage_fields=0;last_activity=fields;if(confirm_only)message_done=true;
            std::cerr<<"Autosave: answered Yes at field "<<fields<<std::endl;debug_log::event("Autosave: answered Yes");
        }
        return other;
    }
    // Saving: the game's card messages pass by themselves; the pictures stay covered until the card was written and the game went on.
    if(card_stores_made.load()!=stores_seen) {stores_seen=card_stores_made.load();last_activity=fields;if(!stored)debug_log::event("Autosave: the card was written");stored=true;}
    const std::uint32_t pointer=word(box_pointer);
    const bool asking=pointer && word(pointer+box_answering) && realBox(pointer);
    // What the box's words do while saving (the debug log): where the game's "saved" message shows in them.
    if(stored && pointer && box_lines_logged<40 && debug_log::enabled()) {
        std::uint32_t hash=0;for(std::uint32_t at=0;at<0x100;at+=4)hash=hash*31u+word(pointer+at);
        if(hash!=box_hash) {
            box_hash=hash;++box_lines_logged;
            char line[200];std::snprintf(line,sizeof line,"Autosave: after the write, box 0x%X: +0x54 %X +0x58 %X +0x5C %X +0x60 %X +0x68 %X +0x6C %X +0x70 %X +0x74 %X +0x78 %X",pointer,
                word(pointer+0x54),word(pointer+0x58),word(pointer+0x5C),word(pointer+0x60),word(pointer+0x68),word(pointer+0x6C),word(pointer+0x70),word(pointer+0x74),word(pointer+0x78));
            debug_log::event(line);
        }
    }
    // Done once the card was written and the game's own "saved" message, if it comes, was confirmed (a second question may still come before
    // the write; the message comes after it, within a few seconds).
    // The game's "saved" message (not a question: the box does not show it): one tap of Cross a little after the write closes it, out of
    // the player's sight (the picture is frozen); the pictures come back after a moment (170 fields), when it surely is gone.
    std::uint16_t result=other;
    if(stored && !tapped && !message_done && fields>=last_activity+40) {tapped=true;tap_left=4;debug_log::event("Autosave: closing the game's saved message");}
    if(tap_left) {--tap_left;result=std::uint16_t(other|cross);}
    // 170 fields: 80 (tried 2026-12-05) uncovered the game's "save successful" message before it was gone (the user saw it).
    if(stored && !asking && fields>last_activity+(message_done?45u:170u))end("saved");
    else if(!stored && stage_fields>420)end("no card write seen");
    else if(stage_fields>saving_limit)end("saved (time limit)");
    return result;
}
}

namespace autosave {
void install(EeRuntime& runtime,Hooks given,bool answer) {
    runtime_=&runtime;hooks=std::move(given);answer_=answer;
    if(const char* list=std::getenv("BT2_SHOT")) {
        std::string rest=list;
        for(std::size_t at=0;at<rest.size();) {
            const auto end=std::min(rest.find(';',at),rest.size());const auto item=rest.substr(at,end-at);const auto colon=item.find(':');
            if(colon!=std::string::npos)shots.push_back({unsigned(std::stoul(item.substr(0,colon))),item.substr(colon+1)});
            at=end+1;
        }
    }
    if(const char* dump=std::getenv("BT2_RAM_DUMP")) {
        std::string rest=dump;
        for(std::size_t at=0;at<rest.size();) {
            const auto end=std::min(rest.find(';',at),rest.size());const auto item=rest.substr(at,end-at);const auto colon=item.find(':');
            if(colon!=std::string::npos)ram_dumps.push_back({unsigned(std::stoul(item.substr(0,colon))),item.substr(colon+1)});
            at=end+1;
        }
    }
    previous_presses=runtime.pad_presses;
    runtime.pad_presses=pressesFor;
    std::cerr<<"Autosave: "<<(answer?"on (answers \"Save game data?\" by itself)":"watching only")<<std::endl;
    // BT2_DEBUG_CALLS=1 (the debug log, host/debug_log.h): every function the game calls is listed the first time it is called, with the
    // time, in calls.log: the ones that appear when a dialog opens are its code. Slows the game down.
    const char* calls_path=std::getenv("BT2_CALLS_LOG"); // A tool run's file (no debug log in a direct run).
    if(const char* calls=std::getenv("BT2_DEBUG_CALLS"); (calls && std::string_view(calls)=="1" && debug_log::enabled()) || calls_path) {
        census_=true;
        calls_log.open(calls_path?std::filesystem::path(calls_path):std::filesystem::path(debug_log::instance().folder())/"calls.log");
        calls_log<<"# time_s flip source target (a function called for the first time)\n";
        seen_calls.assign(0x2000000/4/8,0);
        const auto previous=runtime.on_guest_call;
        runtime.on_guest_call=[&runtime,previous](const R5900Context& context,std::uint32_t source,std::uint32_t target) {
            if(previous)previous(context,source,target);
            const std::uint32_t index=(target&0x1FFFFFF)>>2;
            if(index>=seen_calls.size()*8)return;
            std::uint8_t& byte=seen_calls[index>>3];const std::uint8_t bit=std::uint8_t(1u<<(index&7));
            if(byte&bit)return;
            byte|=bit;
            if(++new_calls<=40000) {
                char line[96];std::snprintf(line,sizeof line,"%u 0x%08X 0x%08X",runtime.gs_display_flips,source,target);
                calls_log<<line<<'\n';
                if(new_calls%50==0)calls_log.flush();
            }
        };
        std::cerr<<"Debug log: the first call of each function is listed in calls.log"<<std::endl;
    }
}
std::string summary() {
    return "Autosave: "+std::to_string(answered)+" saves answered, "+std::to_string(stopped)+" stopped early.";
}
}
