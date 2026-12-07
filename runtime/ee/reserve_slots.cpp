#include "ee/reserve_slots.h"
#include "ee/bpe.h"
#include "ee/ee_runtime.h"
#include "ee/game_patches.h"
#include "ee/guest_free_memory.h"
#include "ee/native_functions.h"
#include "host/debug_log.h"
#include <sstream>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace {
// The list builder (main executable) and its arguments: a0 the count's address, a1 the list's. Found 2026-12-06 by decompiling the
// select screen's setup (DBZP 0x4055B8), which calls it with its state's +0x268 and +0x26C.
constexpr std::uint32_t builder_address=0x248708,builder_size=0xB58;
constexpr std::uint64_t builder_hash=0x1331214B434DD68Full;
// The cursor's moves to the next and the previous row (a0 the list, a1 the column's address, a2 the row's, a3 the rows).
constexpr std::uint32_t next_row_address=0x24ADE8,next_row_size=0xB4,previous_row_address=0x24AEA0,previous_row_size=0xAC;
constexpr std::uint64_t next_row_hash=0x5A4CB21E95756BA4ull,previous_row_hash=0xF46B2419CFB42761ull;
// The loader of an entry of ZS2US_1.AFS by its index (a0). The screen loads the big picture of the slot under a cursor as entry
// 1387 + the slot's fighter (0x82, "random": Random_IMG), then expands it (0x2B24C8: a0 the loaded file, a1 where to, a2 none).
constexpr std::uint32_t loader_address=0x100ED0,loader_size=0xF4;
constexpr std::uint64_t loader_hash=0xD1A7F68AECB3FE9Cull;
constexpr std::uint32_t expander_address=0x2B24C8,expander_size=0x1F0;
constexpr std::uint64_t expander_hash=0x468BBF9A505A213Aull;
constexpr std::uint32_t pictures_first=0x56B,random_slot=0x82;
// The select screen's state (pointer at 0x42BB74, DBZP overlay): the loaded and expanded pictures (+0x8, +0x10, 4 bytes a side),
// the icons pack (+0x18) and two packs of names (+0x1C, +0x20), the side whose picture loads (+0x20C), each side's column and row
// (+0x214, +0x21C), its list (+0x260), the count and list (+0x268, +0x26C), the picture loading step (+0x36C0: 1 starts the load),
// the first side the pads move (+0x36D0).
constexpr std::uint32_t select_state_pointer=0x42BB74,state_loaded=0x8,state_expanded=0x10,state_icons=0x18,state_names=0x1C,
    state_names2=0x20,state_loading_side=0x20C,state_column=0x214,state_row=0x21C,state_side_list=0x260,state_count=0x268,
    state_list=0x26C,state_loading=0x36C0,state_first_pad_side=0x36D0;
constexpr std::uint32_t slot_size=0x2C,second_list=0x1810,row=7;
// Fighter 98 is "Delete Character" in the original: in no roster, no record of its own in the save (it shares 97's), so a mod may put its
// own fighter there; its icon and name are put in the packs as a new fighter's, its picture is the mod's entry 1387 + 98.
constexpr std::uint32_t deleted_fighter=98;
// The screen's other arrays hold 0x86 slots a side (its state +0x328C, a word a slot): the list never grows past that.
constexpr std::uint32_t most_slots=0x86;
// The password characters' slots start at 74 (0x4A), after the row with the random slot (0x82) at 70: the reserve row goes before
// that row, and the game patch "reserve_slots" moves the screen's 74 to 81.
constexpr std::uint32_t password_first=0x4A;
constexpr std::uint16_t cross=1u<<14; // PadScript bit order.
constexpr std::uint32_t name_size=0x40;
// The slot each side chose last (the system structure, pointer at 0x3876A4: +0x390 and +0x3A4): the next select screen puts its cursor
// there (DBZP 0x4055B8, right after the list builder). A new fighter's slot chosen for a fight makes the next screen start with its
// cursor on the reserve row, and that row is drawn before the packs hold the new fighters' icons: a DMA chain of garbage sizes and
// the game fails (2026-12-06, the user's fights). The slot is sent back to the first one.
constexpr std::uint32_t system_pointer=0x3876A4,saved_slot[2]{0x390,0x3A4};
// The save in RAM (pointer at 0x387F2C): a record of 4 bytes a fighter (from +0x25E8, from fighter 0x62 on +0x25E4): its costumes
// unlocked (bits) and whether it is unlocked. A transformation needs its target unlocked (0x23D9D0); the table holds 152 records, so 134 to 139 fit.
constexpr std::uint32_t save_pointer=0x387F2C,save_records=0x25E8,save_records_late=0x25E4,save_first_late=0x62;
PS2Runtime::RecompiledFunction generated_builder=nullptr,generated_next_row=nullptr,generated_previous_row=nullptr,
    generated_loader=nullptr,generated_expander=nullptr;
