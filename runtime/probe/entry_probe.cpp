#ifdef BT2_GPU_GS
#include "gs/gpu/gpu_gs_mirror.h"
#include "gs/gpu/in_between_frames.h"
#endif
#ifdef _WIN32
#include "host/resolution_memory.h"
#include "host/viewer_window.h"
#endif
#include "gs/textures/gs_texture_names.h"
#include "probe_state.h"
#include "game_starter.h"
#include "online_session.h"
#include "quick_start.h"
#include "host/live_flags.h"
#include "host/video_memory.h"
#include "host/debug_log.h"
#include "autosave.h"
#include "pause_settings.h"
#include "host/audio_device.h"
#include "host/early_picture.h"
#include "host/frame_pacer.h"
#include "host/host_input.h"
#include "host/input_mapping.h"
#include "host/loading_skip.h"
#include "host/player_session.h"
#include "host/power_throttling.h"
#include "host/sample_profiler.h"
#include "host/wav_writer.h"
#include "vu/vu1_program.h"
#include "ee/ee_runtime.h"
#include "ee/game_patches.h"
#include "ee/guest_image.h"
#include "ee/struggle_buttons.h"
#include "ee/mod_costumes.h"
#include "ee/reserve_slots.h"
#include "probe/crash_report.h"
#include "ee/native_functions.h"
#include "ee/online_view.h"
#include "ee/online_menus.h"
#include "ee/online_lock_on.h"
#include "ee/ps2_runtime_macros.h"
#include "ee/state_hash.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <functional>
#include <tuple>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#if defined(_WIN32) && defined(_DEBUG)
#include <crtdbg.h>
#endif

// Entry probe: runs the generated BT2 entry on a prepared guest image with the startup evidence (every
// input; tools/ps2recomp/run_startup_probe.py passes them), classifies the checked boundary where it
// stops, validates the reached state and writes the private report. Stages live in probe_inputs.cpp,
// startup_bindings.cpp, checkpoint_checks.cpp and probe_reports.cpp.

// 60 fps battles (gs/gpu/in_between_frames.h): the picture shown in the field between two fight flips,
// and the fight's 30 fps waits counted per frame (a frame that waited is a fight frame).
// The picture ring of the autosave (probe/autosave.h) and of the pause (the scene behind its box): the last scanouts are kept (GpuGsBackend::holdPicture).
std::atomic<unsigned> latest_flip{0};std::atomic<bool> autosave_frozen{false};
namespace sixty_fps {
std::function<void()> field_picture; // Called at each field's end before its deadline is waited for.
unsigned main_flip = 0; // The last flip whose own picture was handed to the window (its in-between picture goes a field later).
// The in-between picture shown from its own thread the moment it is drawn (on_picture), a field after its flip's picture:
// the game's thread is busy with the next field's work then and handed it over 7 ms late. `direct`: that way is on;
// `shown_main_flip`: the flip whose own picture went out last; `job_flip`: the flip each recent job belongs to;
// `keeping_up`: the in-between pictures keep up (InBetweenFrames::keepsUp); `direct_shown`: one went out since the
// game's thread last looked.
std::atomic<bool> direct{false}, keeping_up{true}, direct_shown{false};
std::atomic<unsigned> direct_pictures{0}; // In-between pictures shown from their own thread, for the frame rate display.
std::atomic<unsigned> shown_main_flip{0};
std::array<std::atomic<unsigned>, 16> job_flip{};
// How long after its flip each recent in-between picture was ready: it is drawn from the next frame's commands, which the
// game sends during the field after the flip, so the flip's own picture waits until its partner can follow a field later.
std::chrono::steady_clock::time_point main_flipped{};
std::array<std::chrono::steady_clock::duration, 120> partner_ready{};
std::size_t partner_count = 0, partner_next = 0;
inline void notePartnerReady(std::chrono::steady_clock::time_point ready_at) {
    // A partner that was ready later than about three fields after its flip (a loading, a stall) says nothing about the usual: kept as three
    // fields. Unlimited, one slow picture raised the wait, which slowed the game that sends the partner's commands, which made the next
    // partner later still: the game ran at 2 fps from then on (the debug log of 2026-12-04, 21:13: the spin loop after waitToShow).
    constexpr auto most = std::chrono::milliseconds(50);
    partner_ready[partner_next++ % partner_ready.size()] = std::min<std::chrono::steady_clock::duration>(ready_at - main_flipped, most);
    partner_count = std::min(partner_count + 1, partner_ready.size());
}
// When 99% of recent in-between pictures were ready after their flip, plus a millisecond (zero before any).
inline std::chrono::steady_clock::duration partnerReadyAfterFlip() {
    if (!partner_count) return std::chrono::steady_clock::duration::zero();
    auto recent = partner_ready;
    std::sort(recent.begin(), recent.begin() + partner_count);
    // At most two fields and a bit: the flip's picture waits at most so long for its partner, whatever was measured.
    return std::min<std::chrono::steady_clock::duration>(recent[std::min(partner_count - 1, partner_count * 99 / 100)] + std::chrono::milliseconds(1), std::chrono::milliseconds(36));
}
unsigned fight_waits = 0;
bool counting = false;
}

// "Low input lag" (BT2_LOW_INPUT_LAG=1, the setting; host/early_picture.h): the picture after a flip goes out at the end
// of the flip's field instead of at the next flip.
namespace low_lag {
std::function<void()> field_picture; // Called at each field's end, after sixty_fps::field_picture, before the deadline.
EarlyPicture early;
std::chrono::steady_clock::time_point shown_at{}; // When the last early picture was handed to the window.
}

