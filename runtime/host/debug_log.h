// The debug log (the setting "Debug log" in Tech, BT2_DEBUG_LOG=<folder>): where a run's time goes, written as files a person can
// open, for finding what makes a game slow or stutter. Everything is written to the folder:
//   system.txt   the computer (Windows, processor, memory, display, graphics card), the settings and the BT2_ variables of the run
//   events.log   what happened and when: settings changed, the menu opened and closed, the scanout size, long pauses, the end
//   summary.csv  one row per second: pictures per second, the slowest and the 99th percentile picture, how many took longer than
//                1.25 fields (20.9 ms), 2 fields (33 ms), 3 fields (50 ms); the process's processor use, memory; the graphics
//                card's use, memory, clock, temperature, power (from nvidia-smi, when there is one); audio underruns
//   frames.csv   one row per picture: its time and where it went (scanout, showing, waiting for the GS threads, their work,
//                VIF1, VU1, GPU flush), the picture's size
//   input.csv    once a second, how often each face button went down: as the controller reports between fields, at the field start, and as
//                the game was given it (a gap between them means presses were lost on the way)
//   display.log  each second the display got fewer pictures than expected (the frame rate target in fights, else what was handed
//                over): the game's pictures and fields, the in-between pictures drawn, late and left out, what the presenter was handed,
//                replaced and presented, how long it held pictures and how long they took on the card, and the likely reason (also a line
//                in events.log). summary.csv's last columns hold the same figures every second, with the frame rate shown in the corner.
//   stutters.log each picture much slower than the usual one (the median of the last second, and over 25 ms) with its row and the events just before
//   hotspots.log where the game's own code spent its time in slow seconds (and every tenth second): the guest program counter sampled
//                every millisecond, the busiest 64-byte places with their share. Match the addresses to the function map (work/bt2-generation/candidates.csv)
// A picture here is one flip of the game's display. Thread-safe; written without waiting for the disk (flushed each second).
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "host/video_memory.h"
#include "host/window_presenter.h"
#include <functional>
#include <windows.h>
#include <psapi.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdlib.h>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string_view>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace debug_log {
// One of the log's files: written to in memory under the log's lock, and to the disk by the log's writer thread (Log::write). Writing
// and flushing the files on the game's thread took 10 to 25 ms at times (the lab's stutters of 2026-12-05 showed the game's thread in
// basic_filebuf::sync): the log made the stutters it was to find.
class Sink {
public:
    void open(const std::filesystem::path& path) {path_=path;std::ofstream(path,std::ios::trunc);opened_=true;}
    bool is_open() const {return opened_;}
    template<class T> Sink& operator<<(const T& value) {text_<<value;return *this;}
    Sink& operator<<(std::ios_base&(*manipulator)(std::ios_base&)) {text_<<manipulator;return *this;}
    void flush() {} // The writer thread writes.
    // What was written since the last call (under the log's lock), and the file it goes to.
    std::string take() {std::string text=text_.str();text_.str({});text_.clear();return text;}
    const std::filesystem::path& path() const {return path_;}
private:
    std::filesystem::path path_;std::ostringstream text_;bool opened_=false;
};

struct Flip {
    unsigned flip=0,width=0,height=0;
    double picture_ms=0,scanout_ms=0,show_ms=0,gs_wait_ms=0,renderer_ms=0,vif1_ms=0,vu1_ms=0,flush_ms=0;
    unsigned fields=0,in_between_shown=0,in_between_late=0,audio_underruns=0;
    unsigned long long presented=0; // Pictures sent to the display so far (the window presenter's count).
    double pacer_wait_s=0;
    // The frame rate target and how it is met (the fights and the open world): the pictures a second asked for (30, 60, 90, 120),
    // the in-between pictures per step allowed now, the samples per pixel in use and the four-times scanout; the in-between renderer's
    // totals (drawn, left out because late).
    unsigned target_fps=30,pictures_per_step=1,samples=1;bool quad=false;
    unsigned long long in_between_drawn=0,in_between_left_out=0;
};

class Log {
public:
    bool on() const {return on_;}
    std::string folder() const {return folder_.string();}

