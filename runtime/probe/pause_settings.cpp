#include "pause_settings.h"
#include "ee/guest_free_memory.h"
#include "ee/ee_runtime.h"
#include "ee/native_functions.h"
#include "host/debug_log.h"
#include "host/live_flags.h"
#include <algorithm>
#include <array>
#include <iterator>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

namespace {
// The pause menus (function 0x1061B8 returns one by the pause kind).
constexpr std::uint32_t menus[]={0x33F920,0x33F9D8,0x33FB68,0x33FC40,0x33FD18,0x33FF80,0x33FDB0,0x33FE68,0x33FAB0};
constexpr std::uint32_t row_size=0x20,rows_at=0,count_at=4,chosen_at=0x18,type_at=0x1C,type_open=4,structure_size=0x38;
constexpr std::uint32_t image_row_template=0x33F5C8,sub_template=0x33F848; // The Yes/No menu's image row (a plain banner); the COM menu's structure.
// Free main memory (zero in every dump of a fight), at its end: the rows of the menus with one more, the pages, the texts.
constexpr std::uint32_t menu_rows=guest_free_memory::pause_menus,menu_rows_step=0x140,pages_at=menu_rows+0x10000,page_step=0x400,texts_at=menu_rows+0x20000,text_slot=0x80;
static_assert(texts_at+0x80*64<=guest_free_memory::pause_menus_end,"The pause menus' memory (ee/guest_free_memory.h)");
constexpr std::uint32_t lookup_function=0x106970,lookup_size=36,pause_index_base=0x4016; // Row ids are 0x4000 + slot; the lookup gets id + 22.
constexpr unsigned max_texts=64;
constexpr std::uint16_t edge_cross=1,edge_left=2,edge_right=4;

EeRuntime* runtime_=nullptr;
std::function<const Settings*()> settings_;
std::function<void(const std::function<void(Settings&)>&)> change_;
std::function<std::uint16_t()> previous_presses;
PS2Runtime::RecompiledFunction original_lookup=nullptr;
bool tried=false,ready=false;unsigned fields=0;

struct Row {
    std::function<std::string()> text;            // The row's text now ("V-sync: On").
    std::function<void(int)> change;              // Left (-1), Right (+1) or Cross (+1): changes the value.
    int page=-1;                                  // A submenu: the page it opens.
    bool overlay=false;                           // Cross opens the port's settings menu.
    unsigned slot=0;std::string shown;            // Its text slot, and what is written there.
};
struct Page {std::vector<Row> rows;Row title;std::uint32_t address=0;};
std::vector<Page> pages;
struct Extended {std::uint32_t menu,old_count;};
std::vector<Extended> opened_menus;
// The pages drawn by the game (Video, Audio...) are built but off for now (the user, 2026-12-05): "Settings" opens the port's settings screen
// (with the preview of the game) directly. Set to true to have the native pages again.
constexpr bool native_pages=false;
std::uint32_t texts_used=0;

std::uint32_t word(std::uint32_t a) {std::uint32_t v=0;a&=0x1FFFFFF;if(a+4<=runtime_->memory().size())std::memcpy(&v,runtime_->memory().data()+a,4);return v;}
std::uint16_t half(std::uint32_t a) {std::uint16_t v=0;a&=0x1FFFFFF;if(a+2<=runtime_->memory().size())std::memcpy(&v,runtime_->memory().data()+a,2);return v;}
void put(std::uint32_t a,std::uint32_t v) {a&=0x1FFFFFF;if(a+4<=runtime_->memory().size())std::memcpy(runtime_->memory().data()+a,&v,4);}
std::uint8_t* at(std::uint32_t a) {return runtime_->memory().data()+(a&0x1FFFFFF);}

// ---- The text function wrapped: the port's ids give the port's texts.
void lookup(std::uint8_t* rdram,R5900Context* ctx,PS2Runtime* base) {
    const std::uint32_t index=ctx->r[4].low;
    if(index>=pause_index_base && index<pause_index_base+max_texts) {
        ctx->r[2].low=texts_at+(index-pause_index_base)*text_slot;ctx->r[2].high=0;
        ctx->pc=ctx->r[31].low;
        return;
    }
    original_lookup(rdram,ctx,base);
}

void writeText(Row& row) {
    const std::string text=row.text?row.text():std::string();
    if(text==row.shown)return;
    row.shown=text;
    std::uint8_t* slot=at(texts_at+row.slot*text_slot);
    std::memset(slot,0,text_slot);
    slot[0]=0xFF;slot[1]=0xFE; // The byte order mark each message starts with.
    for(std::size_t i=0;i<text.size() && i<30;++i)slot[2+2*i]=std::uint8_t(text[i]);
}

bool plausible(std::uint32_t menu) {
    const std::uint32_t rows=word(menu+rows_at),count=word(menu+count_at);
    if(rows<0x330000 || rows>=0x340000 || count<3 || count>9)return false;
    if(half(rows)!=0xFFFF || word(rows+4)!=1)return false;
    for(std::uint32_t k=1;k<count;++k)if(half(rows+k*row_size)>200 || word(rows+k*row_size+4)>40)return false;
    return true;
}

std::string onOff(bool on) {return on?"On":"Off";}
unsigned sizeOf(const Settings& s) {return s.super_sampling>=16 && s.quad_scanout?2u:s.super_sampling>=4?1u:0u;}
unsigned smoothingOf(const Settings& s) {return s.super_sampling==2||s.super_sampling==8?1u:s.super_sampling==16?2u:0u;}
void setResolution(Settings& s,unsigned size,unsigned smoothing) {
    if(size==0){s.super_sampling=smoothing>0?2u:1u;s.quad_scanout=false;}
    else if(size==1){s.super_sampling=smoothing==0?4u:smoothing==1?8u:16u;s.quad_scanout=false;}
    else {s.super_sampling=16;s.quad_scanout=true;}
}

Row toggle(const char* label,bool Settings::*field) {
    Row row;
    row.text=[label,field]{const Settings* s=settings_?settings_():nullptr;return std::string(label)+": "+(s?onOff(s->*field):"?");};
    row.change=[field](int){change_([field](Settings& s){s.*field=!(s.*field);});};
    return row;
}
Row volume(const char* label,unsigned Settings::*field) {
    Row row;
    row.text=[label,field]{const Settings* s=settings_?settings_():nullptr;return std::string(label)+": "+(s?std::to_string(s->*field):"?")+"%";};
    row.change=[field](int direction){change_([field,direction](Settings& s){
        int v=int(s.*field)+10*direction;if(v>100)v=0;if(v<0)v=100;s.*field=unsigned(v);});};
    return row;
}

void definePages() {
    pages.assign(3,Page{});
    // 0: the settings' list. 1: Video. 2: Audio.
    Row video;video.text=[]{return std::string("Video");};video.page=1;
    Row audio;audio.text=[]{return std::string("Audio");};audio.page=2;
    Row advanced;advanced.text=[]{return std::string("Advanced settings");};advanced.overlay=true;
    pages[0].rows={video,audio,advanced};
    Row size;
    size.text=[]{const Settings* s=settings_?settings_():nullptr;static const char* names[3]={"1x","2x","4x (heavy)"};return std::string("Resolution: ")+(s?names[sizeOf(*s)]:"?");};
    size.change=[](int d){change_([d](Settings& s){setResolution(s,(sizeOf(s)+(d>0?1:2))%3,smoothingOf(s));});};
    Row edges;
    edges.text=[]{const Settings* s=settings_?settings_():nullptr;static const char* names[3]={"Off","Medium","High"};return std::string("Edge smoothing: ")+(s?(sizeOf(*s)==2?"-":names[smoothingOf(*s)]):"?");};
    edges.change=[](int d){change_([d](Settings& s){if(sizeOf(s)!=2)setResolution(s,sizeOf(s),(smoothingOf(s)+(d>0?1:2))%3);});};
    pages[1].rows={toggle("Full screen",&Settings::fullscreen),toggle("V-sync",&Settings::vsync),
                   toggle("Low input lag",&Settings::low_input_lag),size,edges};
    pages[2].rows={volume("Master volume",&Settings::master_volume),volume("Music",&Settings::music_volume),
                   volume("Voices",&Settings::voice_volume),volume("Effects",&Settings::effects_volume)};
    const char* titles[3]={"Settings","Video","Audio"};
    for(unsigned p=0;p<pages.size();++p) {
        pages[p].title.text=[t=std::string(titles[p])]{return t;};
        pages[p].title.slot=texts_used++;
        for(auto& row:pages[p].rows)row.slot=texts_used++;
    }
}

// The structures in guest memory: each page a menu structure (a copy of the COM menu's) with an image row first, then its rows.
void buildPages() {
    for(unsigned p=0;p<pages.size();++p) {
        Page& page=pages[p];
        page.address=pages_at+p*page_step;
        const std::uint32_t rows=page.address+0x40,count=std::uint32_t(page.rows.size())+1;
        std::memcpy(at(page.address),at(sub_template),structure_size);
        put(page.address+rows_at,rows);put(page.address+count_at,count);put(page.address+0xC,0x00320020); // The window's padding: room for the title row (text takes a line the banner image does not).put(page.address+chosen_at,1);put(page.address+type_at,0);
        // The first row: the page's title, a plain row the cursor skips (the byte at +0x19).
        std::uint8_t* head=at(rows);
        std::memcpy(head,at(word(sub_template)+row_size),row_size);
        const std::uint16_t title_id=std::uint16_t(0x4000+page.title.slot);
        std::memcpy(head,&title_id,2);std::memcpy(head+2,&title_id,2);head[0x19]=1;
    }
    for(unsigned p=0;p<pages.size();++p) {
        Page& page=pages[p];
        const std::uint32_t rows=page.address+0x40;
        for(std::size_t i=0;i<page.rows.size();++i) {
            std::uint8_t* row=at(rows+std::uint32_t(i+1)*row_size);
            std::memset(row,0,row_size);
            const std::uint16_t id=std::uint16_t(0x4000+page.rows[i].slot);
            std::memcpy(row,&id,2);std::memcpy(row+2,&id,2);
            const std::uint32_t kind=2,sub=page.rows[i].page>=0?pages[std::size_t(page.rows[i].page)].address:0;
            std::memcpy(row+8,&sub,4);std::memcpy(row+0x14,&kind,4);
        }
    }
}

// Every pause menu gets a last row "Settings" that opens page 0.
void extendMenus() {
    unsigned k=0;
    for(const std::uint32_t menu:menus) {
        const std::uint32_t rows=word(menu+rows_at),count=word(menu+count_at),place=menu_rows+k++*menu_rows_step;
        std::memcpy(at(place),at(rows),count*row_size);
        std::uint8_t* row=at(place+count*row_size);
        std::memcpy(row,at(rows+row_size),row_size); // A plain row's copy.
        const std::uint16_t id=std::uint16_t(0x4000+max_texts-1);
        std::memcpy(row,&id,2);std::memcpy(row+2,&id,2);
        const std::uint32_t action=0x0E,none=0,sub=native_pages?pages[0].address:0;
        std::memcpy(row+4,&action,4);std::memcpy(row+8,&sub,4);std::memcpy(row+0xC,&none,4);
        put(menu+rows_at,place);put(menu+count_at,count+1);
        opened_menus.push_back({menu,count});
    }
    // The text of that row.
    static const char16_t settings[]=u"Settings";
    std::uint8_t* slot=at(texts_at+(max_texts-1)*text_slot);
    std::memset(slot,0,text_slot);slot[0]=0xFF;slot[1]=0xFE;std::memcpy(slot+2,settings,sizeof settings);
}

void setUp() {
    tried=true;
    for(const std::uint32_t menu:menus)if(!plausible(menu)) {
        std::cerr<<"Pause settings: the pause menu at 0x"<<std::hex<<menu<<std::dec<<" is not as expected; no Settings line"<<std::endl;
        debug_log::event("Pause settings: the pause tables are not the expected ones; no Settings line");
        return;
    }
    definePages();buildPages();extendMenus(); // The pages are built even when off (the row may open them).
    ready=true;
    std::cerr<<"Pause settings: a Settings line in "<<opened_menus.size()<<" pause menus"<<std::endl;
    debug_log::event("Pause settings: a Settings line in the game's pause menus");
}

std::uint16_t perField() {
    const std::uint16_t other=previous_presses?previous_presses():std::uint16_t(0);
    ++fields;
    if(!tried && fields>120)setUp(); // The game is up (its data is in place).
    if(!ready)return other;
    {
        // A pause menu opening, or the one opened last closing (its window's state: 4 open, 0 closed). Each menu on its own: a menu left
        // marked open in memory (a fight's, after the fight was left from it) hid a later pause's opening when any open menu counted
        // as "a pause is open", and the settings showed the old fight behind them (the user, 2026-12-05, in the open world).
        static std::array<bool,std::size(menus)> was{};static int last=-1;
        for(std::size_t n=0;n<std::size(menus);++n) {
            const bool open=word(menus[n]+type_at)==type_open;
            if(open==was[n])continue;
            was[n]=open;
            if(open)last=int(n);else if(last!=int(n))continue;else last=-1;
            std::cerr<<"Pause settings: pause menu "<<n<<(open?" opened":" closed")<<" at field "<<fields<<std::endl;
            if(pause_settings::pause_changed)pause_settings::pause_changed(open);
        }
        pause_settings::pause_open=last>=0;
    }
    if(!native_pages) {
        // "Settings" is a row that does nothing for the game: chosen and confirmed with Cross, the port's settings screen opens (the session
        // keeps the press from the game while the row is chosen).
        bool selected=false;
        for(const auto& e:opened_menus)
            if(word(e.menu+type_at)==type_open && word(e.menu+chosen_at)==e.old_count)selected=true;
        live_flags::pause_page_active=selected;
        const unsigned edges=live_flags::page_edges.exchange(0);
        if(selected && (edges&edge_cross))live_flags::open_overlay=true;
        return other;
    }
    // Which of the port's pages is open, and its chosen row.
    int open=-1;std::uint32_t chosen=0;
    for(unsigned p=0;p<pages.size();++p)
        if(word(pages[p].address+type_at)==type_open) {open=int(p);chosen=word(pages[p].address+chosen_at);}
    for(auto& page:pages) {writeText(page.title);for(auto& row:page.rows)writeText(row);}
    // A page just closed starts at its first row next time.
    for(auto& page:pages)if(word(page.address+type_at)==0 && word(page.address+chosen_at)==0)put(page.address+chosen_at,1);
    // The port keeps Cross, Left and Right from the game only on a row that changes a value (or opens the port's menu); on a row that opens
    // a submenu Cross is the game's.
    live_flags::pause_page_active=open>=0 && chosen>=1 && chosen<=pages[std::size_t(open)].rows.size() && pages[std::size_t(open)].rows[chosen-1].page<0;
    const unsigned edges=live_flags::page_edges.exchange(0);
    if(open>=0 && edges && chosen>=1 && chosen<=pages[std::size_t(open)].rows.size()) {
        Row& row=pages[std::size_t(open)].rows[chosen-1];
        if(row.overlay) {if(edges&edge_cross)live_flags::open_overlay=true;}
        else if(row.page<0 && row.change) {
            if(edges&edge_left)row.change(-1);
            else if(edges&(edge_right|edge_cross))row.change(1);
        }
    }
    return other;
}
}

namespace pause_settings {
bool install(EeRuntime& runtime,std::function<const Settings*()> settings,std::function<void(const std::function<void(Settings&)>&)> change) {
    runtime_=&runtime;settings_=std::move(settings);change_=std::move(change);
    const auto ram=runtime.memory();
    // The text function must be the expected code: its hash is checked, as the beam struggle's.
    const auto hash=nativeCodeHash(ram.subspan(lookup_function,lookup_size));
    static constexpr std::uint64_t lookup_hash=0x5cc2d29a6e6a0599ull;
    if(lookup_hash && hash!=lookup_hash) {
        std::cerr<<"Pause settings: the game's text function differs; off"<<std::endl;
        return false;
    }
    if(!lookup_hash)std::cerr<<"Pause settings: text function hash 0x"<<std::hex<<hash<<std::dec<<std::endl;
    original_lookup=runtime.replaceFunction(lookup_function,lookup);
    previous_presses=runtime.pad_presses;runtime.pad_presses=perField;
    return true;
}
}
