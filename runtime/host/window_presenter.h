// Showing pictures in the viewer window on the GPU (gs/gpu/gpu_gs_backend.h) instead of with GDI:
// the renderer's picture goes to the window without being read back to the processor, and a stretch
// is filtered on the GPU (docs/plans/ee/PERFORMANCE_PLAN.md, presenting without readback).
#pragma once
#include "host/display_frame.h"
#include <chrono>

class WindowPresenter {
public:
    struct Rect {int x=0,y=0,width=0,height=0;};
    // What happened to the pictures handed over since the last call (the debug log, host/debug_log.h): handed over, replaced in
    // the queue by a newer one before being shown, presented; the wait added before presenting (to keep the pace even) and the
    // GPU time to have each ready, in milliseconds (their sum and the largest).
    struct Stats {unsigned long long handed=0,replaced=0,presented=0;double wait_ms_sum=0,wait_ms_max=0,gpu_ms_sum=0,gpu_ms_max=0;};
    virtual Stats takeStats() {return {};}
    virtual ~WindowPresenter()=default;
    // Shows a picture in the window's client area (client_width x client_height), black around it:
    // `frame` (a picture drawn by the processor, such as a menu), or with nullptr the renderer's last
    // scanout. `smooth`: filtered scaling, else each pixel a block. `status` (may be empty) is drawn
    // one pixel for one at `status_at`'s corner.
    virtual void show(void* window,const DisplayFrame* frame,Rect at,unsigned client_width,unsigned client_height,bool smooth,
                      const DisplayFrame& status,Rect status_at,const DisplayFrame& extra={},Rect extra_at={},std::uint32_t background=0)=0;
    // The next picture shown is presented no earlier than `at` (a picture scheduled a field ahead, while the
    // game goes on). Presenters that show at once ignore it.
    virtual void presentAt(std::chrono::steady_clock::time_point) {}
    // The pictures shown from now on come from a run not held at the game's pace (fast forward, fast loading):
    // presented as soon as they are ready, with nothing about their timing kept for the paced ones.
    virtual void freeRun(bool) {}
    // How many pictures went out to the display so far (the frame rate shown counts these); 0: not counted.
    virtual unsigned long long presentedCount() const {return 0;}
    // The last picture presented again with another status line (the game stands still and the line says why).
    // False when there is none or a newer picture is on its way.
    virtual bool showAgain(const DisplayFrame& /*status*/) {return false;}
    // The in-game menu over the renderer's picture as the window shows it: the picture at `at`, black around it, under `menu`
    // (the client area's size or smaller, stretched over it; colour premultiplied, coverage in alpha). False when this
    // presenter cannot (the caller then draws the game's picture into the menu itself).
    virtual bool showOver(void* /*window*/,Rect /*at*/,unsigned /*client_width*/,unsigned /*client_height*/,const DisplayFrame& /*menu*/) {return false;}
};