std::uint32_t reserve_marker=0x85;
std::uint32_t built_state=0,first_reserve=0,end_reserve=0,total=0; // As the last select screen's list was built.
std::uint32_t extended_icons=0,extended_names=0,extended_names2=0; // The packs extendPacks last extended (a screen loads them again each time).
EeRuntime* runtime_=nullptr;

// What mods add (BT2_MODS folders): reserve slots holding fighters (roster.txt: "slot <form> <form>..."), and each new fighter's
// icon, name and big picture (roster/<fighter>.icon, .name, .img), from tools/mods/add_fighters.py.
struct Fighter {std::vector<std::uint8_t> icon,name,picture;};
std::vector<std::vector<std::uint32_t>> slots;
std::map<std::uint32_t,Fighter> fighters;
std::uint32_t pending_picture[2]{}; // The fighter whose picture a side's load stands for (0: none).

std::vector<std::uint8_t> fileBytes(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary);return {std::istreambuf_iterator<char>(in),{}};
}
void readMods() {
    slots.clear();fighters.clear();
    const char* list=std::getenv("BT2_MODS");
    if(!list)return;
    std::string text=list;
    for(std::size_t at=0;at<=text.size();) {
        const auto end=std::min(text.find(';',at),text.size());
        const std::filesystem::path folder=text.substr(at,end-at);at=end+1;
        if(folder.empty())continue;
        std::ifstream roster(folder/"roster.txt");std::string line;
        while(std::getline(roster,line)) {
            std::istringstream words(line);std::string word;words>>word;
            if(word!="slot")continue;
            std::vector<std::uint32_t> forms;std::uint32_t form;
            while(words>>form)if(form<140)forms.push_back(form); // The slot's fighter first (a new one: 134 to 139), then its forms (the game's own too).
            if(!forms.empty() && (forms[0]>=134 || forms[0]==deleted_fighter) && forms.size()<=9)slots.push_back(forms);
        }
        std::error_code error;
        for(const auto& entry:std::filesystem::directory_iterator(folder/"roster",error)) {
            const auto stem=entry.path().stem().string(),kind=entry.path().extension().string();
            if(stem.empty() || stem.find_first_not_of("0123456789")!=std::string::npos)continue;
            const auto number=std::uint32_t(std::stoul(stem));
            if((number<134 && number!=deleted_fighter) || number>=140)continue;
            auto& fighter=fighters[number];
            if(kind==".icon")fighter.icon=fileBytes(entry.path());
            else if(kind==".name")fighter.name=fileBytes(entry.path());
            else if(kind==".img")fighter.picture=fileBytes(entry.path());
        }
    }
    if(slots.size()>row)slots.resize(row);
}

