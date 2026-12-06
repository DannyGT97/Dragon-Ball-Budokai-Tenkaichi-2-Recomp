// The video memory this program uses and the share Windows gives it (DXGI), of the card with the most memory.
// A card whose memory runs out slows the game to a crawl (Windows moves pictures and textures to main memory).
#pragma once
#include <cstdint>
#include <windows.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#pragma comment(lib,"dxgi.lib")

namespace video_memory {
struct Info {std::uint64_t used=0,budget=0,total=0;bool known=false;};

// The usage and budget now; `known` false without such a card or an old Windows.
inline Info query() {
    using Microsoft::WRL::ComPtr;
    static ComPtr<IDXGIAdapter3> adapter;static bool tried=false;static std::uint64_t total=0;
    if(!tried) {
        tried=true;
        ComPtr<IDXGIFactory1> factory;
        if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
            ComPtr<IDXGIAdapter1> best;
            for(UINT i=0;;++i) {
                ComPtr<IDXGIAdapter1> candidate;
                if(factory->EnumAdapters1(i,&candidate)==DXGI_ERROR_NOT_FOUND)break;
                DXGI_ADAPTER_DESC1 desc{};candidate->GetDesc1(&desc);
                if(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)continue;
                if(desc.DedicatedVideoMemory>=total) {total=desc.DedicatedVideoMemory;best=candidate;}
            }
            if(best)best.As(&adapter);
        }
    }
    Info info;
    if(!adapter)return info;
    DXGI_QUERY_VIDEO_MEMORY_INFO memory{};
    if(FAILED(adapter->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&memory)))return info;
    info.used=memory.CurrentUsage;info.budget=memory.Budget;info.total=total;info.known=true;
    return info;
}
}
