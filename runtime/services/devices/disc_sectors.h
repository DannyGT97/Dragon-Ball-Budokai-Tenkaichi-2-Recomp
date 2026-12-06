#pragma once
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <vector>
#include "services/devices/disc_mods.h"
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace disc_image {
// The disc image stays open between reads (shared for reading, writing and deleting, so the file can still be changed or removed), and
// is read once through in the background at low priority so the system holds it in its file cache. Before 2026-12-05 each read opened
// the image again on the game's thread: in the user's fights a read took about 75 ms at times (the debug log's stutters: the game's
// thread in basic_filebuf::xsgetn), a drop of the picture. A file whose size changed, or that is gone, is opened again (or fails).
#ifdef _WIN32
struct Open {
    HANDLE handle=INVALID_HANDLE_VALUE;std::uint64_t length=0;
    ~Open() {if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
};
inline HANDLE openShared(const std::string& path) {
    return CreateFileW(std::filesystem::path(path).wstring().c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
}
inline std::mutex& lock() {static std::mutex m;return m;}
inline void warm(const std::string& path) {
    std::thread([path] {
        SetThreadPriority(GetCurrentThread(),THREAD_MODE_BACKGROUND_BEGIN);
        const HANDLE file=CreateFileW(std::filesystem::path(path).wstring().c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        if(file==INVALID_HANDLE_VALUE)return;
        std::vector<char> chunk(4u<<20);DWORD got=0;
        while(ReadFile(file,chunk.data(),DWORD(chunk.size()),&got,nullptr) && got)Sleep(0);
        CloseHandle(file);
    }).detach();
}
// Reads `size` bytes at `offset` of the image at `path` into `out`; throws a named error for a missing image or a range outside it.
inline void readFile(const std::string& path,std::uint64_t offset,std::uint64_t size,std::uint8_t* out);
// Reads `size` bytes at `offset` of the game's disc `path`: a mod's file where the range is one of theirs (services/devices/disc_mods.h),
// else the image.
inline void read(const std::string& path,std::uint64_t offset,std::uint64_t size,std::uint8_t* out) {
    disc_mods::loadFromEnvironment(path);
    // BT2_DISC_READ_LOG=<file> (diagnostic): each read's byte offset and size on the (virtual) disc, to tell which of the disc's
    // files and archive entries a scene loads (tools/mods).
    static std::ofstream read_log=[] {const char* p=std::getenv("BT2_DISC_READ_LOG");return p?std::ofstream(p):std::ofstream();}();
    if(read_log.is_open())read_log<<offset<<' '<<size<<'\n';
    if(disc_mods::overlay().read(offset,size,out,[&](const std::filesystem::path* file,std::uint64_t from,std::uint64_t n,std::uint8_t* to) {
            readFile(file?file->string():path,from,n,to);}))
        return;
    readFile(path,offset,size,out);
}
inline void readFile(const std::string& path,std::uint64_t offset,std::uint64_t size,std::uint8_t* out) {
    std::lock_guard guard(lock());
    static std::map<std::string,std::unique_ptr<Open>> files;
    auto& slot=files[path];
    std::error_code error;const auto length=std::filesystem::file_size(path,error);
    if(error) {slot.reset();throw std::runtime_error("Local disc unavailable");}
    if(!slot || slot->length!=length) {
        const bool first=!slot;
        auto opened=std::make_unique<Open>();opened->handle=openShared(path);opened->length=length;
        if(opened->handle==INVALID_HANDLE_VALUE)throw std::runtime_error("Local disc unavailable");
        slot=std::move(opened);
        if(first && length>(64ull<<20))warm(path); // Disc images, not small test files.
    }
    if(offset>slot->length || size>slot->length-offset)throw std::runtime_error("Sector range outside local disc");
    std::uint64_t done=0;
    while(done<size) {
        OVERLAPPED at{};const std::uint64_t position=offset+done;at.Offset=DWORD(position);at.OffsetHigh=DWORD(position>>32);
        DWORD got=0;const DWORD want=DWORD(std::min<std::uint64_t>(size-done,64u<<20));
        if(!ReadFile(slot->handle,out+done,want,&got,&at) || !got)throw std::runtime_error("Short sector read");
        done+=got;
    }
}
#else
inline void read(const std::string& path,std::uint64_t offset,std::uint64_t size,std::uint8_t* out) {
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file || file.tellg()<0)throw std::runtime_error("Local disc unavailable");
    const auto length=static_cast<std::uint64_t>(file.tellg());
    if(offset>length || size>length-offset)throw std::runtime_error("Sector range outside local disc");
    file.seekg(static_cast<std::streamoff>(offset));
    if(!file.read(reinterpret_cast<char*>(out),static_cast<std::streamsize>(size)))throw std::runtime_error("Short sector read");
}
#endif
}

// Read-only bytes owned by the caller. This performs no guest DMA, IRQ or completion.
inline std::vector<std::uint8_t> read_iso_sectors(const std::string& path,
        std::uint32_t lba,std::uint32_t count) {
    constexpr std::uint32_t sector_size=2048,maximum_sectors=512; // Streamed CDVDFSV requests read whole requests from the ISO.
    if(!count || count>maximum_sectors)throw std::runtime_error("Unsupported bounded sector count");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(count)*sector_size);
    disc_image::read(path,static_cast<std::uint64_t>(lba)*sector_size,bytes.size(),bytes.data());
    return bytes;
}