std::uint32_t word(std::span<const std::uint8_t> ram,std::uint32_t address) {
    address&=0x1FFFFFF;
    if(std::uint64_t(address)+4>ram.size())return 0;
    std::uint32_t value;std::memcpy(&value,ram.data()+address,4);return value;
}
void put(std::span<std::uint8_t> ram,std::uint32_t address,std::uint32_t value) {
    address&=0x1FFFFFF;
    if(std::uint64_t(address)+4<=ram.size())std::memcpy(ram.data()+address,&value,4);
}
// One line in the run's log (the error output) and the debug log: what the reserve slots did, so a failure names its screen.
void note(const std::string& text) {
    std::cerr<<"Reserve slots: "<<text<<std::endl;
    if(debug_log::enabled())debug_log::event("Reserve slots: "+text);
}
std::string hex(std::uint32_t value) {std::ostringstream out;out<<"0x"<<std::hex<<value;return out.str();}
// The select screen with reserve slots, if it is the one whose list was built.
std::uint32_t liveState(std::span<const std::uint8_t> ram) {
    const std::uint32_t state=word(ram,select_state_pointer)&0x1FFFFFF;
    if(!state || state!=built_state || word(ram,state+state_count)!=total)return 0;
    return state;
}
// The value of the slot under the cursor of `side`, and whether it is a reserve slot.
std::uint32_t slotUnder(std::span<const std::uint8_t> ram,std::uint32_t state,std::uint32_t side,bool& reserve) {
    reserve=false;
    if(side>1)return 0;
    const std::uint32_t column=word(ram,state+state_column+4*side),line=word(ram,state+state_row+4*side);
    if(column>=row)return 0;
    const std::uint32_t index=line*row+column;
    reserve=index>=first_reserve && index<end_reserve;
    return word(ram,word(ram,state+state_side_list+4*side)+index*slot_size);
}
bool onMarker(std::span<const std::uint8_t> ram,std::uint32_t state,std::uint32_t side) {
    bool reserve;const auto value=slotUnder(ram,state,side,reserve);
    return reserve && value==reserve_marker;
}

// The new fighters' icons and names in the screen's packs: each pack's offsets end before its first part (room up to fighter 141),
// the parts' bytes in the memory the game never uses that is lent to them (ee/guest_free_memory.h).
void extendPacks(EeRuntime& rt,std::uint32_t state) {
    if(fighters.empty())return;
    auto ram=rt.memory();
    const std::uint32_t icons=word(ram,state+state_icons)&0x1FFFFFF,names=word(ram,state+state_names)&0x1FFFFFF,
        names2=word(ram,state+state_names2)&0x1FFFFFF;
    if(!icons || !names || !names2)return; // Not loaded yet: at the next move or picture.
    // The packs are loaded again each time the screen is (back from a fight: the pointers of the screen's state may still name the
    // old ones, 2026-12-06): extended once per pack, checked by the first new fighter's icon entry, which is ours (the area's start
    // less the pack's address) once extended; in a pack as loaded it is another fighter's or the pack's end.
    const std::uint32_t first=fighters.begin()->first;
    if(icons==extended_icons && names==extended_names && names2==extended_names2 && word(ram,icons+4+4*first)==guest_free_memory::roster-icons)return;
    note("extending the packs: icons "+hex(icons)+", names "+hex(names)+", "+hex(names2)+" (screen state "+hex(state)+"; before: "+hex(extended_icons)+", "+hex(extended_names)+", "+hex(extended_names2)+"; first fighter's icon entry "+hex(word(ram,icons+4+4*first))+")");
    extended_icons=icons;extended_names=names;extended_names2=names2;
    if(rt.stack_base>guest_free_memory::roster || rt.initial_sp<guest_free_memory::roster_end) { // Not below the main stack as expected.
        std::cerr<<"Reserve slots: the main stack ("<<std::hex<<rt.stack_base<<" to "<<rt.initial_sp<<std::dec<<") does not hold the memory for the new fighters' icons"<<std::endl;
        return;
    }
    std::uint32_t area=guest_free_memory::roster;
    const std::uint32_t icon0=icons+(word(ram,icons+4)&~3u),icon_size=word(ram,icons+8)-word(ram,icons+4);
    for(const auto& [number,fighter]:fighters) {
        if(area+((icon_size+63)&~63u)+name_size>guest_free_memory::roster_end)break;
        if(4+4*number+4>(word(ram,icons+4)&~3u) || 4+4*number+4>(word(ram,names+4)&~3u))continue;
        if(fighter.icon.size()==icon_size) {
            std::memcpy(ram.data()+area,fighter.icon.data(),icon_size);
            // The pointers the game set in a loaded icon (to its own parts), set the same way in the new one.
            for(std::uint32_t at=0;at<0x100;at+=4) {
                const std::uint32_t value=word(ram,icon0+at);
                if(value>=icon0 && value<icon0+icon_size)put(ram,area+at,area+(value-icon0));
            }
            put(ram,icons+4+4*number,area-icons);
            area+=(icon_size+63)&~63u;
        }
        std::uint8_t name[name_size]{};std::memcpy(name,fighter.name.data(),std::min<std::size_t>(fighter.name.size(),name_size));
        std::memcpy(ram.data()+area,name,name_size);
        put(ram,names+4+4*number,area-names);
        put(ram,names2+4+4*number,word(ram,names2+4)); // The second names: empty for every fighter.
        area+=name_size;
    }
    note(std::to_string(fighters.size())+" fighters' icons and names written from "+hex(guest_free_memory::roster)+" to "+hex(area));
}