    void start(const std::filesystem::path& folder) {
        std::lock_guard guard(lock_);
        if(on_)return;
        folder_=folder;std::error_code error;std::filesystem::create_directories(folder_,error);
        events_.open(folder_/"events.log");frames_.open(folder_/"frames.csv");summary_.open(folder_/"summary.csv");stutters_.open(folder_/"stutters.log");
        frames_<<"flip,picture_ms,scanout_ms,show_ms,gs_wait_ms,renderer_ms,vif1_ms,vu1_ms,flush_ms,width,height,fields,in_between_shown,in_between_late,audio_underruns\n";
        summary_<<"seconds,pictures,fps,avg_ms,median_ms,p99_ms,max_ms,fields_per_s,over_20_9ms,over_33ms,over_50ms,cpu_percent,working_set_mb,private_mb,threads,gpu_util_percent,gpu_mem_used_mb,gpu_sm_mhz,gpu_temp_c,gpu_power_w,audio_underruns,pacer_wait_s,process_vram_mb,vram_budget_mb,presented_per_s"
                    ",fps_shown,target_fps,handed_per_s,replaced_per_s,present_wait_avg_ms,present_wait_max_ms,present_gpu_avg_ms,present_gpu_max_ms,in_between_drawn_per_s,in_between_late_per_s,in_between_left_out_per_s,pictures_per_step,samples,quad_scanout,audio_underruns_per_s,menu_open\n";
        display_.open(folder_/"display.log");
        display_<<"Each second the display got fewer pictures than expected: what the game, the in-between renderer, the presenter and the cards did.\n"
                  "expected: the frame rate target in fights and the open world (with in-between pictures drawn that second), else what was handed over.\n\n";
        start_=std::chrono::steady_clock::now();window_=start_;on_=true;
        last_cpu_=cpuSeconds();last_wall_=0;
        eventLocked("Debug log started");
        gpu_thread_=std::thread([this]{gpuMonitor();});
        writer_thread_=std::thread([this]{
            for(;;) {
                Sleep(250);
                write();
                std::lock_guard guard(lock_);if(stop_)return;
            }
        });
    }
    // What the files were given since the last write, appended to them (the writer thread; at the end, the destructor).
    void write() {
        std::vector<std::pair<std::filesystem::path,std::string>> pending;
        {
            std::lock_guard guard(lock_);
            for(Sink* sink:{&events_,&frames_,&summary_,&stutters_,&input_,&hotspots_,&display_})
                if(sink->is_open())if(auto text=sink->take();!text.empty())pending.push_back({sink->path(),std::move(text)});
        }
        for(const auto& [path,text]:pending)std::ofstream(path,std::ios::app|std::ios::binary)<<text;
    }
    ~Log() {
        if(!on_)return;
        {std::lock_guard guard(lock_);stop_=true;}
        {std::lock_guard guard(pc_lock_);pc_stop_=true;}
        if(pc_thread_.joinable())pc_thread_.join();
        if(gpu_thread_.joinable())gpu_thread_.join();
        if(writer_thread_.joinable())writer_thread_.join();
        {
            std::lock_guard guard(lock_);
            flushWindow(true);
            eventLocked("Debug log ended: "+std::to_string(total_pictures_)+" pictures, slowest "+std::to_string(total_max_ms_)+" ms, "+std::to_string(total_slow_)+" over 33 ms");
        }
        write();
    }

