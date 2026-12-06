#include "gs/gpu/pictures_per_frame.h"
#include "host/resolution_memory.h"
#include <cstdlib>
#include <filesystem>
#include <iostream>

// The frame rate target as the processor allows (gs/gpu/pictures_per_frame.h).
namespace {
void check(bool value,const char* what) {if(!value){std::cerr<<"Pictures per frame check failed: "<<what<<'\n';std::exit(1);}}
}

int main() {
    constexpr double spacing=2.0*1001.0/60000.0/4.0; // 120 a second: about 8.3 ms between pictures.
    {
        // An other picture fits when the mean time it takes ends before its time; a slow one teaches the mean, within reason.
        PicturesPerFrame pace;
        check(pace.fits(1,spacing,0.001),"the second picture fits early in the frame");
        check(!pace.fits(2,spacing,0.020),"the third picture does not fit 20 ms in");
        for(int n=0;n<20;++n)pace.took(0.5,spacing); // A stall: counted as two spacings at most.
        check(!pace.fits(1,spacing,0.002),"after slow pictures the second one no longer fits");
        for(int n=0;n<20;++n)pace.fits(1,spacing,0.0); // Each refusal lowers the expectation.
        check(pace.fits(1,spacing,0.0),"a slow stretch is not held against later frames");
    }
    {
        // 120 (3 pictures) that leaves pictures out in a quarter of its frames goes to 90, then 60; a picture left out now and then
        // changes nothing; 300 frames later, with few left out lately, one more picture is tried.
        PicturesPerFrame pace;
        pace.frameDone(3,3,false); // The target is taken.
        check(pace.perFrame(3)==3,"the full target at first");
        for(int n=0;n<64;++n)pace.frameDone(3,3,n%10==0);
        check(pace.perFrame(3)==3,"one frame in ten leaving a picture out stays at 120 (the user's case)");
        bool lowered=false;for(int n=0;n<32 && !lowered;++n)lowered=pace.frameDone(3,3,n%2==0);
        check(lowered && pace.perFrame(3)==2,"every other frame leaving one out: 90 a second");
        for(int n=0;n<16;++n)pace.frameDone(3,2,true);
        check(pace.perFrame(3)==1,"60 a second");
        for(int n=0;n<16;++n)pace.frameDone(3,1,true);
        check(pace.perFrame(3)==1,"never fewer than one");
        // Lowered to 60 at the eighth of those frames: 300 frames after that (a few left out among them) one more picture is tried.
        for(int n=0;n<250;++n)pace.frameDone(3,1,n%40==0);
        check(pace.perFrame(3)==1,"not tried again before 300 frames");
        for(int n=0;n<50;++n)pace.frameDone(3,1,false);
        check(pace.perFrame(3)==2,"one more picture tried after 300 frames with few left out");
        for(int n=0;n<8;++n)pace.frameDone(3,2,true);
        check(pace.perFrame(3)==1 && pace.retryFrames()==600,"a try that fails at once waits twice as long");
        for(int n=0;n<600;++n)pace.frameDone(3,1,false);
        check(pace.perFrame(3)==2,"tried again after 600 frames");
        for(int n=0;n<75;++n)pace.frameDone(3,2,false);
        check(pace.retryFrames()==300,"a try that holds brings the wait back");
        check(pace.perFrame(1)==1 && pace.perFrame(2)==2,"never more than the target");
        for(int n=0;n<400;++n)pace.frameDone(3,2,n%6==0); // About 5 of 32: neither lowered nor raised.
        check(pace.perFrame(3)==2,"not tried while many are left out");
    }
    {
        // A target chosen again is tried in full at once.
        PicturesPerFrame pace;
        pace.frameDone(3,3,false);
        for(int n=0;n<8;++n)pace.frameDone(3,3,true);
        check(pace.perFrame(3)<3,"lowered");
        pace.frameDone(2,2,false);pace.frameDone(3,2,false);
        check(pace.perFrame(3)==3,"the target chosen again: in full");
    }
    {
        // The resolution each target settled at, kept between sessions per chosen sample count (host/resolution_memory.h).
        const auto file=std::filesystem::temp_directory_path()/"bt2-auto-resolution-test";std::filesystem::remove(file);
        using K=resolution_memory::Known;
        check(resolution_memory::load(file,16).caps==std::array<unsigned,4>{},"no file: nothing known");
        resolution_memory::save(file,16,K{{0,4,2,1},{false,false,false,true}});resolution_memory::save(file,8,K{{0,8,0,2},{}});
        const auto sixteen=resolution_memory::load(file,16);
        check(sixteen.caps==std::array<unsigned,4>{0,4,2,1} && sixteen.held==std::array<bool,4>{false,false,false,true},"16x: 4x at 60, 2x at 90, 1x at 120 (no step up)");
        check(resolution_memory::load(file,8).caps==std::array<unsigned,4>{0,8,0,2},"8x kept beside it");
        resolution_memory::save(file,16,K{{0,8,0,0},{}});
        check(resolution_memory::load(file,16).caps==std::array<unsigned,4>{0,8,0,0} && resolution_memory::load(file,8).caps[3]==2,"16x replaced, 8x untouched");
        {std::ofstream(file,std::ios::app)<<"16 3 32\nnonsense\n16 9 2\n";}
        check(resolution_memory::load(file,16).caps==std::array<unsigned,4>{0,8,0,0},"lines out of range are ignored");
        std::filesystem::remove(file);
    }
    std::cout<<"Pictures per frame checks passed\n";
    return 0;
}