void builder(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    const std::uint32_t count_at=ctx->r[4].low&0x1FFFFFF,list_at=ctx->r[5].low&0x1FFFFFF;
    if(const char* test=std::getenv("BT2_RESERVE_SAVED_SLOT")) // A test: the slot the last fight chose (to see the screen start on it).
        if(const std::uint32_t system=word(rt.memory(),system_pointer)&0x1FFFFFF)put(rt.memory(),system+saved_slot[0],std::uint32_t(std::stoul(test)));
    generated_builder(rdram,ctx,base);
    auto ram=rt.memory();
    const std::uint32_t state=word(ram,select_state_pointer)&0x1FFFFFF;
    if(!state || count_at!=state+state_count || list_at!=state+state_list)return; // Another caller: as the game.
    const std::uint32_t count=word(ram,count_at);
    // The row with the random slot must be the one before the password characters, as on the retail disc.
    std::uint32_t random_at=0;while(random_at<count && word(ram,list_at+random_at*slot_size)!=random_slot)++random_at;
    const std::uint32_t at=random_at/row*row;
    if(random_at==count || at!=password_first/row*row || count+row>most_slots || count%row) {
        static bool told=false;if(!told){told=true;std::cerr<<"Reserve slots: the select list is not as expected; none added"<<std::endl;}
        return;
    }
    try {applyGamePatch(ram,gamePatch("reserve_slots"));}
    catch(const std::exception& error) {std::cerr<<"Reserve slots: "<<error.what()<<"; none added"<<std::endl;return;}
    for(const std::uint32_t list:{list_at,list_at+second_list}) {
        std::memmove(ram.data()+list+(at+row)*slot_size,ram.data()+list+at*slot_size,(count-at)*slot_size);
        for(std::uint32_t k=0;k<row;++k) {
            std::uint8_t slot[slot_size]{};std::memcpy(slot,&reserve_marker,4);
            if(k<slots.size()) {
                const auto& forms=slots[k];
                const std::uint32_t forms_count=forms.size()>1?std::uint32_t(forms.size()):0;
                std::memcpy(slot,&forms[0],4);std::memcpy(slot+4,&forms_count,4);
                for(std::size_t f=0;f<forms.size();++f)std::memcpy(slot+8+4*f,&forms[f],4);
            }
            std::memcpy(ram.data()+list+(at+k)*slot_size,slot,slot_size);
        }
    }
    put(ram,count_at,count+row);
    if(const std::uint32_t system=word(ram,system_pointer)&0x1FFFFFF)
        for(const std::uint32_t where:saved_slot) {
            const std::uint32_t chosen=word(ram,system+where);
            if(chosen>=at && chosen<at+row && !std::getenv("BT2_RESERVE_KEEP_SAVED_SLOT")) {
                note("the last chosen slot "+std::to_string(chosen)+" is in the reserve row: the cursor starts on the first slot");
                put(ram,system+where,0);
            }
        }
    // The new fighters unlocked in the save, with the two costumes every fighter starts with: their records are unused by the
    // original game, and without them a fight cannot transform to or from them.
    if(const std::uint32_t save=word(ram,save_pointer)&0x1FFFFFF)
        for(const auto& forms:slots)
            for(const std::uint32_t number:forms) {
                if(number<134 && number!=98)continue; // The game's own fighters keep their records; 98 is the hole a mod fills (its record is 97's: unused, never offered).
                const std::uint32_t record=save+(number<save_first_late?save_records:save_records_late)+4*number;
                std::uint16_t costumes,unlocked;std::memcpy(&costumes,ram.data()+record,2);std::memcpy(&unlocked,ram.data()+record+2,2);
                if(!unlocked){unlocked=1;std::memcpy(ram.data()+record+2,&unlocked,2);note("fighter "+std::to_string(number)+" unlocked in the save (record "+hex(record)+")");}
                if(!(costumes&3)){costumes|=3;std::memcpy(ram.data()+record,&costumes,2);}
            }
    built_state=state;first_reserve=at;end_reserve=at+row;total=count+row;pending_picture[0]=pending_picture[1]=0;
    extendPacks(rt,state);
    note("select screen built: state "+hex(state)+", a row at "+std::to_string(at)+" of "+std::to_string(count)+" slots, "+std::to_string(slots.size())+" holding fighters; packs "+hex(word(ram,state+state_icons))+", "+hex(word(ram,state+state_names))+", "+hex(word(ram,state+state_names2)));
}

