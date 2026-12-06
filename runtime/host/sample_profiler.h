// A sampling profiler for the runner's own thread (diagnostic, BT2_SAMPLE_PROFILE=<path>): a helper
// thread stops the sampled thread about a thousand times per second, notes where it is executing
// and lets it go on. At the end it writes one line per place: the module's file name, the offset in
// it, the number of samples and, for a place in another module, the program's code that called it. `tools/perf/profile_report.py` turns the offsets into function
// names with the linker's map file. Callers inside the program are not noted.
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#include <psapi.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <chrono>
#include <cstdlib>
#include <cstdint>
#include <fstream>
#include <map>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

class SampleProfiler {
public:
    // Samples the calling thread from now until destruction.
    explicit SampleProfiler(std::string path):path_(std::move(path)) {
        DuplicateHandle(GetCurrentProcess(),GetCurrentThread(),GetCurrentProcess(),&target_,THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION,FALSE,0);
        const auto* image=reinterpret_cast<const std::uint8_t*>(GetModuleHandleA(nullptr));
        const auto* nt=reinterpret_cast<const IMAGE_NT_HEADERS*>(image+reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
        program_begin_=reinterpret_cast<std::uint64_t>(image);program_end_=program_begin_+nt->OptionalHeader.SizeOfImage;
        samples_.reserve(capacity); // Filled without allocating: the sampled thread may hold the heap's lock while it is stopped.
        {
            HMODULE list[512];DWORD bytes=0;
            if(EnumProcessModules(GetCurrentProcess(),list,sizeof list,&bytes))
                for(DWORD n=0;n<bytes/sizeof(HMODULE) && n<512;++n) {
                    MODULEINFO info{};char full[MAX_PATH];
                    if(!GetModuleInformation(GetCurrentProcess(),list[n],&info,sizeof info))continue;
                    const std::string file(full,GetModuleFileNameA(list[n],full,MAX_PATH));
                    const auto begin=reinterpret_cast<std::uint64_t>(info.lpBaseOfDll);
                    modules_.push_back({begin,begin+info.SizeOfImage,file.substr(file.find_last_of("\\/")+1)});
                }
        }
        sampler_=std::thread([this]{run();});
    }
    // Where the thread was over the last `ms` milliseconds (about one sample each): the busiest places as "module+0xOFFSET n" (for a place
    // outside the program, its caller in it after "<-"), most samples first; for the debug log's stutters (host/debug_log.h).
    // tools/perf/name_stutters.py names the program's offsets with the linker's map file.
    std::string recentPlaces(unsigned ms,unsigned top=8) {
        std::vector<Sample> recent;
        {
            std::lock_guard guard(recent_lock_);
            const std::uint64_t count=std::min<std::uint64_t>(recent_count_,std::min<std::uint64_t>(ms,recent_.size()));
            for(std::uint64_t n=0;n<count;++n)recent.push_back(recent_[(recent_count_-1-n)%recent_.size()]);
        }
        std::map<std::string,unsigned> places;
        for(const auto& sample:recent) {
            const auto name=[this](std::uint64_t at)->std::string {
                if(!at)return {};
                if(at>=program_begin_ && at<program_end_) {char text[32];std::snprintf(text,sizeof text,"+0x%llx",static_cast<unsigned long long>(at-program_begin_));return text;}
                // The modules as listed when the profiler started (no call into the loader here: its lock can be held by a thread the
                // sampler has stopped).
                for(const auto& m:modules_)if(at>=m.begin && at<m.end)return "["+m.name+"]";
                return "?";
            };
            std::string place=name(sample.at);
            if(sample.caller)place+=" <- "+name(sample.caller);
            ++places[place];
        }
        std::vector<std::pair<unsigned,std::string>> order;
        for(const auto& [place,count]:places)order.push_back({count,place});
        std::sort(order.rbegin(),order.rend());
        std::string text;
        for(std::size_t n=0;n<order.size() && n<top;++n)text+=(text.empty()?"":", ")+order[n].second+" "+std::to_string(order[n].first);
        return text;
    }
    SampleProfiler(const SampleProfiler&)=delete;
    SampleProfiler& operator=(const SampleProfiler&)=delete;
    ~SampleProfiler() {
        stop_=true;sampler_.join();CloseHandle(target_);
        write(window_seconds_>0?path_+".w"+std::to_string(window_index_)+".txt":path_);
    }

private:
    // One line per place: module file name, offset in it, samples, and for a place outside the program the offset of the program's code
    // that called into it (0 when none was found).
    void write(const std::string& file) {
        // One line per place: module file name, offset in it, samples, and for a place outside the
        // program the offset of the program's code that called into it (0 when none was found).
        std::map<std::tuple<std::string,std::uint64_t,std::uint64_t>,unsigned> places;
        for(const auto& sample:samples_) {
            HMODULE module=nullptr;
            if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,reinterpret_cast<LPCSTR>(sample.at),&module) && module) {
                char full[MAX_PATH];const auto length=GetModuleFileNameA(module,full,MAX_PATH);
                const std::string file(full,length);const auto slash=file.find_last_of("\\/");
                const bool own=sample.at>=program_begin_ && sample.at<program_end_;
                // Outside the program only the module and the caller matter, not the exact place.
                ++places[{slash==std::string::npos?file:file.substr(slash+1),own?sample.at-program_begin_:0,own || !sample.caller?0:sample.caller-program_begin_}];
            } else ++places[{"?",sample.at,0}];
        }
        std::ofstream out(file);
        out<<"samples "<<samples_.size()<<"\n";
        for(const auto& [place,count]:places)out<<std::get<0>(place)<<' '<<std::hex<<std::get<1>(place)<<std::dec<<' '<<count<<' '<<std::hex<<std::get<2>(place)<<std::dec<<"\n";
    }
    struct Sample {std::uint64_t at,caller;};
    static constexpr std::size_t capacity=4'000'000;
    void run() {
        timeBeginPeriod(1); // Millisecond sleeps: about a thousand samples per second.
        // BT2_SAMPLE_INTERVAL_US below 1000: a shorter interval, waited for by spinning (one core busy).
        const char* interval_text=std::getenv("BT2_SAMPLE_INTERVAL_US");
        const long long interval_us=interval_text?std::atoll(interval_text):1000;
        LARGE_INTEGER frequency;QueryPerformanceFrequency(&frequency);
        const char* window_text=std::getenv("BT2_SAMPLE_WINDOW_S"); // A file per window of that many seconds (the first is .w0.txt), to see one stretch of a long run.
        window_seconds_=window_text?std::atoi(window_text):0;
        auto window_start=std::chrono::steady_clock::now();
        while(!stop_ && samples_.size()<capacity) {
            if(window_seconds_>0 && std::chrono::steady_clock::now()-window_start>=std::chrono::seconds(window_seconds_)) {
                write(path_+".w"+std::to_string(window_index_++)+".txt");samples_.clear();window_start=std::chrono::steady_clock::now();
            }
            if(interval_us>=1000)Sleep(DWORD(interval_us/1000));
            else {
                LARGE_INTEGER begin,now;QueryPerformanceCounter(&begin);
                do {YieldProcessor();QueryPerformanceCounter(&now);} while((now.QuadPart-begin.QuadPart)*1000000/frequency.QuadPart<interval_us);
            }
            if(SuspendThread(target_)==DWORD(-1))continue;
            CONTEXT context{};context.ContextFlags=CONTEXT_CONTROL|CONTEXT_INTEGER;
            Sample taken{};bool took=false;
            if(GetThreadContext(target_,&context)) {
                Sample sample{context.Rip,0};
                // Outside the program: the first return address into it, found by looking through the top of the stack. Nothing here may take a
                // lock the stopped thread could hold: RtlLookupFunctionEntry and RtlVirtualUnwind take the loader's and the function tables', and the
                // game, stopped while it loaded a library (the window's text services), never moved again (the user's start of 2026-12-06).
                if(!(context.Rip>=program_begin_ && context.Rip<program_end_)) {
                    const auto* stack=reinterpret_cast<const DWORD64*>(context.Rsp);
                    if(context.Rsp && !(context.Rsp&7) && !IsBadReadPtr(stack,256*8))
                        for(unsigned n=0;n<256;++n)
                            if(stack[n]>=program_begin_ && stack[n]<program_end_) {sample.caller=stack[n];break;}
                }
                samples_.push_back(sample);
                taken=sample;took=true;
            }
            ResumeThread(target_);
            // Into the recent ring only once the thread runs again: it may hold the ring's lock (recentPlaces, called by the debug log on
            // that thread), and taking the lock while it stood still hung the game (the user's session of 2026-12-05, after an autosave).
            if(took) {std::lock_guard guard(recent_lock_);recent_[recent_count_++%recent_.size()]=taken;}
        }
        timeEndPeriod(1);
    }
    int window_seconds_=0;unsigned window_index_=0;
    std::string path_;HANDLE target_=nullptr;
    std::uint64_t program_begin_=0,program_end_=0;
    std::vector<Sample> samples_;
    struct Module {std::uint64_t begin,end;std::string name;};std::vector<Module> modules_; // recentPlaces.
    std::mutex recent_lock_;std::array<Sample,4096> recent_{};std::uint64_t recent_count_=0; // recentPlaces.
    std::atomic<bool> stop_{false};std::thread sampler_;
};
#endif