    // One row of input.csv (see above); the header is written with the first.
    void input(const std::string& row) {
        if(!on_)return;
        std::lock_guard guard(lock_);
        if(!input_.is_open()) {
            input_.open(folder_/"input.csv");
            input_<<"unix_s,cross_between,square_between,cross_field,square_field,cross_given,square_given,circle_between,triangle_between,circle_given,triangle_given,pad_connected,struggle_buttons_setting\n";
        }
        input_<<row<<'\n';
    }
    // Samples the game's program counter every millisecond from a thread of its own (hotspots.log): where the game's code spends its time.
    void watchPc(const volatile std::uint32_t* pc) {
        if(!on_ || pc_thread_.joinable())return;
        pc_=pc;
        pc_thread_=std::thread([this]{
            while(true) {
                Sleep(1);
                {std::lock_guard guard(pc_lock_);if(pc_stop_)return;const std::uint32_t at=*pc_;++hot_[at>>6];++hot_total_;}
            }
        });
    }
    void flush() {if(on_)write();} // Now (before the program ends by itself); otherwise the writer thread writes every quarter second.
    // Where the game's thread was over the last milliseconds (host/sample_profiler.h, recentPlaces); set where its sampler starts.
    std::function<std::string(unsigned)> recent_places;
    // The presenter's counts (host/window_presenter.h), read once a second; set where the window is made.
    std::function<WindowPresenter::Stats()> present_stats;
    // The frame rate the player sees in the corner (host/player_session.h), each time it changes.
    void shownRate(double fps) {if(on_)shown_rate_=fps;}
    // The in-game menu is open (the game stands still): its seconds are not judged.
    void menuOpen(bool open) {if(on_)menu_open_=open;}
    // Something happened (settings changed, the menu opened, ...): a line in events.log, with the time.
    void event(const std::string& text) {
        if(!on_)return;
        std::lock_guard guard(lock_);
        eventLocked(text);
    }
    // The computer and the run, once at the start (system.txt).
    void system(const std::string& settings_text) {
        if(!on_)return;
        std::ofstream out(folder_/"system.txt");
        SYSTEM_INFO info{};GetNativeSystemInfo(&info);
        MEMORYSTATUSEX memory{sizeof memory};GlobalMemoryStatusEx(&memory);
        OSVERSIONINFOW version{sizeof version};
        out<<"Processors (logical): "<<info.dwNumberOfProcessors<<"\nProcessor: "<<registryText(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",L"ProcessorNameString")
           <<"\nMemory: "<<memory.ullTotalPhys/(1024*1024)<<" MB, "<<memory.ullAvailPhys/(1024*1024)<<" MB free, "<<memory.ullTotalPageFile/(1024*1024)<<" MB page file\n";
        out<<"Windows: "<<registryText(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",L"ProductName")<<' '<<registryText(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",L"DisplayVersion")
           <<" build "<<registryText(L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",L"CurrentBuildNumber")<<"\n";
        DEVMODEA mode{};mode.dmSize=sizeof mode;
        if(EnumDisplaySettingsA(nullptr,ENUM_CURRENT_SETTINGS,&mode))out<<"Display: "<<mode.dmPelsWidth<<" x "<<mode.dmPelsHeight<<" at "<<mode.dmDisplayFrequency<<" Hz, "<<mode.dmBitsPerPel<<" bits\n";
        out<<"Power plan / game mode are not read here.\n\nGraphics cards (nvidia-smi):\n"<<command("nvidia-smi --query-gpu=name,driver_version,memory.total,pcie.link.gen.current,pcie.link.width.current,clocks.max.sm,power.limit --format=csv")
           <<"\nSettings:\n"<<settings_text<<"\nEnvironment (BT2_*):\n";
        for(char** e=_environ;e && *e;++e)if(std::string_view(*e).starts_with("BT2_"))out<<"  "<<*e<<"\n";
    }
    // One picture (a flip): its row in frames.csv, the second's figures, and a note in stutters.log when it was slow.
    void flip(const Flip& f) {
        if(!on_)return;
        std::lock_guard guard(lock_);
        char row[320];
        std::snprintf(row,sizeof row,"%u,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%u,%u,%u,%u,%u,%u",f.flip,f.picture_ms,f.scanout_ms,f.show_ms,f.gs_wait_ms,f.renderer_ms,f.vif1_ms,f.vu1_ms,f.flush_ms,f.width,f.height,f.fields,f.in_between_shown,f.in_between_late,f.audio_underruns);
        frames_<<row<<'\n';
        times_.push_back(f.picture_ms);underruns_=f.audio_underruns;pacer_wait_=f.pacer_wait_s;presented_=f.presented;latest_=f;
        ++total_pictures_;total_max_ms_=std::max(total_max_ms_,f.picture_ms);if(f.picture_ms>33)++total_slow_;
        if(f.width!=last_width_ || f.height!=last_height_) {
            eventLocked("The picture's size is "+std::to_string(f.width)+" x "+std::to_string(f.height)+" (flip "+std::to_string(f.flip)+")");
            last_width_=f.width;last_height_=f.height;
        }
        usual_.push_back(f.picture_ms);if(usual_.size()>60)usual_.pop_front();
        double median_now=16.7;
        {std::vector<double> sorted(usual_.begin(),usual_.end());std::sort(sorted.begin(),sorted.end());median_now=sorted[sorted.size()/2];}
        fields_now_=f.fields;
        if(f.picture_ms>25 && f.picture_ms>1.6*median_now+3) {
            stutters_<<std::fixed<<seconds()<<" s  flip "<<f.flip<<": "<<f.picture_ms<<" ms (usual "<<median_now<<"; scanout "<<f.scanout_ms<<", show "<<f.show_ms<<", waited for GS "<<f.gs_wait_ms<<", GS work "<<f.renderer_ms
                     <<", VIF1 "<<f.vif1_ms<<", VU1 "<<f.vu1_ms<<", flush "<<f.flush_ms<<"); size "<<f.width<<" x "<<f.height<<"\n";
            // Where the game's thread was during it (BT2_SAMPLE_PROFILE's sampler, about one sample a millisecond): the time no
            // column above holds (the game's own code, a service, a wait) shows here; tools/perf/name_stutters.py names the places.
            if(recent_places)stutters_<<"      game thread: "<<recent_places(unsigned(f.picture_ms))<<"\n";
            for(const auto& line:recent_)stutters_<<"      before: "<<line<<"\n";
        }
        if(seconds()-window_s_>=1.0)flushWindow(false);
    }

private:
    bool on_=false;std::filesystem::path folder_;std::mutex lock_;Sink events_,frames_,summary_,stutters_,input_,hotspots_,display_;std::thread writer_thread_;
    Flip latest_,window_first_;bool window_started_=false;std::atomic<double> shown_rate_{0};std::atomic<bool> menu_open_{false};unsigned last_window_underruns_=0;
    std::chrono::steady_clock::time_point start_,window_;double window_s_=0,last_cpu_=0,last_wall_=0;
    std::vector<double> times_;unsigned long long presented_=0,last_presented_=0;unsigned underruns_=0,last_width_=0,last_height_=0;double pacer_wait_=0;
    std::deque<double> usual_;unsigned long last_fields_=0,fields_now_=0;double last_fields_s_=0;
    std::mutex pc_lock_;std::unordered_map<std::uint32_t,unsigned> hot_;unsigned hot_total_=0;const volatile std::uint32_t* pc_=nullptr;std::thread pc_thread_;bool pc_stop_=false;
    std::deque<std::string> recent_;unsigned long total_pictures_=0,total_slow_=0;double total_max_ms_=0;
    std::thread gpu_thread_;bool stop_=false;
    std::string gpu_="";std::mutex gpu_lock_; // The latest nvidia-smi line.

    double seconds() const {return std::chrono::duration<double>(std::chrono::steady_clock::now()-start_).count();}
    void eventLocked(const std::string& text) {
        char stamp[32];std::snprintf(stamp,sizeof stamp,"%9.3f s  ",seconds());
        const std::string line=std::string(stamp)+text;
        events_<<line<<'\n';recent_.push_back(line);if(recent_.size()>8)recent_.pop_front();
    }
    static double cpuSeconds() {
        FILETIME created,exited,kernel,user;
        if(!GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user))return 0;
        const auto value=[](const FILETIME& t){return double((std::uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime)/1e7;};
        return value(kernel)+value(user);
    }
    void flushWindow(bool final) {
        const double now=seconds(),wall=now-window_s_;
        if(times_.empty() || wall<=0) {window_s_=now;return;}
        std::vector<double> sorted=times_;std::sort(sorted.begin(),sorted.end());
        double sum=0;unsigned over209=0,over33=0,over50=0;
        for(const double t:times_) {sum+=t;if(t>20.9)++over209;if(t>33)++over33;if(t>50)++over50;}
        const double p99=sorted[std::min(sorted.size()-1,std::size_t(double(sorted.size())*0.99))],median=sorted[sorted.size()/2];
        const double fields_per_s=wall>0?double(fields_now_-last_fields_)/wall:0;last_fields_=fields_now_;
        const bool slow=double(times_.size())/wall<0.85*(1000.0/std::max(median,1.0)) || p99>2.2*median+5 || fields_per_s<50;
        const double cpu=cpuSeconds();const double cpu_percent=wall>0?(cpu-last_cpu_)/wall*100.0:0;last_cpu_=cpu;
        // The process's memory, threads and video memory as the monitor thread last read them: on the game's thread the system's thread
        // list alone took 10 to 15 ms every second (the user's stutters of 2026-12-05, the game's thread in Log::flushWindow).
        std::string gpu;Process process;{std::lock_guard guard(gpu_lock_);gpu=gpu_;process=process_;}
        const auto& memory=process.memory;const DWORD threads=process.threads;const auto& vram=process.vram;
        if(gpu.empty())gpu=",,,,";
        char row[400];
        std::snprintf(row,sizeof row,"%.1f,%zu,%.1f,%.2f,%.2f,%.2f,%.2f,%.1f,%u,%u,%u,%.0f,%zu,%zu,%lu,",now,times_.size(),double(times_.size())/wall,sum/double(times_.size()),median,p99,sorted.back(),fields_per_s,over209,over33,over50,cpu_percent,
                      size_t(memory.WorkingSetSize/(1024*1024)),size_t(memory.PrivateUsage/(1024*1024)),threads);
        const double presented_rate=wall>0 && presented_>=last_presented_?double(presented_-last_presented_)/wall:0;last_presented_=presented_;
        summary_<<row<<gpu<<','<<underruns_<<','<<pacer_wait_<<','<<(vram.known?std::to_string(vram.used>>20):std::string())<<','<<(vram.known?std::to_string(vram.budget>>20):std::string())<<','<<presented_rate;
        // What the display got against what it should have, and where pictures went missing on the way.
        const WindowPresenter::Stats present=present_stats && !final?present_stats():WindowPresenter::Stats{}; // Not at the end: the window may be gone.
        const Flip& first=window_started_?window_first_:latest_;
        const auto per_s=[wall](double count){return wall>0?count/wall:0.0;};
        const double drawn=per_s(double(latest_.in_between_drawn-std::min(latest_.in_between_drawn,first.in_between_drawn)));
        const double late=per_s(double(latest_.in_between_late-std::min(latest_.in_between_late,first.in_between_late)));
        const double left_out=per_s(double(latest_.in_between_left_out-std::min(latest_.in_between_left_out,first.in_between_left_out)));
        const double handed=per_s(double(present.handed)),replaced=per_s(double(present.replaced));
        const double wait_avg=present.presented?present.wait_ms_sum/double(present.presented):0,gpu_avg=present.presented?present.gpu_ms_sum/double(present.presented):0;
        const double underruns_per_s=per_s(double(underruns_-std::min(underruns_,last_window_underruns_)));last_window_underruns_=underruns_;
        const bool menu=menu_open_.load();
        char more[400];
        std::snprintf(more,sizeof more,",%.1f,%u,%.1f,%.1f,%.2f,%.2f,%.2f,%.2f,%.1f,%.1f,%.1f,%u,%u,%d,%.1f,%d\n",shown_rate_.load(),latest_.target_fps,handed,replaced,wait_avg,present.wait_ms_max,gpu_avg,present.gpu_ms_max,
                      drawn,late,left_out,latest_.pictures_per_step,latest_.samples,latest_.quad?1:0,underruns_per_s,menu?1:0);
        summary_<<more;
        // Fewer pictures on screen than expected: in fights and the open world (in-between pictures drawn) the target; elsewhere what
        // was handed over. Not judged under the menu, at a loading screen's stand-still (the game ran under 5 fields), or at the start.
        const bool fight=drawn>5;
        const double expected=fight?double(latest_.target_fps):handed;
        if(!final && !menu && present_stats && fields_per_s>=5 && expected>=20 && presented_rate<0.85*expected && now>3) {
            std::string why;
            const auto add=[&why](const std::string& reason){why+=(why.empty()?"":"; ")+reason;};
            if(fields_per_s<55)add("the game ran slow ("+std::to_string(int(fields_per_s))+" fields a second of 60): the processor (process CPU "+std::to_string(int(cpu_percent))+" %)");
            if(fight && drawn+0.5<double(latest_.target_fps)-double(times_.size())/wall*0.9)add("too few in-between pictures drawn ("+std::to_string(int(drawn))+" a second, "+std::to_string(latest_.pictures_per_step)+" per step allowed; "+std::to_string(int(left_out))+" left out late)");
            if(replaced>2)add(std::to_string(int(replaced))+" pictures a second replaced in the presenter's queue before being shown");
            if(present.wait_ms_max>20)add("the presenter held pictures up to "+std::to_string(int(present.wait_ms_max))+" ms to keep the pace (average "+std::to_string(int(wait_avg))+")");
            if(present.gpu_ms_max>25)add("pictures took up to "+std::to_string(int(present.gpu_ms_max))+" ms on the graphics card before they could be shown (average "+std::to_string(int(gpu_avg))+")");
            if(handed+2<expected)add("only "+std::to_string(int(handed))+" pictures a second were handed to the presenter");
            if(why.empty())add("none of the above stood out");
            char head[200];
            std::snprintf(head,sizeof head,"%.1f s: the display got %.0f pictures a second, expected %.0f (shown in the corner: %.1f)",now,presented_rate,expected,shown_rate_.load());
            display_<<head<<"\n  game "<<times_.size()<<" pictures, "<<int(fields_per_s)<<" fields; in-between drawn "<<int(drawn)<<", late "<<int(late)<<", left out "<<int(left_out)<<", "<<latest_.pictures_per_step<<" per step; handed "<<int(handed)
                    <<", replaced "<<int(replaced)<<", presented "<<int(presented_rate)<<"; presenter wait avg/max "<<wait_avg<<"/"<<present.wait_ms_max<<" ms, GPU avg/max "<<gpu_avg<<"/"<<present.gpu_ms_max<<" ms; "<<latest_.samples<<" samples"<<(latest_.quad?" (4x scanout)":"")
                    <<"; CPU "<<int(cpu_percent)<<" %, graphics card (use %, memory MB, clock MHz, C, W) "<<gpu<<"\n  why: "<<why<<"\n";
            eventLocked("Fewer pictures on screen: "+std::to_string(int(presented_rate))+" a second, expected "+std::to_string(int(expected))+"; "+why+" (display.log)");
        }
        window_first_=latest_;window_started_=true;
        if(slow && !final)
            eventLocked("A slow second: "+std::to_string(times_.size())+" pictures (usual "+std::to_string(int(median))+" ms), slowest "+std::to_string(int(sorted.back()))+" ms, the game ran "+std::to_string(int(fields_per_s))+" fields a second, process CPU "+std::to_string(int(cpu_percent))+" %, graphics card (use %, memory MB, clock MHz, C, W) "+gpu);
        if(slow || int(now)%10==0)writeHotSpots(now,slow);
        times_.clear();window_s_=now;
        events_.flush();frames_.flush();summary_.flush();stutters_.flush();input_.flush();display_.flush();
    }
    void writeHotSpots(double now,bool slow) {
        std::unordered_map<std::uint32_t,unsigned> spots;unsigned total=0;
        {std::lock_guard guard(pc_lock_);spots.swap(hot_);total=hot_total_;hot_total_=0;}
        if(!total)return;
        std::vector<std::pair<unsigned,std::uint32_t>> order;
        for(const auto& [place,count]:spots)order.push_back({count,place});
        std::sort(order.rbegin(),order.rend());
        if(!hotspots_.is_open())hotspots_.open(folder_/"hotspots.log");
        hotspots_<<std::fixed<<std::setprecision(1)<<now<<" s ("<<(slow?"slow":"regular")<<", "<<total<<" samples):";
        for(std::size_t n=0;n<order.size() && n<10;++n)hotspots_<<"  0x"<<std::hex<<(order[n].second<<6)<<std::dec<<" "<<100.0*order[n].first/total<<"%";
        hotspots_<<"\n";hotspots_.flush();
    }
    // Windows keeps the toolhelp snapshot in tlhelp32.h; declared here to avoid including it everywhere.
    static HANDLE CreateToolhelp32SnapshotCompat();
    static DWORD countThreads(HANDLE);
    static std::string registryText(const wchar_t* key,const wchar_t* name) {
        wchar_t buffer[256]{};DWORD size=sizeof buffer;HKEY handle;
        if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,key,0,KEY_READ|KEY_WOW64_64KEY,&handle)!=ERROR_SUCCESS)return "?";
        const bool ok=RegQueryValueExW(handle,name,nullptr,nullptr,reinterpret_cast<LPBYTE>(buffer),&size)==ERROR_SUCCESS;RegCloseKey(handle);
        if(!ok)return "?";
        char narrow[256]{};WideCharToMultiByte(CP_UTF8,0,buffer,-1,narrow,sizeof narrow,nullptr,nullptr);return narrow;
    }
    // Runs a command without a window and returns what it printed (empty when it is not there).
    static std::string command(const std::string& text) {
        SECURITY_ATTRIBUTES attributes{sizeof attributes,nullptr,TRUE};HANDLE read=nullptr,write=nullptr;
        if(!CreatePipe(&read,&write,&attributes,0))return {};
        SetHandleInformation(read,HANDLE_FLAG_INHERIT,0);
        STARTUPINFOA startup{};startup.cb=sizeof startup;startup.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;startup.hStdOutput=write;startup.hStdError=write;
        PROCESS_INFORMATION process{};std::string line=text;
        std::string out;
        if(CreateProcessA(nullptr,line.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process)) {
            CloseHandle(write);write=nullptr;
            char buffer[512];DWORD got=0;
            while(ReadFile(read,buffer,sizeof buffer,&got,nullptr) && got)out.append(buffer,got);
            WaitForSingleObject(process.hProcess,2000);CloseHandle(process.hProcess);CloseHandle(process.hThread);
        }
        if(write)CloseHandle(write);
        CloseHandle(read);
        return out;
    }
    // nvidia-smi once a second (when there is an NVIDIA card): use, memory, clock, temperature, power.
    // Once a second, off the game's thread: the process's memory, threads and video memory, and nvidia-smi's line (when there is one).
    struct Process {PROCESS_MEMORY_COUNTERS_EX memory{};DWORD threads=0;video_memory::Info vram{};};
    Process process_;bool nvidia_=true;
    void gpuMonitor() {
        while(true) {
            {std::lock_guard guard(lock_);if(stop_)return;}
            {
                Process process;process.memory.cb=sizeof process.memory;
                GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&process.memory),sizeof process.memory);
                if(HANDLE snapshot=CreateToolhelp32SnapshotCompat()) {process.threads=countThreads(snapshot);CloseHandle(snapshot);}
                process.vram=video_memory::query();
                std::lock_guard guard(gpu_lock_);process_=process;
            }
            if(!nvidia_) {for(int n=0;n<10;++n) {Sleep(100);std::lock_guard guard(lock_);if(stop_)return;}continue;}
            const std::string out=command("nvidia-smi --query-gpu=utilization.gpu,memory.used,clocks.sm,temperature.gpu,power.draw --format=csv,noheader,nounits");
            if(out.empty()) {nvidia_=false;continue;} // No nvidia-smi: its columns stay empty.
            std::string line=out.substr(0,out.find('\n'));
            line.erase(std::remove(line.begin(),line.end(),' '),line.end());
            line.erase(std::remove(line.begin(),line.end(),'\r'),line.end());
            {std::lock_guard guard(gpu_lock_);gpu_=line;}
            for(int n=0;n<8;++n) {Sleep(100);std::lock_guard guard(lock_);if(stop_)return;}
        }
    }
};

inline Log& instance() {static Log log;return log;}
inline bool enabled() {return instance().on();}
inline void event(const std::string& text) {instance().event(text);}
}

#include <tlhelp32.h>
inline HANDLE debug_log::Log::CreateToolhelp32SnapshotCompat() {return CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD,0);}
inline DWORD debug_log::Log::countThreads(HANDLE snapshot) {
    THREADENTRY32 entry{sizeof entry};DWORD count=0,pid=GetCurrentProcessId();
    if(Thread32First(snapshot,&entry))do if(entry.th32OwnerProcessID==pid)++count;while(Thread32Next(snapshot,&entry));
    return count;
}
#endif