// A row move of the select screen: as the game's, but stopping on a reserve row it passed over (the column as it was).
void moveRow(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base,PS2Runtime::RecompiledFunction generated,int step) {
    auto& rt=*static_cast<EeRuntime*>(base);
    const std::uint32_t list=ctx->r[4].low&0x1FFFFFF,column_at=ctx->r[5].low&0x1FFFFFF,row_at=ctx->r[6].low&0x1FFFFFF;
    const auto rows=std::int32_t(ctx->r[7].low);
    auto ram=rt.memory();
    const std::uint32_t old_row=word(ram,row_at),old_column=word(ram,column_at);
    generated(rdram,ctx,base);
    ram=rt.memory();
    const std::uint32_t state=liveState(ram);
    if(!state || rows<=0 || (list!=state+state_list && list!=state+state_list+second_list))return;
    extendPacks(rt,state);
    const std::uint32_t new_row=word(ram,row_at),reserve_row=first_reserve/row;
    for(std::int32_t r=(std::int32_t(old_row)+step+rows)%rows;r!=std::int32_t(new_row) && r!=std::int32_t(old_row);r=(r+step+rows)%rows)
        if(std::uint32_t(r)==reserve_row) {
            put(ram,row_at,reserve_row);put(ram,column_at,old_column);
            return;
        }
}
void nextRow(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {moveRow(rdram,ctx,base,generated_next_row,1);}
void previousRow(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {moveRow(rdram,ctx,base,generated_previous_row,-1);}

// The big picture of a reserve slot: the random slot's (the entries at 1387 + 133 and on are another kind of file: the game failed
// on them); for a new fighter its own, expanded in its place when the screen expands the random slot's.
void loader(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    const std::uint32_t index=std::uint32_t(ctx->r[4].low);
    if(index>=pictures_first+0x83 && index<pictures_first+140) {
        const auto ram=rt.memory();
        if(const std::uint32_t state=liveState(ram);state && word(ram,state+state_loading)==1) {
            extendPacks(rt,state);
            const std::uint32_t side=word(ram,state+state_loading_side);bool reserve;
            const std::uint32_t value=slotUnder(ram,state,side,reserve);
            if(reserve && value==index-pictures_first) {
                ctx->r[4].low=pictures_first+random_slot;
                const auto found=fighters.find(value);
                note("picture of slot "+std::to_string(value)+" asked on side "+std::to_string(side)+(found!=fighters.end()?" (a mod's fighter)":" (empty: the random slot's)"));
                if(side<2)pending_picture[side]=found!=fighters.end() && !found->second.picture.empty()?value:0;
            }
        }
    }
    generated_loader(rdram,ctx,base);
}
void expander(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    auto& rt=*static_cast<EeRuntime*>(base);
    auto ram=rt.memory();
    if(const std::uint32_t state=liveState(ram)) {
        const std::uint32_t side=word(ram,state+state_loading_side);
        const std::uint32_t source=std::uint32_t(ctx->r[4].low)&0x1FFFFFF,target=std::uint32_t(ctx->r[5].low)&0x1FFFFFF;
        if(side<2 && pending_picture[side] && target && source==(word(ram,state+state_loaded+4*side)&0x1FFFFFF)) {
            const std::uint32_t number=pending_picture[side];pending_picture[side]=0;
            if(const auto picture=bpe::expand(fighters[number].picture);picture && std::uint64_t(target)+picture->size()<=ram.size()) {
                std::memcpy(ram.data()+target,picture->data(),picture->size());
                if(const std::uint32_t size_at=std::uint32_t(ctx->r[6].low)&0x1FFFFFF)put(ram,size_at,std::uint32_t(picture->size()));
                ctx->r[2].low=ctx->r[5].low;
                ctx->pc=std::uint32_t(ctx->r[31].low);
                note("fighter "+std::to_string(number)+"'s picture expanded, "+std::to_string(picture->size())+" bytes, side "+std::to_string(side));
                return;
            }
        }
    }
    generated_expander(rdram,ctx,base);
}

// A pad whose side's cursor rests on an empty reserve slot: its Cross is not seen (the screen would take the slot as chosen).
std::uint16_t hidden(unsigned port) {
    if(!runtime_)return 0;
    const auto ram=runtime_->memory();
    const std::uint32_t state=liveState(ram);
    static std::uint32_t last_state=0,last_where[2]{~0u,~0u};
    if(state!=last_state) {
        note(state?"select screen live at "+hex(state):"select screen left (state "+hex(word(ram,select_state_pointer))+")");
        last_state=state;last_where[0]=last_where[1]=~0u;
    }
    if(state && port<2) { // The cursor's moves, one line each.
        bool reserve;const std::uint32_t value=slotUnder(ram,state,port+word(ram,state+state_first_pad_side),reserve);
        const std::uint32_t where=word(ram,state+state_row+4*port)<<8|word(ram,state+state_column+4*port);
        if(where!=last_where[port]) {
            last_where[port]=where;
            if(debug_log::enabled())debug_log::event("Reserve slots: pad "+std::to_string(port)+" cursor row "+std::to_string(where>>8)+" column "+std::to_string(where&255)+" on "+hex(value)+(reserve?" (reserve row)":""));
        }
    }
    if(!state)return 0;
    extendPacks(*runtime_,state); // Each field until the screen's packs are loaded.
    return onMarker(ram,state,port+word(ram,state+state_first_pad_side))?cross:0;
}

bool expected(std::span<const std::uint8_t> ram,std::uint32_t address,std::uint32_t size,std::uint64_t hash,const char* what) {
    if(ram.size()<std::uint64_t(address)+size)return false;
    const auto found=nativeCodeHash(ram.subspan(address,size));
    if(!hash)std::cerr<<"Reserve slots: "<<what<<" code hash 0x"<<std::hex<<found<<std::dec<<std::endl;
    return !hash || found==hash;
}
}

namespace reserve_slots {
bool modsAddFighters() {readMods();return !slots.empty();}

bool install(EeRuntime& runtime,unsigned rows,std::uint32_t marker) {
    const auto ram=runtime.memory();
    if(!rows)return false;
    if(!expected(ram,builder_address,builder_size,builder_hash,"list builder")
        || !expected(ram,next_row_address,next_row_size,next_row_hash,"next row")
        || !expected(ram,previous_row_address,previous_row_size,previous_row_hash,"previous row")
        || !expected(ram,loader_address,loader_size,loader_hash,"loader")
        || !expected(ram,expander_address,expander_size,expander_hash,"expander"))return false;
    readMods();
    for(const auto& patched:gamePatch("reserve_slots").words)runtime.allowOverlayPatchWord(patched.address,patched.patched);
    reserve_marker=marker;built_state=first_reserve=end_reserve=total=0;runtime_=&runtime;
    generated_builder=runtime.replaceFunction(builder_address,builder);
    generated_next_row=runtime.replaceFunction(next_row_address,nextRow);
    generated_previous_row=runtime.replaceFunction(previous_row_address,previousRow);
    generated_loader=runtime.replaceFunction(loader_address,loader);
    generated_expander=runtime.replaceFunction(expander_address,expander);
    runtime.pad_hidden=[previous=runtime.pad_hidden](unsigned port){return std::uint16_t((previous?previous(port):0)|hidden(port));};
    if(!slots.empty())std::cerr<<"Reserve slots: "<<slots.size()<<" slots of new fighters from mods, "<<fighters.size()<<" fighters' icons, names and pictures"<<std::endl;
    return true;
}
}