int main(int argc, char** argv) {
#if defined(_WIN32) && defined(_DEBUG)
    // Automated runs: the debug library's assertions and heap reports go to the error output, not a dialog.
    for (const int kind : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {_CrtSetReportMode(kind, _CRTDBG_MODE_FILE);_CrtSetReportFile(kind, _CRTDBG_FILE_STDERR);}
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    crash_report::install(); // A crash names its place in the log (probe/crash_report.h).
    stopPowerThrottling();
    try {
        prepareOnlineSession(); // BT2_NET: before anything reads the switches a session sets.
        if (argc != probe_argument_count) throw std::runtime_error("Usage: bt2-entry-probe STOP_REPORT DISC_IMAGE");
        // The game's memory at its start, made from the player's disc image (ee/guest_image.h).
        const std::vector<std::uint8_t> image = guestImage(gameExecutableFromDisc(argv[2]));
        // The HD texture pack is made for the retail disc. The modified (DX) disc changes the fighters' textures, which the pack does not
        // fit: with that disc the pack is used for everything else (the screens, the text, the stages, the pictures of the fighters in menus).
        live_flags::modified_disc = discIsModified();
        if (live_flags::modified_disc) {
            _putenv("BT2_HD_LEAVE_OUT=Characters/Body");
            std::cerr << "HD textures with the modified (DX) disc: the fighters' bodies are left out" << std::endl;
        }
        EeRuntime runtime;
        runtime.ee_sound_dispatch_probe = std::getenv("BT2_EE_SOUND_DISPATCH_PROBE") != nullptr;
        runtime.ee_queued_sound_rpc = !runtime.ee_sound_dispatch_probe;
        // Frame budget: stop after this many display flips (default 1000, none in viewer mode;
        // BT2_FRAME_LIMIT overrides, 0 disables).
        const bool viewer_mode = std::getenv("BT2_VIEWER") != nullptr;
        runtime.frame_limit = viewer_mode ? 0 : 1000;
        if (const char* limit = std::getenv("BT2_FRAME_LIMIT")) runtime.frame_limit = static_cast<unsigned>(std::stoul(limit));
        if (const char* watch = std::getenv("BT2_EE_WATCH_FLOAT")) {
            runtime.float_watch_address = static_cast<std::uint32_t>(std::stoul(watch, nullptr, 16));
            runtime.float_watch_limit = std::strchr(watch, ':') ? std::stof(std::strchr(watch, ':') + 1) : 1e9f;
        }
        // BT2_STALL_FIELDS: fields without a display flip before the run stops (default 3600).
        if (const char* limit = std::getenv("BT2_STALL_FIELDS")) runtime.flipless_field_limit = static_cast<unsigned>(std::stoul(limit));
        // BT2_STATE_HASH=<path>: a hash of the guest memories at the end of every field; with
        // BT2_STATE_HASH_PAGES=<field> also each 4 KB page's hash at that field (compare_state_hash.py).
        std::unique_ptr<StateHashLog> state_hash;
        if (const char* path = std::getenv("BT2_STATE_HASH")) {
            const char* pages = std::getenv("BT2_STATE_HASH_PAGES");
            state_hash = std::make_unique<StateHashLog>(path, pages ? static_cast<unsigned>(std::stoul(pages)) : 0u);
            runtime.on_field_end = [&runtime, &state_hash] {
                const StateHashLog::Region regions[] = {{"ee", runtime.memory()}, {"sp", runtime.scratchpad()},
                    {"vu0", runtime.vu0_memory_}, {"vu1data", runtime.vif1.vu.data}, {"vu1code", runtime.vif1.vu.program}};
                state_hash->field(static_cast<unsigned>(runtime.vblank_deliveries + 1), static_cast<unsigned>(runtime.gs_display_flips), regions);
            };
        }
        // BT2_FIELD_LOG=<path>: one line per field (where loading time goes): the field, flips, the disc's
        // sector reads, file and CRI stream requests, the load-wait idle points so far, the peak of the
        // field's mixed audio (0: silent), and the IPU's decoded macroblocks so far (the films).
        static std::ofstream field_log;
        static int field_audio_peak = -1;
        if (const char* path = std::getenv("BT2_FIELD_LOG")) {
            field_log.open(path);
            if (!field_log) throw std::runtime_error(std::string("Cannot write the field log ") + path);
            field_log << "field,microseconds,calls,flips,sector_reads,file_requests,stream_transfers,load_idles,audio_peak,ipu_macroblocks\n";
            auto previous = std::move(runtime.on_field_end);
            runtime.on_field_end = [&runtime, previous] {
                if (previous) previous();
                // The field's time on the game's thread (with the pacer's wait, when there is one).
                static auto last = std::chrono::steady_clock::now();
                const auto now = std::chrono::steady_clock::now();
                const auto microseconds = std::chrono::duration_cast<std::chrono::microseconds>(now - last).count();last = now;
                field_log << runtime.vblank_deliveries + 1 << ',' << microseconds << ',' << runtime.guest_calls << ',' << runtime.gs_display_flips << ',' << runtime.ncmd_read_calls << ','
                    << runtime.fileio_calls << ',' << runtime.cri_stream_transfers << ','
                    << runtime.load_poll_idles + runtime.file_load_idles + runtime.asset_poll_idles << ',' << field_audio_peak << ',' << runtime.ipu.macroblocks << '\n';
                field_audio_peak = -1;
            };
        }
        // BT2_NO_INTERIOR_ENTRIES: dispatch knows function starts only (compare with the default).
        if (std::getenv("BT2_NO_INTERIOR_ENTRIES")) runtime.interior_entries_disabled = true;
        // BT2_AUDIO_WAV=<path>: the mixed audio of the run as a 48 kHz stereo WAV file.
        std::unique_ptr<WavWriter> wav;
        if (const char* path = std::getenv("BT2_AUDIO_WAV")) {
            wav = std::make_unique<WavWriter>(path, AudioMixer::rate, 2);
        }
        // BT2_AUDIO_DEVICE: play the mixed audio on the default audio device.
        // Pacing: with the viewer or the audio device the run is held at the game's field rate by the
        // clock (host/frame_pacer.h). Each field waits once for its deadline, when its picture is shown
        // or at its end. With the device, the period follows the device's queue (kept near 50 ms).
        struct Speaker {
            std::unique_ptr<AudioDevice> device;
            ~Speaker() {
                if (device) std::cerr << std::dec << "Audio device: " << device->fields << " fields played, ran dry before " << device->dry
                    << ", waited " << device->waits << " times for the device." << std::endl;
            }
        };
        static Speaker speaker; // Static, so the summary is also printed when the viewer's closing ends the run.
        static std::unique_ptr<FramePacer> pacer;
        static bool quick_title = false; // BT2_QUICK_TITLE: the startup still in fast forward.
        // Without a playback device (none set as default, disabled or unplugged) the run goes on in
        // silence, paced by the clock alone as with the viewer; the log names the reason.
        if (std::getenv("BT2_AUDIO_DEVICE")) {
            try {
                speaker.device = std::make_unique<AudioDevice>(AudioMixer::rate, 2, AudioMixer::rate / 4);
                speaker.device->fillTo(AudioMixer::rate / 20); // The queue starts at its target level.
            } catch (const std::exception& error) {
                speaker.device.reset();
                std::cerr << "Sound off: " << error.what() << ". The game runs without sound." << std::endl;
            }
        }
        // BT2_MASTER_VOLUME=<percent> (tool runs): the mix's volume, as the setting (0: the device paces the run in silence).
        if (const char* volume = std::getenv("BT2_MASTER_VOLUME")) runtime.audio_mixer.master_percent = static_cast<unsigned>(std::stoul(volume));
        if (viewer_mode || speaker.device) pacer = std::make_unique<FramePacer>();
        // BT2_FAST_FORWARD: the whole run in fast forward, as when its key is held (to measure it).
        if (pacer && std::getenv("BT2_FAST_FORWARD")) pacer->free_run = true;
        // BT2_FAST_LOADING=1 (the setting "Fast loading"): silent loading waits run free (host/loading_skip.h).
        static struct FastLoading {
            bool on = false;LoadingSkip skip;
            ~FastLoading() {if (on) std::cerr << std::dec << "Fast loading: " << skip.fields << " fields run free." << std::endl;}
        } fast_loading;
        fast_loading.on = pacer && std::getenv("BT2_FAST_LOADING") && std::string_view(std::getenv("BT2_FAST_LOADING")) == "1";
        if (wav || pacer || field_log.is_open())
            runtime.on_audio_field = [&wav, &runtime](std::span<const std::int16_t> pcm) {
                if (field_log.is_open() || fast_loading.on) {
                    int peak = 0;for (const auto sample : pcm) peak = std::max(peak, std::abs(int(sample)));
                    field_audio_peak = std::max(field_audio_peak, peak);
                    // This field's wait too: it loaded in silence.
                    if (fast_loading.on)
                        pacer->loading_run = fast_loading.skip.update({std::uint64_t(runtime.ncmd_read_calls) + runtime.fileio_calls + runtime.load_poll_idles
                            + runtime.file_load_idles + runtime.asset_poll_idles, peak == 0, runtime.padButtonsHeld()});
                }
                if (wav) wav->write(pcm);
                if (pacer) {
                    if (quick_title && runtime.padButtonsHeld()) quick_title = pacer->free_run = false; // The player takes over.
                    if (sixty_fps::field_picture) sixty_fps::field_picture(); // An in-between picture, at this field's deadline.
                    if (low_lag::field_picture) low_lag::field_picture(); // The next picture, when this field flipped.
                    pacer->wait(); // The field that ends here (with low input lag also a field that flipped).
                    // A queue above its target means the fields come faster than the device plays them: lengthen the period a little.
                    const double excess = speaker.device ? (double(speaker.device->queuedFrames()) - AudioMixer::rate / 20) / AudioMixer::rate : 0;
                    pacer->fieldStarted(1.0 + excess * 0.1);
                }
                // Fast forward is silent; when it ends the device's queue, run empty meanwhile, is filled
                // to its target with silence at once instead of running dry for seconds.
                static bool was_fast = false;
                const bool fast = pacer && pacer->freeRun();
                if (speaker.device && !fast) {
                    try {
                        if (was_fast) speaker.device->fillTo(AudioMixer::rate / 20);
                        speaker.device->write(pcm);
                    } catch (const std::exception& error) { // The device went away during the run: on in silence.
                        std::cerr << "Sound off: " << error.what() << " after " << speaker.device->fields << " fields. The game runs on without sound." << std::endl;
                        speaker.device.reset();
                    }
                }
                was_fast = fast;
            };
        // BT2_SOUND_LOG=<folder>: the sound effects requests as text (requests.txt: field, kind, function,
        // command words) and each loaded bank's two blocks as files. Local evidence, not committed.
        std::ofstream sound_log;
        if (const char* folder = std::getenv("BT2_SOUND_LOG")) {
            const std::string base = folder;
            sound_log.open(base + "/requests.txt");
            if (!sound_log) throw std::runtime_error("Cannot write the sound log in " + base);
            runtime.on_sound_evidence = [&runtime, &sound_log, base](std::string_view kind, std::uint32_t number, std::span<const std::uint8_t> data) {
                static unsigned banks = 0;
                if (kind == "bank-head" || kind == "bank-body" || kind == "samples") {
                    if (kind == "samples") ++banks; // The sample transfer precedes its bank load.
                    std::ofstream(base + "/bank-" + std::to_string(banks) + (kind == "bank-head" ? "-head.bin" : kind == "samples" ? "-samples.bin" : "-body.bin"), std::ios::binary)
                        .write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
                    sound_log << runtime.vblank_deliveries << ' ' << kind << ' ' << std::hex << number << ' ' << data.size() << std::dec << '\n';
                    return;
                }
                sound_log << runtime.vblank_deliveries << ' ' << kind << ' ' << std::hex << number;
                for (std::size_t n = 0; n + 4 <= data.size(); n += 4) { std::uint32_t word; std::memcpy(&word, data.data() + n, 4); sound_log << ' ' << word; }
                sound_log << std::dec << '\n';
            };
        }
        // BT2_VU1_CENSUS=<existing folder>: every distinct VU1 microprogram the run starts (the pairs
        // reachable from each start address), one file per program named by its key: the start address,
        // the pair count and the pairs as address, lower word, upper word. Local evidence, not committed.
        struct Vu1Census {
            struct Cost {std::uint64_t runs=0,pairs=0,nanoseconds=0;};
            std::string folder;std::map<std::uint64_t,std::size_t> programs;unsigned entries=0,indirect=0;
            std::array<std::uint64_t,Vu1::program_mask+1> key_at{};std::map<std::uint64_t,Cost> cost;
            ~Vu1Census() {
                if(folder.empty())return;
                std::size_t pairs=0;for(const auto& [key,count]:programs)pairs+=count;
                std::cerr<<std::dec<<"VU1 census: "<<entries<<" new entries, "<<programs.size()<<" distinct programs ("<<indirect<<" with register jumps), "<<pairs<<" pairs in all."<<std::endl;
                // What each program cost over the run: `key size runs pairs milliseconds`.
                std::ofstream out(folder+"/cost.txt");
                for(const auto& [key,c]:cost)out<<std::hex<<std::setw(16)<<std::setfill('0')<<key<<std::dec<<' '<<programs[key]<<' '<<c.runs<<' '<<c.pairs<<' '<<c.nanoseconds/1'000'000<<'\n';
            }
        };
        static Vu1Census census;
        if (const char* folder = std::getenv("BT2_VU1_CENSUS")) {
            census.folder = folder;
            runtime.vif1.vu.on_entry = [&runtime](std::uint32_t start) {
                const auto program = Vu1Program::reachable(runtime.vif1.vu.program, start);
                ++census.entries;census.key_at[start & Vu1::program_mask] = program.key;
                if (!census.programs.emplace(program.key, program.pairs.size()).second) return;
                if (program.indirect) ++census.indirect;
                char name[32];std::snprintf(name, sizeof name, "/%016llx.vu1", static_cast<unsigned long long>(program.key));
                std::ofstream out(census.folder + name, std::ios::binary);
                const std::uint32_t head[2] = {program.start, static_cast<std::uint32_t>(program.pairs.size())};
                out.write(reinterpret_cast<const char*>(head), 8);
                out.write(reinterpret_cast<const char*>(program.pairs.data()), std::streamsize(program.pairs.size() * sizeof(Vu1Program::Pair)));
                if (!out) throw std::runtime_error("Cannot write the VU1 census in " + census.folder);
            };
            runtime.vif1.vu.on_ran = [](std::uint32_t start, std::uint64_t pairs, std::uint64_t nanoseconds) {
                auto& c = census.cost[census.key_at[start]];++c.runs;c.pairs += pairs;c.nanoseconds += nanoseconds;
            };
        }
        // BT2_FIELD_CALLS=<file>:<field>: how often each function and call site was called in that field (the
        // functions behind a field's work), written when the field ends: target, calls, the busiest caller.
        if (const char* spec = std::getenv("BT2_FIELD_CALLS")) {
            const std::string text = spec;const auto colon = text.rfind(':');
            if (colon == std::string::npos) throw std::runtime_error("BT2_FIELD_CALLS needs <file>:<field>");
            static const std::string path = text.substr(0, colon);
            static const unsigned field = static_cast<unsigned>(std::stoul(text.substr(colon + 1)));
            static std::map<std::uint32_t, std::map<std::uint32_t, unsigned>> calls; // target -> caller -> calls
            runtime.on_guest_call = [&runtime](const R5900Context&, std::uint32_t source, std::uint32_t target) {
                if (runtime.vblank_deliveries + 1 == field) ++calls[target][source];
            };
            auto previous = std::move(runtime.on_field_end);
            runtime.on_field_end = [&runtime, previous] {
                if (previous) previous();
                if (runtime.vblank_deliveries + 1 != field) return;
                std::vector<std::tuple<unsigned, std::uint32_t, std::uint32_t, unsigned>> rows;
                for (const auto& [target, sources] : calls) {
                    unsigned total = 0, top = 0;std::uint32_t top_source = 0;
                    for (const auto& [source, count] : sources) {total += count;if (count > top) {top = count;top_source = source;}}
                    rows.emplace_back(total, target, top_source, top);
                }
                std::sort(rows.rbegin(), rows.rend());
                std::ofstream out(path);
                for (const auto& [total, target, source, top] : rows) out << std::hex << target << std::dec << ' ' << total << ' ' << std::hex << source << std::dec << ' ' << top << '\n';
            };
        }
        // BT2_EE_WATCH_WORD=<file>:<hex address>[,<hex address>...]: one line each time a word there is found changed at
        // a guest call: the flip, the call (source and target) it changed before, the old and new words in hex, and with
        // several addresses the address first. Finds which function wrote a scalar (the store watch below sees 128-bit
        // stores only). Not with BT2_EE_CALL_TRACE.
        static std::ofstream word_watch;
        if (const char* watch = std::getenv("BT2_EE_WATCH_WORD")) {
            const std::string text = watch;
            const auto colon = text.rfind(':');
            if (colon == std::string::npos || colon < 2) throw std::runtime_error("BT2_EE_WATCH_WORD needs <file>:<address>[,<address>...]");
            word_watch.open(text.substr(0, colon));
            if (!word_watch) throw std::runtime_error("Cannot write the word watch " + text.substr(0, colon));
            std::vector<std::uint32_t> addresses;
            for (std::size_t at = colon + 1; at < text.size();) {
                const auto end = std::min(text.find(',', at), text.size());
                addresses.push_back(static_cast<std::uint32_t>(std::stoul(text.substr(at, end - at), nullptr, 16)));
                at = end + 1;
            }
            if (addresses.empty()) throw std::runtime_error("BT2_EE_WATCH_WORD needs an address");
            runtime.on_guest_call = [&runtime, addresses, last = std::vector<std::optional<std::uint32_t>>(addresses.size())](const R5900Context&, std::uint32_t source, std::uint32_t target) mutable {
                for (std::size_t n = 0; n < addresses.size(); ++n) {
                    std::uint32_t now;std::memcpy(&now, runtime.memory().data() + addresses[n], 4);
                    if (last[n] && *last[n] != now) {
                        if (addresses.size() > 1) word_watch << std::hex << addresses[n] << ' ';
                        word_watch << std::dec << runtime.gs_display_flips << std::hex << " before " << source << "->" << target << ' ' << *last[n] << ' ' << now << std::endl;
                    }
                    last[n] = now;
                }
            };
        }
        // BT2_EE_CALL_TRACE=<file>:<from flip>:<hex address>[,<hex address>...]: one line per call of those
        // functions from that display flip on: the flip, the calling address, the target, a0 to a3,
        // f12, f13 and f0 (the previous call's result), v0 (the previous call's integer result, if nothing changed it since),
        // and the four floats at each of a0 to a2 that points into RAM. Local evidence, not committed.
        static std::ofstream call_trace;
        if (const char* trace = std::getenv("BT2_EE_CALL_TRACE")) {
            const std::string text = trace;
            const auto list = text.rfind(':'), from = text.rfind(':', list - 1);
            if (list == std::string::npos || from == std::string::npos) throw std::runtime_error("BT2_EE_CALL_TRACE needs <file>:<from flip>:<addresses>");
            call_trace.open(text.substr(0, from));
            if (!call_trace) throw std::runtime_error("Cannot write the call trace " + text.substr(0, from));
            const unsigned first = static_cast<unsigned>(std::stoul(text.substr(from + 1, list - from - 1)));
            // "a0=<hex>" in place of the addresses: every call whose a0 holds that value (a structure's users).
            std::vector<std::uint32_t> targets;std::optional<std::uint32_t> a0_filter;
            if (text.compare(list + 1, 3, "a0=") == 0) a0_filter = static_cast<std::uint32_t>(std::stoul(text.substr(list + 4), nullptr, 16));
            else for (std::size_t at = list + 1; at < text.size();) {
                const auto end = std::min(text.find(',', at), text.size());
                targets.push_back(static_cast<std::uint32_t>(std::stoul(text.substr(at, end - at), nullptr, 16)));at = end + 1;
            }
            runtime.on_guest_call = [&runtime, targets, a0_filter, first](const R5900Context& context, std::uint32_t source, std::uint32_t target) {
                if (runtime.gs_display_flips < first) return;
                if (a0_filter ? context.r[4].low != *a0_filter : std::find(targets.begin(), targets.end(), target) == targets.end()) return;
                call_trace << std::dec << runtime.gs_display_flips << std::hex << ' ' << source << ' ' << target;
                for (unsigned reg = 4; reg < 8; ++reg) call_trace << ' ' << context.r[reg].low;
                call_trace << std::dec << ' ' << context.f[12] << ' ' << context.f[13] << ' ' << context.f[0] << std::hex << " v0 " << context.r[2].low << std::dec;
                for (unsigned reg = 4; reg < 7; ++reg) {
                    const std::uint32_t address = context.r[reg].low;
                    if (address < 0x80000 || address > runtime.memory().size() - 16) continue;
                    float values[4];std::memcpy(values, runtime.memory().data() + address, 16);
                    call_trace << " | a" << reg - 4 << ':';
                    for (const float value : values) call_trace << ' ' << value;
                }
                call_trace << '\n';
            };
        }
        // BT2_EE_CALL_SUMS=<file>:<hex call address>[,...]:<hex word>[:<start>-<end>...]: the field, flips, a word and
        // checksums at every call from that address, as the PCSX2 comparison's logging sites write them (call_sums.cpp).
        if (const char* sums = std::getenv("BT2_EE_CALL_SUMS")) installCallSums(runtime, sums);
        // BT2_EE_CALL_RAM=<file>:<hex call address>:<n>: EE RAM before the n-th call from that address (call_ram.cpp).
        if (const char* ram = std::getenv("BT2_EE_CALL_RAM")) installCallRam(runtime, ram);
        // BT2_EE_CALL_SET=%<hex function>:<n>:<reg>=<value>,...[;...]: a comparison session's --set (call_set.cpp).
        if (const char* set = std::getenv("BT2_EE_CALL_SET")) installCallSet(runtime, set);
        // BT2_RPC_LOG=<file>: every SIF RPC request and synchronous reply with its buffer's checksum (rpc_log.cpp).
        if (const char* rpc = std::getenv("BT2_RPC_LOG")) installRpcLog(runtime, rpc);
        // BT2_EE_WATCH_QUADWORD=<file>:<from flip>:<hex address>: one line per 128-bit store to that EE
        // address from that display flip on: the flip, main's program counter and return address, the
        // last call (source and target) and the four floats stored. Local evidence, not committed.
        static std::ofstream store_trace;
        if (const char* watch = std::getenv("BT2_EE_WATCH_QUADWORD")) {
            const std::string text = watch;
            const auto address = text.rfind(':'), from = text.rfind(':', address - 1);
            if (address == std::string::npos || from == std::string::npos) throw std::runtime_error("BT2_EE_WATCH_QUADWORD needs <file>:<from flip>:<address>");
            ps2GuestRamChecked = true; // RAM stores through the runtime, which watches them.
            store_trace.open(text.substr(0, from));
            if (!store_trace) throw std::runtime_error("Cannot write the store trace " + text.substr(0, from));
            const unsigned first = static_cast<unsigned>(std::stoul(text.substr(from + 1, address - from - 1)));
            runtime.quadword_watch_address = static_cast<std::uint32_t>(std::stoul(text.substr(address + 1), nullptr, 16));
            runtime.on_watched_quadword = [&runtime, first](const ProbeGpr& value) {
                if (runtime.gs_display_flips < first) return;
                float lanes[4];std::memcpy(lanes, &value, 16);
                const auto* context = runtime.mainContext();
                store_trace << std::dec << runtime.gs_display_flips << std::hex << " pc " << (context ? context->pc : 0) << " ra " << (context ? context->r[31].low : 0)
                            << " call " << runtime.lastCallSource() << "->" << runtime.lastCallTarget() << std::dec;
                for (const float lane : lanes) store_trace << ' ' << lane;
                store_trace << '\n';
            };
        }
        // BT2_CARD_FOLDER=<folder>: a memory card folder in slot 1 (the player's run takes it from the settings later).
        {
            // The folder may have a name outside the system's code page: read it as wide characters.
            wchar_t card[1024];
            const DWORD length = GetEnvironmentVariableW(L"BT2_CARD_FOLDER", card, DWORD(std::size(card)));
            if (length && length < std::size(card)) runtime.memory_card_folder = std::filesystem::path(card);
            // Named in the run's log: the card the game loads from and saves to (in a player's run, the launcher's).
            if (!runtime.memory_card_folder.empty())
                std::cerr << "Memory card in slot 1: " << reinterpret_cast<const char*>(runtime.memory_card_folder.u8string().c_str()) << std::endl;
        }
        // BT2_VU1_INTERPRET: run every VU1 microprogram in the interpreter, also where the build has a native translation.
        if (std::getenv("BT2_VU1_INTERPRET")) runtime.vif1.vu.use_native = false;
        // BT2_VU1_NO_HAND_WRITTEN: leave the hand-written VU1 programs out (translations and the interpreter only).
        if (std::getenv("BT2_VU1_NO_HAND_WRITTEN")) runtime.vif1.vu.use_hand_written = false;
        // BT2_VU1_VERIFY: run every start that has a native program in the interpreter as well and stop at the first difference.
        if (std::getenv("BT2_VU1_VERIFY")) runtime.vif1.vu.verify_native = true;
        // BT2_VU1_KICK_HASH: hash every packet VU1 sends (the report's vu1_kick_hash; the gate's battle run).
        if (std::getenv("BT2_VU1_KICK_HASH")) runtime.vif1.vu.hash_kicks = true;
        // BT2_PROFILE_TOTALS: the frame profile's sums over the whole run, printed at exit (headless runs).
        if (std::getenv("BT2_PROFILE_TOTALS")) {
            frame_profile.enabled = true;
            static const struct Totals {
                ~Totals() {
                    std::cerr << "Profile totals: VIF1 without VU1 " << frame_profile.vif1 - frame_profile.vu1 << " s, VU1 without its GS packets "
                              << frame_profile.vu1 - frame_profile.vu1_gs << " s, GS packet handling " << frame_profile.gs
                              << " s (of VU1's packets " << frame_profile.vu1_gs << " s), the GS threads' work " << frame_profile.renderer
                              << " s, waited for them " << frame_profile.gs_wait << " s, GPU flush " << frame_profile.flush << " s" << std::endl;
                }
            } totals;
        }
        // BT2_EE_LOOP_LIMIT: loop iterations one thread may run within a field before the runaway guard stops it.
        if (const char* limit = std::getenv("BT2_EE_LOOP_LIMIT")) runtime.checkpoint_limit = static_cast<unsigned>(std::stoul(limit));
#ifdef _WIN32
        // Viewer mode: present the displayed framebuffer at each flip; keep the last frame visible after
        // the run stops until the window is closed. Closing the window during a run ends the process.
        const char* scale = std::getenv("BT2_VIEWER_SCALE");
        static ViewerWindow viewer(scale && std::string_view(scale) == "stretch" ? ViewerWindow::Scaling::Stretch : ViewerWindow::Scaling::Integer);
        {   // The widescreen patch draws 16:9; the window shows it so.
            const char* patches = std::getenv("BT2_GAME_PATCHES");
            for (const GamePatch* patch : parseGamePatches(patches ? patches : "")) if (patch->name == "widescreen") viewer.setWidescreen(true);
        }
        if (std::getenv("BT2_VIEWER_FULLSCREEN")) viewer.setLayout(2, true); // Tool runs: the player's fullscreen layout.
        struct ViewerHold {bool active;~ViewerHold(){if(active && viewer.opened())viewer.waitUntilClosed();}} viewer_hold{viewer_mode && !std::getenv("BT2_VIEWER_CLOSE")}; // BT2_VIEWER_CLOSE: the window closes with the run (automated runs with a window).
#ifndef BT2_GPU_GS
        if (viewer_mode) throw std::runtime_error("The viewer needs a probe built with -DBT2_GPU_GS=ON (the GPU renderer draws every picture)");
#endif
        // BT2_HOST_INPUT: the keyboard and a gamepad play the game while the viewer window has the focus
        // (default mapping, host/input_mapping.h); a pad script is then ignored.
        // BT2_PAD_RECORD=<path>: the buttons and sticks played, written as a pad script that replays the session.
        static std::unique_ptr<HostInput> host_input;
        static std::unique_ptr<PlayerSession> player;
        static std::ofstream pad_record;
        // BT2_DEBUG_LOG=<folder> (the setting "Debug log", and tool runs: tools/dx/lab.py --env): the run's figures, written to files (host/debug_log.h).
        if (const char* folder = std::getenv("BT2_DEBUG_LOG")) {
            debug_log::instance().start(folder);
            std::string settings_text;
            if (const char* file = std::getenv("BT2_PLAYER_SETTINGS")) {std::ifstream in(file);std::ostringstream text;text << in.rdbuf();settings_text = text.str();}
            debug_log::instance().system(settings_text);
        }
        if (std::getenv("BT2_HOST_INPUT")) {
            if (!viewer_mode) throw std::runtime_error("BT2_HOST_INPUT needs the viewer");
            host_input = std::make_unique<HostInput>();
            runtime.on_pad_input = [] {
                if (!viewer.focused()) return PadInput{};
                return mapInput(InputMapping{}, host_input->gamepad(), &HostInput::keyDown);
            };
            // BT2_PAD2_LIVE (tool runs): a controller in port 2 too. "gamepad": the same input as port 1, so both
            // sides do what the player does; "keyboard": the gamepad in port 1 and the keyboard in port 2.
            if (const char* live = std::getenv("BT2_PAD2_LIVE")) {
                const std::string_view source(live);
                if (source == "gamepad") runtime.on_pad2_input = runtime.on_pad_input;
                else if (source == "keyboard") {
                    runtime.on_pad_input = [] {
                        if (!viewer.focused()) return PadInput{};
                        return mapInput(InputMapping{}, host_input->gamepad(), [](std::uint8_t) { return false; });
                    };
                    runtime.on_pad2_input = [] {
                        if (!viewer.focused()) return PadInput{};
                        return mapInput(InputMapping{}, GamepadState{}, &HostInput::keyDown);
                    };
                } else throw std::runtime_error("BT2_PAD2_LIVE is gamepad or keyboard");
            }
            // BT2_PLAYER_SETTINGS=<settings file>: a player's run (host/player_session.h). Set by the game program only.
            if (const char* settings_path = std::getenv("BT2_PLAYER_SETTINGS")) {
                player = std::make_unique<PlayerSession>(settings_path, viewer, *host_input, runtime.audio_mixer, pacer.get());
                player->online = std::getenv("BT2_NET") != nullptr;
                // A fight or the open world: their frames wait for the fight's frame time (sixty_fps::fight_waits) in the last 20 fields.
                static unsigned fields_since_fight_frame = 1000, waits_seen = 0;
                runtime.on_pad_input = [] {
                    if (sixty_fps::fight_waits != waits_seen) {waits_seen = sixty_fps::fight_waits;fields_since_fight_frame = 0;} else if (fields_since_fight_frame < 1000) ++fields_since_fight_frame;
                    return player->padInput();
                };
                player->in_gameplay = [] {return fields_since_fight_frame < 20;};
                player->native_pause_open = [] {return pause_settings::pause_open.load();};
                if (player->settings.second_controller) runtime.on_pad2_input = [] { return player->pad2Input(); }; // Port 2 connected.
            }
            if (const char* path = std::getenv("BT2_PAD_RECORD")) {
                pad_record.open(path);
                if (!pad_record) throw std::runtime_error(std::string("Cannot write ") + path);
                runtime.on_pad_change = [](unsigned field, const PadInput& input) {
                    static bool first = true;
                    pad_record << (first ? "" : ",") << PadScript::step(field, input);first = false;
                    pad_record.flush();
                };
                // Live input in port 2: its steps in "<path>.pad2.txt", a script for BT2_PAD2_SCRIPT.
                if (runtime.on_pad2_input) {
                    static std::ofstream pad2_record;
                    pad2_record.open(std::string(path) + ".pad2.txt");
                    if (!pad2_record) throw std::runtime_error(std::string("Cannot write ") + path + ".pad2.txt");
                    runtime.on_pad2_change = [](unsigned field, const PadInput& input) {
                        static bool first = true;
                        pad2_record << (first ? "" : ",") << PadScript::step(field, input);first = false;
                        pad2_record.flush();
                    };
                }
            }
        }
#endif
#ifdef _WIN32
        // BT2_KERNEL_READS=<path> (docs/plans/launcher/RELEASE_PLAN.md): each kernel word the run read from the snapshot,
        // "offset value" in hex, written at the end.
        static struct KernelReads {
            std::map<std::uint32_t, std::uint32_t> words;std::string path;
            ~KernelReads() {if (path.empty()) return;std::ofstream out(path);for (const auto& [offset, value] : words) out << std::hex << offset << ' ' << value << '\n';}
        } kernel_reads;
        if (const char* path = std::getenv("BT2_KERNEL_READS")) {kernel_reads.path = path;runtime.kernel_word_reads = &kernel_reads.words;}
        startOnlineSession(runtime, player ? &viewer : nullptr, host_input.get(), player.get(), pacer.get()); // BT2_NET: connects; both ports then play the session's input (online_session.h).
#endif
        // BT2_TEXTURE_NAMES=<path>: name each texture drawn as PCSX2's texture replacement does and write
        // the names with how often each was named, and what the names' copy of GS memory did not follow,
        // when the run ends (docs/plans/graphics/HD_TEXTURES_PLAN.md, step 1).
        static struct TextureNameLog {
            GsTextureNames names;std::string path;
            ~TextureNameLog() {
                if (names.uploaded_pixels) std::cerr << "Texture names: " << names.uploads << " uploads (" << names.uploaded_pixels << " pixels), " << names.clut_loads << " CLUT loads; "
                    << names.repeated_uploads << " uploads and " << names.repeated_cluts << " CLUT loads repeated into unchanged memory" << std::endl;
                if (path.empty()) return;
                std::ofstream out(path);
                out << "# uploaded_pixels " << names.uploaded_pixels << " unsupported_uploads " << names.unsupported_uploads
                    << " local_copies " << names.local_copies << " unsupported_cluts " << names.unsupported_cluts
                    << " unsupported_textures " << names.unsupported_textures;
                for (const auto& [psm, count] : names.unsupported_formats) out << " psm_" << std::hex << psm << std::dec << ' ' << count;
                out << '\n';
                for (const auto& [name, count] : names.drawn) out << name << ' ' << count << '\n';
            }
        } texture_name_log;
        if (const char* path = std::getenv("BT2_TEXTURE_NAMES")) {
            texture_name_log.path = path;
            runtime.gs_sink.texture_names = &texture_name_log.names;
        }
#ifdef BT2_GPU_GS
        // paraLLEl-GS draws every picture; the GS command sink checks the packets and follows the registers.
        // BT2_GPU_GS, when set, must be "on" (the GPU renderer is the only one).
        static GpuGsMirror gpu_mirror;
        if (const char* gpu_mode = std::getenv("BT2_GPU_GS"); gpu_mode && std::string_view(gpu_mode) != "on")
            throw std::runtime_error("BT2_GPU_GS must be on: the GPU renderer is the only renderer");
        {
            // BT2_SUPER_SAMPLING=<1|2|4|8|16>: samples per pixel; 4 or more scan out at twice the resolution.
            const unsigned super_sampling = std::getenv("BT2_SUPER_SAMPLING") ? static_cast<unsigned>(std::stoul(std::getenv("BT2_SUPER_SAMPLING"))) : 1u;
            gpu_mirror.attach(runtime.gs_sink, super_sampling);
            probe_gs_memory = [] {return gpu_mirror.readVram();}; // BT2_REPLAY_CALL's GS memory (call_replay.cpp).
            // The names follow the renderer on the GS thread (gs/gpu/gpu_gs_mirror.h), not the game's sink.
            if (runtime.gs_sink.texture_names) {gpu_mirror.nameTextures(*runtime.gs_sink.texture_names);runtime.gs_sink.texture_names = nullptr;}
            if (std::getenv("BT2_GPU_TIMESTAMPS")) gpu_mirror.enableTimestamps(); // GPU time by stage, printed at the end.
            // BT2_HD_TEXTURES=<pack folder>[:<budget in MB; default: half the card's free video memory>]: draw with a
            // PCSX2 texture pack's replacements (docs/plans/graphics/HD_TEXTURES_PLAN.md). BT2_HD_BUTTONS=xbox: the
            // pack's Xbox button art instead of its PlayStation art. BT2_TEXTURE_OVERRIDES=<folder>: the port's own
            // replacements for a setting (the beam struggle prompt, ee/struggle_buttons.h), over the pack's; without a
            // pack they are the only replacements.
            const char* overrides = std::getenv("BT2_TEXTURE_OVERRIDES");
            if (overrides && !std::getenv("BT2_HD_TEXTURES")) {
                texture_name_log.names.count_drawn = !texture_name_log.path.empty();
                gpu_mirror.enableHdTextures(overrides, 0, texture_name_log.names, true, overrides);
            }
            if (const char* hd = std::getenv("BT2_HD_TEXTURES")) {
                std::string folder = hd;std::uint64_t budget_mb = 0;
                if (const auto colon = folder.rfind(':'); colon != std::string::npos && colon > 1) {budget_mb = std::stoull(folder.substr(colon + 1));folder.resize(colon);}
                texture_name_log.names.count_drawn = !texture_name_log.path.empty(); // Only the naming log counts draws.
                const char* buttons = std::getenv("BT2_HD_BUTTONS");
                if (buttons && std::string_view(buttons) != "xbox" && std::string_view(buttons) != "playstation")
                    throw std::runtime_error("BT2_HD_BUTTONS must be xbox or playstation");
                gpu_mirror.enableHdTextures(folder, budget_mb << 20, texture_name_log.names, !buttons || std::string_view(buttons) == "playstation",
                                            overrides ? std::filesystem::path(overrides) : std::filesystem::path());
            }
            // BT2_SIXTY_FPS=1 (the setting "60 fps battles"): a picture between each two fight frames, drawn
            // from the game's commands by a second renderer (gs/gpu/in_between_frames.h); the game is unchanged.
            // BT2_SIXTY_FPS=replay (a check): the second renderer only replays the frames, and
            // BT2_SIXTY_FPS_SNAPSHOT="<flip>:<path>;..." writes its pictures, to compare with the main ones.
            // BT2_SIXTY_FPS_DISPLAY=<n>: the display registers of the flip n flips back scan it out (default 1).
            static std::unique_ptr<InBetweenFrames> in_between;
            // The worker's frame started at the field `in_between_vblank` (after flip `in_between_flip`).
            static bool in_between_started = false;static std::uint64_t in_between_vblank = 0;static unsigned in_between_flip = 0;
            // Delayed fights (BT2_SIXTY_FPS_DELAY=1; off by default since 2026-11-02, when in-between pictures became cheap
            // enough to be ready in the flip's own field: 26.5 against 49.2 ms flip to screen, the same pictures shown):
            // in a fight every picture is shown a field later, the flip's own at the next field and, at the flip's
            // deadline, the in-between picture of the job started at the flip before; so an in-between picture has a
            // field more to be drawn (16.7 ms later input in fights).
            static const bool delay_fights = std::getenv("BT2_SIXTY_FPS_DELAY") && std::string_view(std::getenv("BT2_SIXTY_FPS_DELAY")) == "1";
            static struct DelayedMain {bool pending = false;unsigned slot = 0, width = 0, height = 0, flip = 0;std::uint64_t vblank = 0;bool presented = false;} delayed_main;
            // A failure ends the in-between pictures, not the game.
            static const auto stop_in_between = [&runtime](const std::exception& e) {
                std::cerr << "60 fps battles stopped at flip " << runtime.gs_display_flips << ": " << e.what() << std::endl;
                runtime.take_vif1_transfer = nullptr;runtime.gs_sink.on_input = nullptr; // field_picture checks in_between.
                in_between_started = false;in_between.reset();
            };
            // Started at the beginning when the setting is on, and while playing when the player switches it on (below, at a flip).
            static const auto begin_in_between = [&](const char* sixty) {
                if (const char* pictures = std::getenv("BT2_FRAME_PICTURES")) live_flags::pictures_between = std::clamp(unsigned(std::atoi(pictures)), 1u, 3u); // Tool runs: the pictures between two of the game's.
                // Tool runs (the lab): the internal resolution lowers itself as in a player's session (there the setting gives it).
                if (std::getenv("BT2_AUTO_RESOLUTION") && !live_flags::super_sampling.load()) live_flags::super_sampling = super_sampling;
                if (std::getenv("BT2_VIF1_DUMP") || std::getenv("BT2_VIF1_REPLACE")) throw std::runtime_error("BT2_SIXTY_FPS excludes BT2_VIF1_DUMP and BT2_VIF1_REPLACE");
                in_between = std::make_unique<InBetweenFrames>(gpu_mirror, runtime.vif1, live_flags::super_sampling.load() ? live_flags::super_sampling.load() : super_sampling,
                                                               std::getenv("BT2_HD_TEXTURES") != nullptr || std::getenv("BT2_TEXTURE_OVERRIDES") != nullptr,
                                                               std::string_view(sixty) == "replay");
                in_between->scan_replay = std::string_view(sixty) == "check"; // "In-between" pictures drawn all the way to the newer frame.
                if (const char* view = std::getenv("BT2_ONLINE_VIEW")) in_between->hideView(3 - unsigned(std::atoi(view))); // As the main renderer (below).
                runtime.take_vif1_transfer = [](std::vector<std::uint32_t>& words) { return in_between->takeVif1Transfer(words); };
                runtime.gs_sink.on_input = [&runtime](std::span<const std::uint8_t> data) { in_between->gsInput(data, runtime.vif1_running); };
                sixty_fps::counting = true;
                sixty_fps::field_picture = [&runtime, viewer_mode] {
                    if (player) for (unsigned n = sixty_fps::direct_pictures.exchange(0); n; --n) player->shown(); // The frame rate counts every picture shown.
                    if (pacer && pacer->freeRun()) sixty_fps::direct = false; // Fast forward: only the flips' pictures, when due.
                    if (delayed_main.pending) {
                        // A delayed fight: the flip's own picture, held at the flip, a field after it.
                        // The field after the flip's (the call counted vblank + 1 is the flip's own field's end, where its
                        // deadline showed the in-between picture).
                        if (runtime.vblank_deliveries < delayed_main.vblank + 2) return;
                        delayed_main.pending = false;in_between_started = false;
                        if (runtime.vblank_deliveries > delayed_main.vblank + 2) return; // Its field has passed.
                        if (delayed_main.presented) return; // Scheduled at its flip (ahead of the deadline).
                        if (pacer) pacer->wait();
                        gpu_mirror.showHeld(nullptr, int(delayed_main.slot));
                        viewer.presentRenderer(delayed_main.width, delayed_main.height, delayed_main.flip);
                        gpu_mirror.showPictureOf(nullptr);
                        if (player) player->shown();
                        return;
                    }
                    if (!in_between || !in_between_started) return;
                    // The in-between picture goes out exactly a field after the flip's own: with a variable refresh display
                    // each picture then stays a field, with a fixed one the two stay a field apart. It is drawn from the next
                    // frame's commands, about 17 ms after the flip, while the game's thread works on the next field: so it is
                    // shown from its own thread as soon as it is drawn (sixty_fps::direct, on_picture), timed on the
                    // presenter's thread a field after the flip's picture was presented. Here, at the next field's end (its
                    // deadline), the game's thread only does the bookkeeping. Without that way (delayed fights, checks,
                    // pictures at the deadline) the picture is handed over here, at the moment the flips' pictures go out.
                    static const bool at_deadline = std::getenv("BT2_PICTURE_AT_DEADLINE") != nullptr;
                    if (runtime.vblank_deliveries != in_between_vblank + 2) {
                        if (runtime.vblank_deliveries > in_between_vblank + 2) in_between_started = false; // A flip came first.
                        return;
                    }
                    in_between_started = false;
                    if (!viewer_mode || !viewer.gpuPresented() || (pacer && pacer->freeRun()) || in_between->replay_only || in_between->scan_replay) return;
                    const bool direct = sixty_fps::direct && sixty_fps::main_flip == in_between_flip;
                    if (pacer) while (!in_between->ready() && in_between->busy() && std::chrono::steady_clock::now() < pacer->deadline()) Sleep(0);
                    if (pacer && !direct) {if (at_deadline) pacer->wait(); else pacer->waitToShow();}
                    const bool ready = in_between->ready(), late = !ready && in_between->busy();
                    if (late) ++in_between->late;
                    sixty_fps::keeping_up = in_between->keepsUp(late);
                    if (!ready || !sixty_fps::keeping_up) return; // None, or they have not been keeping up: a steady 30.
                    if (direct) {
                        sixty_fps::notePartnerReady(in_between->readyAt());
                        return;
                    }
                    gpu_mirror.showPictureOf(&in_between->renderer());
                    const auto size = in_between->pictureSize();
                    viewer.presentRenderer(size.first, size.second, runtime.gs_display_flips);
                    gpu_mirror.showPictureOf(nullptr);
                    ++in_between->shown;
                    if (player) player->shown();
                };
                // On the in-between thread: its picture to the presenter a field after its flip's own, unless a later flip's
                // picture went out first (never out of order) or they do not keep up.
                in_between->on_picture = [](std::uint64_t job, unsigned index, unsigned count) {
                    if (!sixty_fps::direct || !sixty_fps::keeping_up) return;
                    if (viewer.covered()) return; // The saving cover (probe/autosave.h): the in-between pictures would show through it.
                    if (sixty_fps::shown_main_flip != sixty_fps::job_flip[job % sixty_fps::job_flip.size()]) return;
                    // The pictures of a frame are spread over the two fields between two of the game's pictures: each one later than the
                    // one before by that time divided by the number of pictures plus one (a field for one picture: 60 a second).
                    (void)index;
                    const auto spacing = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(FramePacer::field_seconds * 2.0 / double(count + 1)));
                    if (gpu_mirror.presentPictureOf(in_between->renderer(), spacing)) {++in_between->shown;sixty_fps::direct_shown = true;++sixty_fps::direct_pictures;}
                };
                std::cerr << "60 fps battles: in-between pictures on" << (in_between->replay_only ? " (replay check)" : "") << std::endl;
            };
            if (const char* sixty = std::getenv("BT2_SIXTY_FPS")) begin_in_between(sixty);
            // The window shows the renderer's picture on the GPU, without reading it back (host/window_presenter.h);
            // BT2_VIEWER_GDI=1 reads each picture back and draws it with GDI as before.
            if (viewer_mode && !std::getenv("BT2_VIEWER_GDI")) {
                viewer.setPresenter(&gpu_mirror.windowPresenter());
                // The scene kept behind a pause box (keepScene) is used only when it is the picture on screen without the box: compared over the
                // picture's outer band (the pause box sits in the middle), a kept scene that differs much is an old one (a pause menu left
                // marked open in memory, or a pause left without its closing being seen; the user, 2026-12-05: an old fight behind the settings).
                if (player) player->picture_source = [] {
                    DisplayFrame scene = gpu_mirror.readback(true), now = gpu_mirror.readback(false);
                    if (scene.width != now.width || scene.height != now.height || scene.bgra.empty()) {gpu_mirror.dropScene();return now;}
                    double difference = 0;unsigned count = 0;
                    for (unsigned y = 0; y < now.height; y += 8)
                        for (unsigned x = 0; x < now.width; x += 8) {
                            if (x > now.width / 5 && x < now.width * 4 / 5 && y > now.height / 5 && y < now.height * 4 / 5) continue; // The box's middle.
                            const std::uint32_t a = scene.bgra[std::size_t(y) * now.width + x], b = now.bgra[std::size_t(y) * now.width + x];
                            for (int shift = 0; shift < 24; shift += 8) difference += std::abs(int((a >> shift) & 255) - int((b >> shift) & 255));
                            count += 3;
                        }
                    if (count && difference / count > 24) {
                        debug_log::event("The kept pause scene differs from the picture on screen (" + std::to_string(int(difference / count)) + " levels): not used");
                        gpu_mirror.dropScene();return now;
                    }
                    return scene;
                };
                if (player) player->menu_picture_held = [](bool on) {
                    if (autosave_frozen) return; // The autosave's own freeze stands.
                    if (on) gpu_mirror.freezeForMenu(); else gpu_mirror.unfreeze();
                };
            }
            // BT2_LOW_INPUT_LAG=1 (the setting "Low input lag"; host/early_picture.h): at the end of a field that flipped,
            // the next picture (drawn by then) goes out, at the moment such pictures are usually ready, before the field's
            // deadline is waited for. Not with BT2_PICTURE_AT_DEADLINE or in an online session.
            if (viewer_mode && pacer && !std::getenv("BT2_PICTURE_AT_DEADLINE") && !std::getenv("BT2_NET")) {
                // Installed whatever the setting says: the player can switch it on or off while the game runs (live_flags).
                low_lag::field_picture = [&runtime] {
                    static const bool at_start = std::getenv("BT2_LOW_INPUT_LAG") && std::string_view(std::getenv("BT2_LOW_INPUT_LAG")) == "1";
                    static bool was_on = false;
                    const int live = live_flags::low_input_lag.load();
                    const bool on = live >= 0 ? live == 1 : at_start;
                    if (!on) {if (was_on) {low_lag::early.cancel();was_on = false;}return;}
                    was_on = true;
                    const auto registers = low_lag::early.fieldEnded(runtime.gs_sink.transfers);
                    if (!registers) return;
                    if (pacer->freeRun() || !viewer.gpuPresented()) {low_lag::early.cancel();return;}
                    const unsigned next = runtime.gs_display_flips + 1;
                    // The frame's work so far goes to the GPU first, as the flip's frame change does before its scanout: a
                    // scanout over work not yet submitted spoiled later pictures where the light depth of field rewrites the
                    // frame's alpha (a green outline around a fighter in Frieza's Death Ball; the user, 2026-11-11).
                    gpu_mirror.submit();
                    const auto [width, height] = gpu_mirror.vsync(*registers, runtime.gs_crt_request[1], next);
                    if (!width) {low_lag::early.cancel();return;}
                    pacer->waitToShow();
                    low_lag::shown_at = std::chrono::steady_clock::now();
                    if (player) player->shown();
                    viewer.presentRenderer(width, height, next);
                };
                static struct LowLagSummary {
                    ~LowLagSummary() {std::cerr << std::dec << "Low input lag: " << low_lag::early.shown_early << " pictures shown at the end of the field before their flip, "
                                                << low_lag::early.shown_at_flip << " at their flip." << std::endl;}
                } low_lag_summary;
                std::cerr << "Low input lag: on" << std::endl;
            }
            // GPU-only: VRAM lives in the renderer, which also answers local->host transfers.
            runtime.gs_download_source = [](std::span<std::uint8_t> out) { gpu_mirror.readFifo(out); };
            // With the viewer, the window shows the GPU scanout instead of the CPU framebuffer.
            // BT2_GPU_GS_SNAPSHOT=<flip>:<path> writes that flip's GPU scanout as a binary PPM.
            // Several flips: <flip>:<path> entries separated by ';'.
            static std::map<unsigned, std::string> snapshots;
            if (const char* snapshot = std::getenv("BT2_GPU_GS_SNAPSHOT")) {
                std::string list = snapshot;
                for (std::size_t at = 0; at < list.size();) {
                    const auto end = std::min(list.find(';', at), list.size());
                    const auto entry = list.substr(at, end - at);
                    const auto colon = entry.find(':');
                    if (colon != std::string::npos) {
                        const auto path = entry.substr(colon + 1);
                        // The file is a PPM whatever its name: another extension makes a file that viewers refuse.
                        if (path.size() < 4 || path.compare(path.size() - 4, 4, ".ppm") != 0)
                            throw std::runtime_error("BT2_GPU_GS_SNAPSHOT: the pictures are PPM files; name them .ppm: " + path);
                        snapshots[static_cast<unsigned>(std::stoul(entry))] = path;
                    }
                    at = end + 1;
                }
            }
            runtime.on_display_flip = [&runtime, viewer_mode] {
                const auto flip = runtime.gs_display_flips;
                // Low input lag: whether the picture after this flip may go out at the end of its field (not in fast
                // forward, not in a fight with 60 fps, whose in-between picture needs that time), and whether this
                // flip's own picture already went out so (host/early_picture.h).
                const bool low_lag_allowed = low_lag::field_picture && pacer && !pacer->freeRun() && !(in_between && sixty_fps::fight_waits > 0);
                const bool early_shown = low_lag::field_picture && low_lag::early.flipped(runtime.gs_privileged, runtime.gs_sink.transfers, low_lag_allowed);
                // BT2_SAMPLE_PROFILE=<path>: sample where this thread executes, from flip
                // BT2_SAMPLE_FROM (default 1) to the end of the run or to flip BT2_SAMPLE_TO (host/sample_profiler.h).
                static std::unique_ptr<SampleProfiler> profiler;
                static const char* profile_path = std::getenv("BT2_SAMPLE_PROFILE");
                static const unsigned profile_from = std::getenv("BT2_SAMPLE_FROM") ? static_cast<unsigned>(std::stoul(std::getenv("BT2_SAMPLE_FROM"))) : 1;
                static const unsigned profile_to = std::getenv("BT2_SAMPLE_TO") ? static_cast<unsigned>(std::stoul(std::getenv("BT2_SAMPLE_TO"))) : UINT32_MAX;
                static bool profiled = false;
                if (profile_path && !profiler && !profiled && flip >= profile_from) {
                    profiler = std::make_unique<SampleProfiler>(profile_path);profiled = true;
                    debug_log::instance().recent_places = [](unsigned ms) {return profiler ? profiler->recentPlaces(ms) : std::string();}; // Stutters (host/debug_log.h).
                }
                if (profiler && flip >= profile_to) {debug_log::instance().recent_places = nullptr;profiler.reset();} // Written when it ends.
                // The worker's last frame ends before the main renderer's flip (they share the device and the HD pack).
                bool in_between_ready = false;
                // Checks and snapshots wait for the frame; play only keeps the in-between thread within a frame of the game.
                static const bool exact_in_between = in_between && (in_between->replay_only || in_between->scan_replay || std::getenv("BT2_SIXTY_FPS_SNAPSHOT"));
                // The in-between pictures draw every frame again, once per picture, on a second renderer (about two gigabytes more and as much
                // work): when the card cannot keep up or its video memory is nearly full, the internal resolution steps down by itself (the
                // four-times scanout first, then the samples: 16, 8, 4, 2, 1) until it does; the player's setting stays as chosen and comes back when
                // the in-between pictures end or the setting is changed. Only when nothing is left to lower do the in-between pictures stop.
                // Since 2026-12-05 (the user: changing the target took seconds to settle, with drops meanwhile, and 120 ended at 1x):
                // - Only the card's limit lowers it: the flips waiting for the GPU (over 4 ms a flip in a second) or the presenter dropping pictures.
                //   When the processor is the limit (the second renderer's thread), lowering the resolution does not help: InBetweenFrames then
                //   draws fewer pictures per frame instead. (Expecting 0.87 x 30 x (n + 1) pictures a second also lowered it when the pictures kept
                //   up but some frames have none by design: 16x -> 4x at 60 with no picture late.)
                // - A step after 2 such seconds (were 3), the seconds after a change not judged (its own stalls led to 16x -> 1x at 60 in 6 seconds
                //   in the lab, where 4x keeps up); far behind, straight to the samples whose work fits (`fitting`).
                // - After 30 seconds of pictures with the card at ease (the flips' wait under 1.5 ms) one step back up is tried; when the card falls
                //   behind again within 15 seconds the target keeps the lower one for the session.
                // - The resolution found for each target is kept (for the session and in a file for the next ones): choosing a target again takes it at once; a target not tried yet
                //   starts from the last one's resolution scaled by the pictures a step (the card's work is about pictures x samples).
                static bool quad_scanout_now = false; // Whether the four-times scanout is in use (set below, at every flip).
                static struct Degrade {unsigned cap = 0, last_wanted = 0, unfit = 0, cooldown = 0, target = 0, fit = 0, raise_age = 0;bool quad_off = false;std::array<unsigned, 4> cap_for{};std::array<bool, 4> quad_off_for{}, no_raise_for{};} degrade;
                static double flip_wait_s = 0; // The flips' wait for the card in the current second (gpu_mirror.flip, below).
                // The card's work for one picture by sample count, against 16 (measured 2026-12-05 on an RTX 4060 Ti in a fight with HD: 5.9, 9.4,
                // 12.6, 19.2 and 24.2 ms; not proportional to the samples, most of it is per render pass). A fall or a new target goes at once to
                // the most samples whose work fits, instead of halving the samples step by step, each step a stall (pipelines made again).
                static const auto fitting = [](unsigned now, unsigned most, double factor) {
                    const auto cost = [](unsigned samples) {return samples >= 16 ? 1.0 : samples >= 8 ? 0.79 : samples >= 4 ? 0.52 : samples >= 2 ? 0.39 : 0.24;};
                    unsigned best = 1;
                    for (const unsigned samples : {2u, 4u, 8u, 16u}) if (samples <= most && cost(samples) <= cost(now) * factor) best = samples;
                    return best;
                };
                // The resolution found for each target is also kept between sessions (host/resolution_memory.h): user/auto-resolution in a
                // player's session, BT2_AUTO_RESOLUTION_FILE in tool runs.
                static const std::filesystem::path memory_file = [] {
                    if (const char* file = std::getenv("BT2_AUTO_RESOLUTION_FILE")) return std::filesystem::path(file);
                    if (const char* settings = std::getenv("BT2_PLAYER_SETTINGS")) return std::filesystem::path(settings).parent_path() / "auto-resolution";
                    return std::filesystem::path();
                }();
                {
                    const unsigned user_wanted = live_flags::super_sampling.load();
                    const auto remember = [user_wanted] {
                        if (!degrade.target) return;
                        degrade.cap_for[degrade.target] = degrade.cap ? std::min(degrade.cap, user_wanted) : user_wanted;
                        if (!memory_file.empty()) resolution_memory::save(memory_file, user_wanted, {degrade.cap_for, degrade.no_raise_for});
                    };
                    if (user_wanted != degrade.last_wanted || !in_between) {
                        if (degrade.cap || degrade.quad_off) debug_log::event("Internal resolution back as chosen");
                        const bool same = user_wanted == degrade.last_wanted;const auto cap_for = degrade.cap_for;const auto quad_off_for = degrade.quad_off_for;const auto no_raise_for = degrade.no_raise_for;
                        degrade = Degrade{};degrade.last_wanted = user_wanted;
                        if (same) {degrade.cap_for = cap_for;degrade.quad_off_for = quad_off_for;degrade.no_raise_for = no_raise_for;} // Found for this resolution: kept for the session.
                        else if (!memory_file.empty() && user_wanted) { // And from earlier sessions, with the steps up that did not hold.
                            const auto known = resolution_memory::load(memory_file, user_wanted);degrade.cap_for = known.caps;degrade.no_raise_for = known.held;
                        }
                    }
                    if (in_between && user_wanted && !(pacer && pacer->freeRun())) {
                        // The target changed: its own resolution if found before in this session, else the last one's scaled.
                        const unsigned target = std::clamp(live_flags::pictures_between.load(), 1u, 3u);
                        if (target != degrade.target) {
                            if (degrade.target) {remember();degrade.quad_off_for[degrade.target] = degrade.quad_off;}
                            unsigned cap = degrade.cap_for[target];
                            if (!cap && degrade.target) { // The card's work goes with the pictures a step: as much as the last target's, if it fitted.
                                const unsigned now_samples = degrade.cap ? std::min(user_wanted, degrade.cap) : user_wanted;
                                cap = fitting(now_samples, user_wanted, double(degrade.target + 1) / double(target + 1));
                                degrade.quad_off_for[target] = degrade.quad_off || target > degrade.target;
                            }
                            const unsigned before = degrade.cap ? std::min(user_wanted, degrade.cap) : user_wanted;
                            degrade.cap = cap && cap < user_wanted ? cap : 0;degrade.quad_off = degrade.quad_off_for[target];
                            const unsigned after = degrade.cap ? degrade.cap : user_wanted;
                            if (before != after) debug_log::event("Internal resolution for the frame rate target " + std::to_string(30 * (target + 1)) + ": " + std::to_string(before) + "x -> " + std::to_string(after) + "x");
                            degrade.target = target;degrade.unfit = degrade.fit = degrade.raise_age = 0;degrade.cooldown = 60;
                        }
                        if (degrade.cooldown) --degrade.cooldown;
                        // Once a second: does the card keep up? (what the display gets, and the flips' wait for the card)
                        static auto window_at = std::chrono::steady_clock::now();static unsigned long long window_presented = 0, window_handed = 0;static unsigned window_late = 0, window_drawn = 0;static std::uint64_t window_flip = 0;
                        static double shown_share = 1; // Of the pictures handed over in the last second, the share the display got.
                        if (const double window_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - window_at).count(); window_s >= 1.0) {
                            const unsigned long long presented = viewer.presentedCount(), handed = flip + in_between->shown.load();
                            const double got = presented >= window_presented ? double(presented - window_presented) : 0, given = handed >= window_handed ? double(handed - window_handed) : 0;
                            const double waited_ms = flip_wait_s * 1000 / double(std::max<std::uint64_t>(1, std::uint64_t(flip) - window_flip));
                            const bool dropped = window_presented && given > 20 && got < 0.9 * given, late_now = in_between->late > window_late + 1;
                            // Not a loading screen's or a menu's stalls, nor a second that took longer (the game stood still under the in-game menu:
                            // the second after it counted the pause and lowered 60 from 4x to 1x, the user's session of 2026-12-05).
                            const bool card_bound = dropped || waited_ms > 4, active = in_between->drawn >= window_drawn + 15 && window_s < 2.0 && !live_flags::menu_open.load(); // Not under the in-game menu (its own pictures).
                            // Not judged while a change settles (its own stalls: pipelines made again at the new resolution).
                            degrade.unfit = !degrade.cooldown && active && card_bound && (dropped || late_now || !sixty_fps::keeping_up) ? degrade.unfit + 1 : 0;
                            shown_share = dropped ? got / given : 1.0;
                            // At ease only with every picture of the target drawn: with fewer a frame (the processor's limit, pictures_per_frame.h)
                            // the card has room that the full target needs (it raised 120 to 2x while drawing 90, and kept that).
                            const bool full = in_between->picturesPerFrame() >= target;
                            if (active) degrade.fit = !degrade.cooldown && full && !card_bound && waited_ms < 1.5 && !late_now && sixty_fps::keeping_up ? degrade.fit + 1 : 0;
                            if (degrade.raise_age && ++degrade.raise_age > 15) degrade.raise_age = 0; // The step up held.
                            window_at = std::chrono::steady_clock::now();window_presented = presented;window_handed = handed;window_late = in_between->late;window_drawn = in_between->drawn;window_flip = flip;flip_wait_s = 0;
                        }
                        if (debug_log::enabled() && flip % 300 == 0)
                            debug_log::event("In-between pictures: " + std::to_string(in_between->drawn) + " drawn first, " + std::to_string(in_between->extra_drawn) + " others, " + std::to_string(in_between->shown.load()) + " shown, " + std::to_string(in_between->late) + " late, " + std::to_string(in_between->extras_skipped) + " left out; " + std::to_string(in_between->picturesPerFrame()) + " a frame; keeping up: " + (sixty_fps::keeping_up ? "yes" : "no"));
                        bool memory_full = false;
                        if (flip % 30 == 0) {
                            const auto memory = video_memory::query();
                            memory_full = memory.known && memory.budget && memory.used > memory.budget / 100 * 93;
                        }
                        if ((degrade.unfit >= 2 || memory_full) && !degrade.cooldown) {
                            const unsigned now_samples = degrade.cap ? std::min(user_wanted, degrade.cap) : user_wanted;
                            const char* why = memory_full ? "the video memory is nearly full" : "the card cannot keep up with the frame rate target";
                            // Far behind (the display got under 70% of the pictures), the four-times picture goes with the samples in one change.
                            const bool far_behind = shown_share < 0.7;
                            bool quad_step = false; // The four-times picture off first: a step up being judged stays so (its fall goes back to the step it came from).
                            if (!degrade.quad_off && user_wanted == 16 && now_samples == 16 && quad_scanout_now && !far_behind) {
                                degrade.quad_off = true;quad_step = true;
                                debug_log::event(std::string("Internal resolution lowered by itself (") + why + "): the four-times picture off");
                            } else if (now_samples > 1) {
                                if (quad_scanout_now) degrade.quad_off = true;
                                if (degrade.raise_age) {
                                    // A step up that did not hold: back to the step it came from (which held), and not tried again. Before
                                    // 2026-12-05 the fall went by the share shown, which a fresh step's own stalls make small: 16x fell to 1x
                                    // after 8x had held, and 1x was kept for the next sessions (the user's trees shimmering at 1x).
                                    degrade.no_raise_for[degrade.target] = true;
                                    degrade.cap = std::max(1u, now_samples / 2);
                                } else
                                    // The samples whose work is the share of the pictures shown (with a margin), at least one step down.
                                    degrade.cap = std::min(fitting(now_samples, user_wanted, far_behind ? shown_share * 0.9 : 0.75), std::max(1u, now_samples / 2));
                                debug_log::event(std::string("Internal resolution lowered by itself (") + why + "): " + std::to_string(now_samples) + "x -> " + std::to_string(degrade.cap) + "x");
                            } else if (memory_full) {
                                debug_log::event("60 fps battles stopped: the video memory is nearly full and the resolution is at its lowest");
                                stop_in_between(std::runtime_error("the video memory is nearly full"));
                            }
                            degrade.cooldown = 90;degrade.unfit = degrade.fit = 0;if (!quad_step) degrade.raise_age = 0; // Time to show whether it was enough.
                            remember();
                        } else if (degrade.cap && degrade.fit >= 30 && !degrade.cooldown && !degrade.no_raise_for[degrade.target]) {
                            const unsigned up = degrade.cap * 2;
                            debug_log::event("Internal resolution raised again (the card at ease): " + std::to_string(degrade.cap) + "x -> " + std::to_string(std::min(up, user_wanted)) + "x");
                            degrade.cap = up >= user_wanted ? 0 : up;
                            degrade.cooldown = 90;degrade.fit = 0;degrade.raise_age = 1;
                            remember();
                        }
                    }
                }
                if (in_between) try {if (exact_in_between) in_between_ready = in_between->wait();else in_between->keepPace();} catch (const std::exception& e) {stop_in_between(e);}
                {const auto flip_begin = std::chrono::steady_clock::now();gpu_mirror.flip();flip_wait_s += std::chrono::duration<double>(std::chrono::steady_clock::now() - flip_begin).count();}
                if (in_between) gpu_mirror.keepState(flip % GpuGsBackend::kept_slots); // The state the next frame starts from, for its in-between picture.
                if (flip % 600 == 0) gpu_mirror.savePipelineCache(); // Every 20 seconds, when new pipelines were compiled (BT2_PIPELINE_CACHE).
                // The next frame goes to the worker when this flip's own work is done (its picture shown):
                // the presenter's frame context would otherwise wait for the worker.
                struct StartInBetween {
                    EeRuntime& runtime;unsigned flip;
                    ~StartInBetween() {
                        if (!in_between) return;
                        static std::deque<std::array<std::uint64_t, 15>> shown;
                        shown.push_back(runtime.gs_privileged);if (shown.size() > 4) shown.pop_front();
                        static const std::size_t back = std::getenv("BT2_SIXTY_FPS_DISPLAY") ? std::stoul(std::getenv("BT2_SIXTY_FPS_DISPLAY")) : 1;
                        const auto& display = shown[shown.size() - 1 - std::min(back, shown.size() - 1)];
                        try {
                            // A free run (fast forward, fast loading) shows no in-between pictures: its frames are handed on as
                            // other frames, replayed for the renderer's state without a picture drawn.
                            in_between->start(sixty_fps::fight_waits > 0 && !(pacer && pacer->freeRun()), runtime.vif1, display, runtime.gs_crt_request[1], flip, flip % GpuGsBackend::kept_slots);
                            in_between_started = true;in_between_vblank = runtime.vblank_deliveries;in_between_flip = flip;
                            sixty_fps::job_flip[in_between->lastJob() % sixty_fps::job_flip.size()] = flip;
                        } catch (const std::exception& e) {stop_in_between(e);}
                        sixty_fps::fight_waits = 0;
                    }
                } start_in_between{runtime, flip};
                if (in_between) {
                    static std::map<unsigned, std::string> shots;
                    static const bool parsed = [] {
                        if (const char* list = std::getenv("BT2_SIXTY_FPS_SNAPSHOT")) {
                            const std::string text = list;
                            for (std::size_t at = 0; at < text.size();) {
                                const auto end = std::min(text.find(';', at), text.size());const auto entry = text.substr(at, end - at);
                                const auto colon = entry.find(':');
                                if (colon != std::string::npos) shots[static_cast<unsigned>(std::stoul(entry))] = entry.substr(colon + 1);
                                at = end + 1;
                            }
                        }
                        return true;
                    }();
                    (void)parsed;
                    // The picture of the frame started at the last flip (BT2_SIXTY_FPS_SNAPSHOT counts that flip).
                    if (in_between && in_between_ready) if (const auto shot = shots.find(in_between_flip); shot != shots.end()) writePpm(shot->second, in_between->renderer().readback());
                }
                // The scanout's resolution follows the window: with 16 samples, four times the game's once the
                // picture is shown taller than twice it (BT2_SCANOUT_QUAD=1 also without a window, for pictures). Set at
                // every flip, for both renderers alike (the in-between pictures are scanned out on their own thread).
                static const bool quad_always = std::getenv("BT2_SCANOUT_QUAD") && std::string_view(std::getenv("BT2_SCANOUT_QUAD")) == "1";
                if ((viewer_mode && viewer.gpuPresented()) || quad_always) {
                    // A player's run takes the four-times scanout only when the setting asks for it (BT2_QUAD_SCANOUT): it costs four
                    // times the pixels, and showed a flicker in the open world with the picture taller than 896 pixels.
                    static const bool quad_allowed = !std::getenv("BT2_PLAYER_SETTINGS") || (std::getenv("BT2_QUAD_SCANOUT") && std::string_view(std::getenv("BT2_QUAD_SCANOUT")) == "1");
                    const bool quad = quad_always || (quad_allowed && !degrade.quad_off && viewer.fittedHeight() > 2 * 448);
                    quad_scanout_now = quad;
                    gpu_mirror.setQuadResolution(quad);
                    if (in_between) in_between->renderer().setQuadResolution(quad);
                }
                const auto snapshot = snapshots.find(flip);
                // In fast forward a picture is read back and shown only once per field period of the clock.
                const bool show = viewer_mode && (!pacer || pacer->pictureDue());
                if (!show && snapshot == snapshots.end()) return;
                // BT2_VIEWER_STATS: every 120 flips, the wall-clock rate of flips and fields and the time
                // per flip spent on the renderer's flush, on reading the picture back and on showing it.
                using Clock = std::chrono::steady_clock;
                static const bool stats = std::getenv("BT2_VIEWER_STATS") != nullptr || debug_log::enabled();
                if (stats) frame_profile.enabled = true; // Never off here: BT2_PROFILE_TOTALS may have switched it on.
                static Clock::time_point window_start = Clock::now();
                static double scanout_s = 0, present_s = 0, slowest_s = 0, waited_at_window = 0;static unsigned window_fields = 0, late = 0;
                static Clock::time_point last_flip = Clock::now();
                const auto t0 = Clock::now();
                // On the GPU path the picture stays in the renderer; it is read back only for a snapshot.
                const bool on_gpu = viewer.gpuPresented();
                DisplayFrame frame;unsigned width = 0, height = 0;
                if (on_gpu) std::tie(width, height) = gpu_mirror.vsync(runtime.gs_privileged, runtime.gs_crt_request[1], flip);
                else {frame = gpu_mirror.scanout(runtime.gs_privileged, runtime.gs_crt_request[1], flip);width = frame.width;height = frame.height;}
                const auto t1 = Clock::now();
                if (snapshot != snapshots.end()) {
                    // The field is what a pad script counts in; flips are what snapshots count in.
                    writePpm(snapshot->second, on_gpu ? gpu_mirror.readback() : frame);
                    std::cerr << "Snapshot: flip " << flip << " at field " << runtime.vblank_deliveries << std::endl;
                }
                if (!show || !width) return;
                viewer.setFreeRun(pacer && pacer->freeRun());
                const double waited_before = pacer ? pacer->waited_seconds : 0;
                const bool delayed = on_gpu && in_between && delay_fights && sixty_fps::fight_waits > 0 && !(pacer && pacer->freeRun())
                                     && !in_between->replay_only && !in_between->scan_replay;
                // The picture goes out ahead of its field's deadline, at the same moment in every field (FramePacer::
                // waitToShow), and the deadline is waited for after it: the game's pace and input are unchanged, the
                // screen is a field closer to the button. A delayed 60 fps fight does the same with its two pictures:
                // the in-between picture (usually drawn before the flip: the frame's commands come a frame ahead)
                // goes out when such pictures are usually ready, and the flip's own exactly a field after it,
                // scheduled on the presenter's thread (presentRendererAt). Otherwise with 60 fps the in-between picture goes out
                // a field after the flip's, at the same moment in its field (sixty_fps::field_picture), so the two stay a
                // field apart. BT2_PICTURE_AT_DEADLINE=1 keeps the deadline for every picture.
                static const bool at_deadline = std::getenv("BT2_PICTURE_AT_DEADLINE") != nullptr;
                const bool ahead_sixty = pacer && delayed && on_gpu && !at_deadline;
                const bool ahead = pacer && !at_deadline && (ahead_sixty || !delayed);
                // Low input lag: a picture that already went out presents nothing; one that did not goes out now, ahead of
                // the deadline; either way the field's deadline is waited for at its end, after the next picture is drawn.
                const bool skip_present = early_shown && !delayed;
                const bool low_lag_flip = !delayed && on_gpu && (early_shown || low_lag_allowed);
                Clock::time_point shown_at{};
                if (low_lag_flip) {
                    if (!skip_present) pacer->waitToShow();
                } else if (ahead_sixty) {
                    // The game's thread waits for this field's deadline anyway: meanwhile, for the in-between picture.
                    if (in_between_flip + 1 == flip) {
                        const auto job = in_between->lastJob();
                        while (!in_between->readyFor(job) && in_between->busy() && Clock::now() < pacer->deadline()) Sleep(0);
                    }
                    shown_at = pacer->waitToShow(Clock::now());
                } else if (ahead && in_between && sixty_fps::fight_waits > 0 && !pacer->freeRun()) {
                    // A 60 fps fight: the flip's picture no earlier than its in-between partner can follow a field later.
                    sixty_fps::main_flipped = t0;
                    // The spin that follows never reaches past the field's own deadline.
                    const auto partner = std::min(t0 + sixty_fps::partnerReadyAfterFlip() - pacer->period(), pacer->deadline());
                    pacer->waitToShow(std::max(Clock::now(), partner));
                    while (Clock::now() < partner) YieldProcessor(); // A millisecond or two at most.
                } else if (ahead) pacer->waitToShow(); else if (pacer) pacer->wait();
                const auto t_shown = Clock::now();
                // The flip's own picture with 60 fps ahead: a field after the in-between picture.
                const auto main_at = skip_present ? low_lag::shown_at : ahead_sixty ? shown_at + pacer->period() : t_shown;
                // BT2_LATENCY_LOG=<path>: each shown flip: when the game flipped it and when it was handed to the
                // window after the pacer's wait (steady clock, microseconds), and whether 60 fps holds it a field;
                // the presenter writes <path>.presents (gpu_window_presenter.h). tools/perf/latency_report.py.
                static std::ofstream latency_log = [] {const char* p = std::getenv("BT2_LATENCY_LOG");return p ? std::ofstream(p) : std::ofstream();}();
                if (latency_log.is_open()) {
                    const auto us = [](Clock::time_point t) {return std::chrono::duration_cast<std::chrono::microseconds>(t.time_since_epoch()).count();};
                    latency_log << "flip," << flip << ',' << us(t0) << ',' << us(main_at) << ',' << (delayed && !ahead_sixty ? 1 : 0) << '\n';
                }
                latest_flip = flip;
                if (on_gpu && player && !autosave_frozen) gpu_mirror.holdPicture(flip % GpuGsBackend::held_slots); // The autosave's and the pause's ring.
                if (delayed) {
                    // This flip's picture is held for the next field; its deadline shows the in-between picture of the
                    // job started at the last flip (between the picture shown a field ago and this one), when ready.
                    gpu_mirror.holdPicture(flip % GpuGsBackend::held_slots);
                    delayed_main = {true, flip % GpuGsBackend::held_slots, width, height, flip, runtime.vblank_deliveries};
                    if (in_between_flip + 1 == flip) {
                        const auto job = in_between->lastJob();
                        const bool ready = in_between->readyFor(job), late = !ready && in_between->busy();
                        if (late) ++in_between->late;
                        if (in_between->keepsUp(late) && ready) {
                            const auto size = in_between->pictureSizeFor(job);
                            gpu_mirror.showHeld(&in_between->renderer(), int(job % GpuGsBackend::held_slots));
                            viewer.presentRenderer(size.first, size.second, flip);
                            gpu_mirror.showPictureOf(nullptr);
                            ++in_between->shown;
                            if (player) player->shown();
                        }
                    }
                    if (ahead_sixty) {
                        gpu_mirror.showHeld(nullptr, int(delayed_main.slot));
                        viewer.presentRendererAt(width, height, flip, main_at);
                        gpu_mirror.showPictureOf(nullptr);
                        if (player) player->shown();
                        delayed_main.presented = true;
                    }
                } else {
                    delayed_main.pending = false;
                    if (!skip_present) {
                        if (player) player->shown(on_gpu ? nullptr : &frame);
                        if (on_gpu) viewer.presentRenderer(width, height, flip); else viewer.present(frame, flip);
                    }
                    sixty_fps::main_flip = flip;sixty_fps::shown_main_flip = flip;
                    static const bool at_deadline_direct = std::getenv("BT2_PICTURE_AT_DEADLINE") != nullptr;
                    sixty_fps::direct = in_between && viewer_mode && viewer.gpuPresented() && pacer && !pacer->freeRun() && !delay_fights && !at_deadline_direct
                                        && !in_between->replay_only && !in_between->scan_replay;
                }
                if (stats) {
                    const auto t2 = Clock::now();
                    scanout_s += std::chrono::duration<double>(t1 - t0).count();present_s += std::chrono::duration<double>(t2 - t_shown).count();
                    // The slowest single flip of the window, and how many took more than 1.25 fields (20.9 ms):
                    // at 60 flips per second each of those is a visible dip.
                    const double this_flip = std::chrono::duration<double>(t2 - last_flip).count();last_flip = t2;
                    // BT2_FLIP_TIMES=<file> (with the stats): each flip's time, the game's wait for the GS threads
                    // in it and their work, in milliseconds.
                    static std::ofstream flip_times = [] {const char* p = std::getenv("BT2_FLIP_TIMES");return p ? std::ofstream(p) : std::ofstream();}();
                    static double last_wait = 0, last_work = 0;
                    if (flip_times.is_open()) flip_times << flip << ' ' << this_flip * 1000 << ' ' << (frame_profile.gs_wait - last_wait) * 1000 << ' ' << (frame_profile.renderer - last_work) * 1000 << '\n';
                    last_wait = frame_profile.gs_wait;last_work = frame_profile.renderer;
                    if (flip % 120 == 0) last_wait = last_work = 0;
                    slowest_s = std::max(slowest_s, this_flip);if (this_flip > 0.0209) ++late;
                    if (debug_log::enabled()) {
                        // The profile's totals are reset every 120 flips: a value below the last one starts over.
                        static double l_wait = 0, l_work = 0, l_vif1 = 0, l_vu1 = 0, l_flush = 0;
                        const auto delta = [](double now, double& last) {const double d = now >= last ? now - last : now;last = now;return d * 1000;};
                        debug_log::Flip f;
                        f.flip = flip;f.width = width;f.height = height;f.picture_ms = this_flip * 1000;
                        f.scanout_ms = std::chrono::duration<double>(t1 - t0).count() * 1000;f.show_ms = std::chrono::duration<double>(t2 - t_shown).count() * 1000;
                        f.gs_wait_ms = delta(frame_profile.gs_wait, l_wait);f.renderer_ms = delta(frame_profile.renderer, l_work);
                        f.vif1_ms = delta(frame_profile.vif1 - frame_profile.vu1, l_vif1);f.vu1_ms = delta(frame_profile.vu1, l_vu1);f.flush_ms = delta(frame_profile.flush, l_flush);
                        f.fields = unsigned(runtime.vblank_deliveries);f.audio_underruns = runtime.audio_mixer.underruns;
                        if (in_between) {
                            f.in_between_shown = unsigned(in_between->shown);f.in_between_late = unsigned(in_between->late);
                            f.in_between_drawn = in_between->drawn + in_between->extra_drawn;f.in_between_left_out = in_between->extras_skipped;f.pictures_per_step = in_between->picturesPerFrame();
                        }
                        f.target_fps = live_flags::sixty_fps.load() == 1 ? 30 * (live_flags::pictures_between.load() + 1) : 30;
                        {const unsigned wanted = live_flags::super_sampling.load();f.samples = degrade.cap ? std::min(wanted, degrade.cap) : wanted;f.quad = quad_scanout_now;}
                        if (!debug_log::instance().present_stats && viewer.gpuPresented()) debug_log::instance().present_stats = [] {return viewer.presentStats();};
                        f.pacer_wait_s = pacer ? pacer->waited_seconds : 0;f.presented = viewer.presentedCount();
                        debug_log::instance().flip(f);
                    }
                    if (flip % 120 == 0) {
                        const double wall = std::chrono::duration<double>(t2 - window_start).count();
                        if (in_between) std::cerr << "In-between pictures at flip " << flip << ": drawn " << in_between->drawn << ", extra " << in_between->extra_drawn << ", shown " << in_between->shown.load() << ", late " << in_between->late << ", left out " << in_between->extras_skipped << ", per frame " << in_between->picturesPerFrame() << std::endl;
                        {const auto vram = video_memory::query();if (vram.known) std::cerr << "VRAM " << (vram.used >> 20) << " of " << (vram.budget >> 20) << " MB at flip " << flip << std::endl;}
                        std::cerr << std::dec << "Viewer stats at flip " << flip << ": " << 120 / wall << " flips/s, " << (runtime.vblank_deliveries - window_fields) / wall
                            << " fields/s; per flip " << wall / 120 * 1000 << " ms (slowest " << slowest_s * 1000 << " ms, " << late << " over 20.9 ms), work " << (wall - ((pacer ? pacer->waited_seconds : 0) - waited_at_window)) / 120 * 1000 << " ms, of it scanout " << scanout_s / 120 * 1000 << " ms, show " << present_s / 120 * 1000
                            << " ms, VIF1 " << (frame_profile.vif1 - frame_profile.vu1) / 120 * 1000 << " ms, VU1 with its GS packets " << frame_profile.vu1 / 120 * 1000 << " ms, GS packets (all) " << frame_profile.gs / 120 * 1000 << " ms, the GS threads' work " << frame_profile.renderer / 120 * 1000 << " ms, waited for them " << frame_profile.gs_wait / 120 * 1000
                            << " ms, GPU flush " << frame_profile.flush / 120 * 1000 << " ms" << std::endl;
                        window_start = t2;scanout_s = present_s = slowest_s = 0;late = 0;waited_at_window = pacer ? pacer->waited_seconds : 0;(void)waited_before;window_fields = runtime.vblank_deliveries;frame_profile = {};frame_profile.enabled = true;
                    }
                }
                if (ahead && !low_lag_flip) pacer->wait(); // The field's deadline, before the game goes on (it reads its input after it).
                // BT2_TEST_SET=<flip>:ss=<n>|sixty=<0|1>|target=<30|60|90|120>[,...] (tool runs): changes the live settings at those flips, as the in-game menu does.
                static const auto test_changes = [] {
                    std::vector<std::pair<unsigned, unsigned>> list;
                    if (const char* text = std::getenv("BT2_TEST_SET")) {
                        std::string rest = text;
                        for (std::size_t at = 0; at < rest.size();) {
                            const auto end = std::min(rest.find(',', at), rest.size());
                            const auto item = rest.substr(at, end - at);const auto colon = item.find(':'), eq = item.find("ss=");
                            if (colon != std::string::npos && eq != std::string::npos) list.push_back({unsigned(std::stoul(item.substr(0, colon))), unsigned(std::stoul(item.substr(eq + 3)))});
                            else if (const auto sixty_at = item.find("sixty="); colon != std::string::npos && sixty_at != std::string::npos) list.push_back({unsigned(std::stoul(item.substr(0, colon))), 1000u + unsigned(std::stoul(item.substr(sixty_at + 6)))}); // 60 fps battles: sixty=0 or 1.
                            else if (const auto target_at = item.find("target="); colon != std::string::npos && target_at != std::string::npos) list.push_back({unsigned(std::stoul(item.substr(0, colon))), 2000u + unsigned(std::stoul(item.substr(target_at + 7)))}); // The frame rate target: 30, 60, 90, 120.
                            at = end + 1;
                        }
                    }
                    return list;
                }();
                for (const auto& [at_flip, samples] : test_changes) if (flip == at_flip) {
                    if (samples >= 2000) {const unsigned target = samples - 2000;live_flags::sixty_fps = target >= 60 ? 1 : 0;live_flags::pictures_between = std::max(1u, target / 30 - 1);} // As player_session.h applies it.
                    else if (samples >= 1000) live_flags::sixty_fps = int(samples - 1000);else live_flags::super_sampling = samples;
                }
                // The internal resolution asked for while playing: applied here, after this flip's picture went out and before the next
                // frame's commands (the renderers stand between two frames).
                {
                    static unsigned current_samples = std::getenv("BT2_SUPER_SAMPLING") ? static_cast<unsigned>(std::stoul(std::getenv("BT2_SUPER_SAMPLING"))) : 1u;
                    unsigned wanted = live_flags::super_sampling.load();
                    if (wanted && degrade.cap) wanted = std::min(wanted, degrade.cap); // Lowered by itself (above).
                    if (wanted && wanted != current_samples) {
                        // The new rate can take seconds to come up (pipelines, memory): the last picture stays with a note meanwhile.
                        if (player && viewer_mode) viewer.showStatusNow("Applying the new resolution...");
                        try {
                            // Timed (the debug log): the main renderer's change, the second renderer's; the flips after it show the rest.
                            const auto c0 = std::chrono::steady_clock::now();
                            gpu_mirror.setSuperSampling(wanted);
                            const auto c1 = std::chrono::steady_clock::now();
                            if (in_between) in_between->setSuperSampling(wanted);
                            const auto c2 = std::chrono::steady_clock::now();
                            const auto ms = [](auto a, auto b) {return std::to_string(int(std::chrono::duration<double, std::milli>(b - a).count()));};
                            std::cerr << "Internal resolution: " << current_samples << "x -> " << wanted << "x samples at flip " << flip << " (main " << ms(c0, c1) << " ms, in-between " << ms(c1, c2) << " ms)" << std::endl;
                            debug_log::event("Internal resolution changed while playing: " + std::to_string(current_samples) + "x -> " + std::to_string(wanted) + "x at flip " + std::to_string(flip) + " (the main renderer took " + ms(c0, c1) + " ms, the in-between one " + ms(c1, c2) + " ms)");
                            current_samples = wanted;
                        } catch (const std::exception& e) {std::cerr << "Internal resolution could not be changed: " << e.what() << std::endl;current_samples = wanted;}
                    }
                }
                // The frame rate target switched while playing: the second renderer starts (or ends) here, between two frames, as the
                // internal resolution changes above. After they were ended by themselves (the memory guard, a processor that did not keep
                // up), the player's next choice of a target above 30 starts them again: before 2026-12-05 only a switch through 30 did,
                // and choosing 60, 90 or 120 left the game at 30 (the user's fight).
                {
                    static int applied_sixty = std::getenv("BT2_SIXTY_FPS") ? 1 : 0;
                    static unsigned applied_target = live_flags::pictures_between.load();
                    const int wanted_sixty = live_flags::sixty_fps.load();
                    const unsigned wanted_target = live_flags::pictures_between.load();
                    const bool chosen_again = wanted_sixty == 1 && wanted_target != applied_target && !in_between;
                    applied_target = wanted_target;
                    const char* mode = std::getenv("BT2_SIXTY_FPS");
                    if (wanted_sixty >= 0 && (wanted_sixty != applied_sixty || chosen_again) && !(mode && std::string_view(mode) != "1")) {
                        applied_sixty = wanted_sixty;
                        try {
                            if (wanted_sixty == 1 && !in_between && viewer_mode) {
                                begin_in_between("1");
                                gpu_mirror.keepState(flip % GpuGsBackend::kept_slots); // The state its first frame starts from.
                                debug_log::event("60 fps battles on while playing");
                            } else if (wanted_sixty == 0 && in_between) {
                                stop_in_between(std::runtime_error("switched off while playing"));
                                debug_log::event("60 fps battles off while playing");
                            }
                        } catch (const std::exception& e) {
                            std::cerr << "60 fps battles could not be switched: " << e.what() << std::endl;
                            debug_log::event(std::string("60 fps battles could not be switched: ") + e.what());
                            if (in_between) stop_in_between(e);
                        }
                    }
                }
                if (viewer.closed()) {std::cerr << "Viewer closed; ending the run." << std::endl; std::exit(0);}
            };
        }
#else
        if (std::getenv("BT2_GPU_GS")) throw std::runtime_error("BT2_GPU_GS needs a probe built with -DBT2_GPU_GS=ON");
        // Without the GPU renderer the run is headless: nothing draws its pictures.
#endif
        if (const char* phase = std::getenv("BT2_PHASE_STOP")) runtime.phase_stop = static_cast<std::uint32_t>(std::stoul(phase, nullptr, 16));
        runtime.loadMemory(image);
        // BT2_VIF1_DUMP=<first flip>,<flips>:<folder>: every VIF1 transfer of those flips, one file per flip
        // (vif1-<flip>.bin: each transfer as its word count and its words), for the 60 fps plan's study of a
        // frame's commands (docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md). The game's data: stays in work/.
        if (const char* dump = std::getenv("BT2_VIF1_DUMP")) {
            const std::string text = dump;const auto comma = text.find(','), colon = text.find(':', comma == std::string::npos ? 0 : comma);
            if (comma == std::string::npos || colon == std::string::npos) throw std::runtime_error("BT2_VIF1_DUMP is <first flip>,<flips>:<folder>");
            const unsigned first = static_cast<unsigned>(std::stoul(text.substr(0, comma))), count = static_cast<unsigned>(std::stoul(text.substr(comma + 1, colon - comma - 1)));
            const std::string folder = text.substr(colon + 1);
            runtime.on_vif1_transfer = [&runtime, first, count, folder](std::span<std::uint32_t> words) {
                const unsigned flip = runtime.gs_display_flips;
                if (flip < first || flip >= first + count) return;
                static unsigned open_flip = ~0u;static std::ofstream out;
                if (open_flip != flip) {out.close();out.open(folder + "/vif1-" + std::to_string(flip) + ".bin", std::ios::binary);open_flip = flip;}
                const auto size = static_cast<std::uint32_t>(words.size());
                out.write(reinterpret_cast<const char*>(&size), 4);out.write(reinterpret_cast<const char*>(words.data()), std::streamsize(words.size() * 4));
            };
        }
        // BT2_VIF1_REPLACE=<flip>:<file>: that flip's VIF1 transfers are replaced, one for one, by those of a
        // file in BT2_VIF1_DUMP's form (the same sizes): what VU1 and the GS receive changes, the game does not
        // (the 60 fps plan's in-between picture drawn offline).
        else if (const char* replace = std::getenv("BT2_VIF1_REPLACE")) {
            const std::string text = replace;const auto colon = text.find(':');
            if (colon == std::string::npos) throw std::runtime_error("BT2_VIF1_REPLACE is <flip>:<file>");
            const unsigned at_flip = static_cast<unsigned>(std::stoul(text.substr(0, colon)));
            std::ifstream in(text.substr(colon + 1), std::ios::binary);
            if (!in) throw std::runtime_error("BT2_VIF1_REPLACE: cannot read " + text.substr(colon + 1));
            static std::vector<std::vector<std::uint32_t>> replacements;
            for (std::uint32_t size; in.read(reinterpret_cast<char*>(&size), 4);) {
                replacements.emplace_back(size);
                in.read(reinterpret_cast<char*>(replacements.back().data()), std::streamsize(size) * 4);
            }
            runtime.on_vif1_transfer = [&runtime, at_flip](std::span<std::uint32_t> words) {
                static std::size_t next = 0;
                if (runtime.gs_display_flips != at_flip) return;
                if (next >= replacements.size() || replacements[next].size() != words.size())
                    throw std::runtime_error("BT2_VIF1_REPLACE: transfer " + std::to_string(next) + " does not match the file");
                std::size_t changed = 0;
                for (std::size_t i = 0; i < words.size(); ++i) changed += words[i] != replacements[next][i];
                std::copy(replacements[next].begin(), replacements[next].end(), words.begin());++next;
                std::cerr << "VIF1 replacement: transfer " << next << " of flip " << at_flip << ", " << changed << " words changed" << std::endl;
            };
            std::cerr << "VIF1 replacement at flip " << at_flip << ": " << replacements.size() << " transfers" << std::endl;
        }
        // BT2_GAME_PATCHES=<name>[,<name>]: the player's optional patches of the executable (ee/game_patches.h).
        if (const char* list = std::getenv("BT2_GAME_PATCHES"))
            for (const GamePatch* patch : parseGamePatches(list)) {applyGamePatch(runtime.memory(), *patch);std::cerr << "Game patch: " << patch->name << std::endl;}
        // The settings the player changes while the game runs (the in-game menu beside the game): what the renderer and the
        // presenter read by themselves is in host/live_flags.h; the rest is brought up to date here, between two fields.
        {
            static bool widescreen_on = false;
            if (const char* list = std::getenv("BT2_GAME_PATCHES"))
                for (const GamePatch* patch : parseGamePatches(list)) if (patch->name == "widescreen") widescreen_on = true;
            live_flags::changed = [&runtime] {
                if (!player) return;
                const auto& settings = player->settings;
                if (settings.widescreen != widescreen_on) {
                    // The patch is a few words in guest memory (the game reads them where it sets its projection up): the next
                    // scene the game builds takes the new view.
                    try {
                        if (settings.widescreen) applyGamePatch(runtime.memory(), gamePatch("widescreen"));
                        else revertGamePatch(runtime.memory(), gamePatch("widescreen"));
                        widescreen_on = settings.widescreen;
                        viewer.setWidescreen(widescreen_on);
                        std::cerr << "Game patch: widescreen " << (widescreen_on ? "on" : "off") << " while playing" << std::endl;
                        debug_log::event(std::string("Widescreen ") + (widescreen_on ? "on" : "off") + " while playing");
                    } catch (const std::exception& e) {std::cerr << "Widescreen could not be switched: " << e.what() << std::endl;}
                }
                fast_loading.on = pacer && settings.fast_loading;
#ifdef BT2_GPU_GS
                gpu_mirror.refreshNativePasses();
#endif
            };
        }
        loadStartupEvidence(runtime,argv);
        constexpr std::uint32_t zero_start=startup_zero_start,zero_end=startup_zero_end;
        runtime.expectStartupZeroRegion(zero_start, zero_end);
        // Poison only the observed startup zero region so zero stores are observable.
        std::fill(runtime.memory().begin() + zero_start, runtime.memory().begin() + zero_end, std::uint8_t{0xA5});
        R5900Context context{};
        debug_log::instance().watchPc(&context.pc); // The debug log samples where the game's code is (hotspots.log).
        for (auto& reg : context.r) reg = {UINT64_MAX, UINT64_MAX};
        context.f.fill(1.0f);
        context.hi = context.lo = context.hi1 = context.lo1 = UINT64_MAX;
        context.fcr31 = context.sa = UINT32_MAX;
        context.f_acc = 1.0f;
        // A user thread runs with IE set (the kernel enters it so; the captured Status at the sound thread's
        // start is 0x70030C11); EI and DI change EIE.
        context.cop0_status = 1;
        registerStartupFunctions(runtime);
        registerKernelPayloads(runtime);
        // Game functions as host code (ee/native_functions.h); BT2_NO_NATIVE_FUNCTIONS keeps the generated ones.
        if (!std::getenv("BT2_NO_NATIVE_FUNCTIONS")) registerNativeFunctions(runtime);
        // BT2_ONLINE_VIEW=1|2 (online battles): the local player, whose view alone is shown full screen (ee/online_view.h).
        if (const char* view = std::getenv("BT2_ONLINE_VIEW")) {
            const unsigned player = unsigned(std::atoi(view));
            if (player != 1 && player != 2) throw std::runtime_error("BT2_ONLINE_VIEW is 1 or 2");
            if (!registerOnlineView(runtime, player)) throw std::runtime_error("BT2_ONLINE_VIEW: the game's view setup is not the expected code");
            if (!registerOnlineMenus(runtime)) throw std::runtime_error("BT2_ONLINE_VIEW: the game's pause menu is not the expected code");
            if (!registerOnlineLockOn(runtime)) throw std::runtime_error("BT2_ONLINE_VIEW: the fighters' frame update is not the expected code");
            runtime.gs_sink.hidden_view = 3 - player;
        }
        // BT2_REPLAY_CALL (docs/plans/validation/PCSX2_COMPARISON_PLAN.md): one function on a state captured from PCSX2, then exit.
        if (const char* replay = std::getenv("BT2_REPLAY_CALL")) {replayCall(runtime, context, replay);std::exit(0);}
        // BT2_QUICK_TITLE=1 (the in-game menu's "Return to the title screen"): the startup (logos, films) runs in fast
        // forward until the title begins or a button is pressed. 0x24BE80 runs once, as the title starts (traced
        // 2026-11-03: flip 1,498 of a boot with a card, called from the overlay at 0x3BC458).
        if (pacer && std::getenv("BT2_QUICK_TITLE") && std::string_view(std::getenv("BT2_QUICK_TITLE")) == "1") {
            static PS2Runtime::RecompiledFunction title_start = nullptr;
            pacer->free_run = quick_title = true;
            title_start = runtime.replaceFunction(0x24BE80, [](std::uint8_t* rdram, R5900Context* ctx, PS2Runtime* base) {
                if (quick_title) {quick_title = pacer->free_run = false;}
                title_start(rdram, ctx, base);
            });
        }
        // BT2_STRUGGLE_BUTTONS=1 (the setting "Beam struggles by buttons"): Square and Cross push in a beam struggle.
        if (const char* buttons = std::getenv("BT2_STRUGGLE_BUTTONS"); buttons && std::string_view(buttons) == "1")
            std::cerr << (struggle_buttons::install(runtime) ? "Beam struggles by buttons: on." : "Beam struggles by buttons: the game's code differs; off.") << std::endl;
        // BT2_RESERVE_SLOTS=<rows>[:<marker>]: rows of reserve slots after the select screen's (ee/reserve_slots.h).
        if (const char* reserve = std::getenv("BT2_RESERVE_SLOTS"); (reserve && *reserve) || reserve_slots::modsAddFighters()) {
            const std::string text = reserve && *reserve ? reserve : "1";const auto colon = text.find(':');
            const unsigned rows = unsigned(std::stoul(text.substr(0, colon)));
            const std::uint32_t marker = colon == std::string::npos ? 0x85u : std::uint32_t(std::stoul(text.substr(colon + 1), nullptr, 0));
            if (rows) std::cerr << (reserve_slots::install(runtime, rows, marker) ? "Reserve slots: on." : "Reserve slots: the game's code differs; off.") << std::endl;
        }
        // The costumes mods add (ee/mod_costumes.h): offered whatever the save's unlocks.
        if (mod_costumes::modsAddCostumes()) std::cerr << (mod_costumes::install(runtime) ? "Mod costumes: on." : "Mod costumes: the game's code differs; off.") << std::endl;
        // BT2_START_BATTLE / BT2_START_SCREEN / BT2_START_EPISODE: a CPU-against-CPU battle, a screen or a
        // story episode without input, for tool runs (game_starter.h).
        {
            const char* battle = std::getenv("BT2_START_BATTLE");
            const char* screen = std::getenv("BT2_START_SCREEN");
            // BT2_MENU_TEST (a test of the in-game menu in a fight, host/player_session.h) may start a fight in a player's session.
            if ((battle || (screen && !std::getenv("BT2_NET"))) && std::getenv("BT2_PLAYER_SETTINGS") && !(battle && std::getenv("BT2_MENU_TEST"))) throw std::runtime_error("BT2_START_BATTLE and BT2_START_SCREEN are for tool runs, not a player's session");
            if ((std::getenv("BT2_PAD2_SCRIPT") || std::getenv("BT2_PAD2_LIVE")) && std::getenv("BT2_PLAYER_SETTINGS")) throw std::runtime_error("BT2_PAD2_SCRIPT and BT2_PAD2_LIVE are for tool runs, not a player's session");
            const char* episode = std::getenv("BT2_START_EPISODE");
            if ((battle != nullptr) + (screen != nullptr) + (episode != nullptr) > 1) throw std::runtime_error("BT2_START_BATTLE, BT2_START_SCREEN and BT2_START_EPISODE exclude each other");
            if (episode && std::getenv("BT2_PLAYER_SETTINGS")) throw std::runtime_error("BT2_START_EPISODE is for tool runs, not a player's session");
            if (battle) {
                auto start = parseBattleStart(battle);
                // BT2_START_BATTLE_PLAYER=1: side 0 is played with the controller in port 1 (to play into a situation and record it);
                // 2: side 1 too, with the controller in port 2 (BT2_PAD2_SCRIPT, BT2_PAD2_LIVE).
                if (const char* players = std::getenv("BT2_START_BATTLE_PLAYER")) {
                    start.players = static_cast<std::uint32_t>(std::stoul(players));
                    if (start.players > 2) throw std::runtime_error("BT2_START_BATTLE_PLAYER is 1 or 2");
                }
                if (const char* level = std::getenv("BT2_START_BATTLE_CPU_LEVEL")) start.cpu_level = static_cast<std::uint32_t>(std::stoul(level));
                start.struggle_cpu = std::getenv("BT2_START_BATTLE_STRUGGLE_CPU") && std::string_view(std::getenv("BT2_START_BATTLE_STRUGGLE_CPU")) == "1";
                installBattleStarter(runtime, start);
            }
            if (screen) installScreenStarter(runtime, parseScreenStart(screen), std::getenv("BT2_START_SCREEN_PLAYERS") && std::string_view(std::getenv("BT2_START_SCREEN_PLAYERS")) == "1");
            if (episode) installEpisodeStarter(runtime, parseEpisodeStart(episode));
        }
#ifdef _WIN32
        // BT2_QUICK_START=1 (the setting "Quick start"): to the main menu with the card's save loaded, the logos, films and
        // title passed by the game's own skips, unseen and in fast forward (probe/quick_start.h). Not with the starters,
        // an online session or the return to the title (BT2_QUICK_TITLE: the player asked for the title).
        if (const char* quick = std::getenv("BT2_QUICK_START"); quick && std::string_view(quick) == "1" && !std::getenv("BT2_QUICK_TITLE")) {
            for (const char* name : {"BT2_START_BATTLE", "BT2_START_SCREEN", "BT2_START_EPISODE", "BT2_NET", "BT2_REPLAY_CALL"})
                if (std::getenv(name)) throw std::runtime_error(std::string("BT2_QUICK_START cannot be used with ") + name);
            static struct QuickStartEnd {bool on = false;~QuickStartEnd() {if (on && quick_start::running()) std::cerr << quick_start::summary() << std::endl;}} quick_start_end;
            quick_start_end.on = true;
            quick_start::install(runtime, {[](bool on) {if (pacer) pacer->starting_run = on;}, [viewer_mode](bool on) {if (viewer_mode) viewer.setCovered(on);}});
        }
        {
            const char* saving = std::getenv("BT2_QUICK_SAVING");
            const bool answer = saving && std::string_view(saving) == "1" && !std::getenv("BT2_NET");
            if (viewer_mode && !std::getenv("BT2_NET"))
                pause_settings::install(runtime, [] () -> const Settings* {return player ? &player->settings : nullptr;},
                                        [](const std::function<void(Settings&)>& edit) {if (player) player->change(edit);}); // Pages in the game's pause menus.
            // The scene behind the game's pause box: the box grows from the third flip before the game marks its menu open (a CPU
            // fight's pause: the box's first frame at flip 762, the menu open at 764, the scene still at 761), so the in-game menu
            // shows the picture of three flips before (the user, 2026-12-05: the game's pause menu hidden behind the port's settings).
            pause_settings::pause_changed = [](bool open) {
                if (open) gpu_mirror.keepScene((latest_flip + GpuGsBackend::held_slots - 3) % GpuGsBackend::held_slots);
                else gpu_mirror.dropScene();
            };
            if (answer || debug_log::enabled() || std::getenv("BT2_CALLS_LOG") || std::getenv("BT2_RAM_DUMP") || std::getenv("BT2_SHOT"))
                autosave::install(runtime, {[](bool on) {if (pacer) pacer->starting_run = on;}, [viewer_mode](bool on) {
                    // The question boxes stay out of the picture: the window keeps the picture from before they opened (the oldest of the ring above).
                    if (!viewer_mode) return;
                    if (on) {gpu_mirror.freeze((latest_flip + 1) % GpuGsBackend::held_slots);autosave_frozen = true;}
                    else {autosave_frozen = false;gpu_mirror.unfreeze();}
                }, [viewer_mode](bool on) {if (viewer_mode) viewer.setBadge(on);}, [](const std::string& path) {writePpm(path, gpu_mirror.readback());}}, answer);
        }
#endif
        // BT2_FIGHT_UNCAPPED (tool runs; the 60 fps study, docs/plans/graphics/HIGH_FRAME_RATE_PLAN.md): the fight's
        // frame wait (0x28C790: until Timer 1 has counted 400 lines, which makes a fight frame two fields) finds the
        // count reached and returns at once, so the fight steps once per field. Shows whether the engine steps by
        // a fixed amount (the fight then runs at double speed) or by the time passed.
        // BT2_FIGHT_UNCAPPED=<flip>: from that flip on (0: from the start).
        // The 60 fps pictures count the same wait: a frame that waited is a fight frame.
        const char* uncapped = std::getenv("BT2_FIGHT_UNCAPPED");
        if (uncapped || sixty_fps::counting || viewer_mode) { // In a player's session always: "60 fps battles" may be switched on while playing.
            if (uncapped && std::getenv("BT2_PLAYER_SETTINGS")) throw std::runtime_error("BT2_FIGHT_UNCAPPED is for tool runs, not a player's session");
            static PS2Runtime::RecompiledFunction original_wait = nullptr;
            static unsigned from_flip = UINT32_MAX;if (uncapped) from_flip = static_cast<unsigned>(std::stoul(uncapped));
            original_wait = runtime.replaceFunction(0x28C790, [](std::uint8_t* rdram, R5900Context* context, PS2Runtime* base) {
                auto* ee = static_cast<EeRuntime*>(base);
                ++sixty_fps::fight_waits;
                if (ee->gs_display_flips >= from_flip) ee->timer1.writeCount(0x190);
                original_wait(rdram, context, base);
            });
        }
        // The interpreter bridge for code no generated function holds (ee_interpreter.cpp). BT2_EE_INTERPRET:
        // "off" stops at such code as before; "all" runs every generated function interpreted as well
        // (a diagnostic comparison with the compiled run through BT2_STATE_HASH).
        {
            const char* interpret = std::getenv("BT2_EE_INTERPRET");
            const std::string mode = interpret ? interpret : "";
            if (!mode.empty() && mode != "off" && mode != "all") throw std::runtime_error("BT2_EE_INTERPRET must be off or all");
            if (mode != "off") runtime.setInterpreterHandlers({ee_interpreter_handler_parts, ee_interpreter_handler_part_count});
            runtime.interpret_all = mode == "all";
        }
        bool stopped = false,execution_budget_exhausted=false;
        std::uint32_t stop_address = 0;
        std::size_t stop_size = 0;
        std::uint32_t stop_selector = 0, stop_handler = 0;
        std::uint32_t stop_target = 0, stop_source = 0, stop_resume = 0;
        try { runtime.callFunction(0x00100008, context); }
        catch (const UnsupportedGuestBranch& stop) {
            if(runtime.ee_sound_probe_attempted) context=runtime.ee_sound_probe_frontier;
            std::cerr << "Branch target/source/resume: " << std::hex << stop.target << "/" << stop.source_pc << "/" << stop.resume_pc << "\n";
            stop_target = stop.target; stop_source = stop.source_pc; stop_resume = stop.resume_pc; stopped = true;
        }
        catch (const UnsupportedGuestMemory& stop) {
            if(runtime.ee_sound_probe_attempted) context=runtime.ee_sound_probe_frontier;
            std::cerr << "Memory address/pc: " << std::hex << stop.address << "/" << context.pc << "\n";
            std::cerr << "EE gp: " << std::hex << context.r[28].low << std::dec << "\n"; // The game's global pointer (tools/mods, RAM dumps).
            std::cerr << "Memory sp-offset/ra/main/cri/graph/display: " << std::hex << (runtime.initial_sp-context.r[29].low) << "/" << context.r[31].low << "/" << runtime.main_priority_admissions << "/" << std::dec << runtime.cri_rpc_calls << "/" << runtime.graph_startup_phase << "/" << runtime.display_reset_phase << " stat/polled/mask " << std::hex << runtime.display_intc_stat << "/" << runtime.polled_vblanks << "/" << runtime.intc_mask << "\n";
            // Frame phase (after the first display flip, main thread): a refused access to a hardware
            // register (EE registers or GS privileged registers) is the checked boundary of the next
            // subsystem, named by its address. Refused accesses elsewhere (RAM) remain failures.
            const bool hardware_register=(stop.address>=0x10000000 && stop.address<0x10010000) || (stop.address>=0x12000000 && stop.address<0x12002000);
            const bool frame_register_boundary=runtime.gs_display_flips>=1 && runtime.current_thread_id==1 && (stop.size==4 || stop.size==8 || runtime.frame_budget_reached)
                && hardware_register;
            if(!frame_register_boundary) throw; // Explicit subsystem boundaries only; no unsupported request succeeds.
            stop_address = stop.address;
            stop_size = stop.size;
            stopped = true;
        }
        catch (const UnsupportedSyscall& stop) {
            if(runtime.ee_sound_probe_attempted) context=runtime.ee_sound_probe_frontier;
            std::cerr << "Syscall selector/handler/pc: " << std::hex << stop.selector << "/" << stop.handler << "/" << context.pc << "\n";
            stop_selector = stop.selector;
            stop_handler = stop.handler;
            stopped = true;
        }
        catch (const std::runtime_error& error) {
            if(!std::string_view(error.what()).starts_with("Bootstrap execution budget exceeded;"))throw;
            std::cerr << error.what() << "\n";execution_budget_exhausted=true;stopped=true;
        }
        const ProbeStop stop{stopped,execution_budget_exhausted,stop_address,stop_size,stop_selector,stop_handler,stop_target,stop_source,stop_resume};
        checkRuntimeBoundary(runtime,context,stop);
        writeRuntimeBoundaryReport(runtime,context,stop,argv);
        writeEvidenceDumps(runtime,argv);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Entry probe failed: " << error.what() << '\n';
        if (const auto& last = guest_last_branch; last.target) {
            char where[160];
            std::snprintf(where, sizeof where, "Last guest branch: from 0x%X to 0x%X on thread %u (ra 0x%X)", last.source, last.target, last.thread, last.ra);
            std::cerr << where << '\n';
        }
        return 1;
    }
}
