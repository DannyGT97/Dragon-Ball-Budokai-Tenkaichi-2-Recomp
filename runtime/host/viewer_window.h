#pragma once
#include "host/live_flags.h"
#include <cstring>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <stdexcept>
#include <thread>
#include <utility>
#include "display_frame.h"
#include "window_presenter.h"

// Minimal Win32 presentation window: shows the latest decoded frame in the client area, either at the
// largest integer scale that fits (pixel-exact; windows only) or at the largest size of the picture's
// proportions that fits (the whole screen always); centred, with black borders. In widescreen (the game's widescreen patch, ee/game_patches.h)
// the picture is shown 16:9: as wide as its height times 16/9, whole multiples counted vertically.
// Messages are pumped by the caller at each presentation; closing the window sets closed(). The
// window does not pace the run (host/frame_pacer.h does). The window's size is a multiple of the game's
// picture (640 x 448) or the whole screen without a border; both, the scaling and a short status
// text in the corner (the frame rate display) can change while it is open. With a presenter
// (host/window_presenter.h) the pictures are shown on the GPU; the renderer's own picture then
// reaches the window without a copy through the processor (presentRenderer).
class ViewerWindow {
public:
    enum class Scaling {Integer,Stretch};
    explicit ViewerWindow(Scaling scaling=Scaling::Integer):scaling_(scaling) {}
    ~ViewerWindow() {if(hwnd_)DestroyWindow(hwnd_);}
    void present(const DisplayFrame& frame,unsigned flip) {
        if(menu_over_game_)return;
        present(covered_?cover_:frame,"BT2 Recomp - frame "+std::to_string(flip)+(frame.unwritten?" (unwritten pixels)":""));
    }
    // While covered the game's pictures are shown as black (the status line stays): quick start passes the logos, the
    // films and the title unseen (probe/quick_start.h). Menus drawn by the port are not covered.
    void setCovered(bool covered) {
        covered_=covered;fade_left_=0;
        if(covered && cover_.bgra.empty()) {cover_.width=640;cover_.height=448;cover_.bgra.assign(std::size_t(640)*448,0xFF000000u);}
    }
    bool covered() const {return covered_;}
    // The cover goes away over `frames` pictures: the game's own picture (from `picture`) comes up out of black, so the
    // return from the cover is not a cut. Without a cover, nothing.
    void fadeOutCover(unsigned frames,std::function<DisplayFrame()> picture) {
        if(!covered_)return;
        if(!frames || !picture) {covered_=false;return;}
        fade_total_=fade_left_=frames;fade_picture_=std::move(picture);
    }
    // The saving icon (autosave, probe/autosave.h): a small memory card with "Saving..." at the picture's bottom right, over
    // the game's picture; it takes the place of the status text while it is shown.
    void setBadge(bool on) {badge_=on;}
    void present(const DisplayFrame& frame,const std::string& title) {
        if(closed_)return;
        if(!hwnd_)create();
        setTitle(title);
        if(presenter_) {showOnGpu(&frame,frame.width,frame.height);pump();return;}
        frame_=frame;
        InvalidateRect(hwnd_,nullptr,FALSE);UpdateWindow(hwnd_);
        pump();
    }
    // The renderer's last scanout (width x height), shown by the presenter.
    // The renderer's picture, presented no earlier than `at` (WindowPresenter::presentAt).
    void presentRendererAt(unsigned width,unsigned height,unsigned flip,std::chrono::steady_clock::time_point at) {
        if(menu_over_game_)return;
        if(presenter_)presenter_->presentAt(at);
        presentRenderer(width,height,flip);
    }
    void presentRenderer(unsigned width,unsigned height,unsigned flip) {
        if(closed_ || menu_over_game_)return;
        if(!presenter_)throw std::runtime_error("Viewer: the renderer's picture needs a GPU presenter");
        if(!hwnd_)create();
        setTitle("BT2 Recomp - frame "+std::to_string(flip));
        if(covered_ && fade_left_) {
            DisplayFrame frame=fade_picture_?fade_picture_():DisplayFrame{};
            if(frame.width && frame.height && frame.bgra.size()==std::size_t(frame.width)*frame.height) {
                const std::uint32_t visible=256u*(fade_total_-fade_left_+1)/fade_total_; // 0..256: how much of the picture shows through the black.
                for(auto& p:frame.bgra)p=0xFF000000u|((((p&0x00FF00FFu)*visible)>>8)&0x00FF00FFu)|((((p&0x0000FF00u)*visible)>>8)&0x0000FF00u);
                showOnGpu(&frame,frame.width,frame.height);
            } else showOnGpu(&cover_,cover_.width,cover_.height);
            if(--fade_left_==0) {covered_=false;fade_picture_=nullptr;}
        } else if(covered_)showOnGpu(&cover_,cover_.width,cover_.height);else showOnGpu(nullptr,width,height);
        pump();
    }
    // Fast forward or fast loading (WindowPresenter::freeRun).
    void setFreeRun(bool free_run) {if(presenter_)presenter_->freeRun(free_run);}
    void setPresenter(WindowPresenter* presenter) {presenter_=presenter;}
    bool gpuPresented() const {return presenter_!=nullptr;}
    // While the in-game menu runs with the game going on behind it (host/overlay.h, LiveOverlay), the game's own pictures are not shown:
    // the menu shows the picture kept under it.
    void setMenuOverGame(bool on) {menu_over_game_=on;}
    WindowPresenter::Stats presentStats() {return presenter_?presenter_->takeStats():WindowPresenter::Stats{};} // host/debug_log.h
    // The in-game menu `menu` (premultiplied, coverage in alpha; drawn at the client's size or smaller) over the renderer's picture
    // (picture_width x picture_height, placed as the game is shown): settings that change the picture on the GPU, such as the
    // edge filter, show through while the menu is open. False without a GPU presenter (the caller then draws the picture in).
    // `other_thread`: called from a thread that is not the window's (the live menu's drawing): the window is neither made, retitled nor pumped.
    bool presentOver(const DisplayFrame& menu,unsigned picture_width,unsigned picture_height,const std::string& title,bool other_thread=false) {
        if(closed_ || !presenter_ || !picture_width || !picture_height)return false;
        if(!hwnd_) {if(other_thread)return false;create();}
        if(!other_thread)setTitle(title);
        RECT client;GetClientRect(hwnd_,&client);
        if(client.right<=0 || client.bottom<=0) {if(!other_thread)pump();return true;} // Minimized.
        const bool shown=presenter_->showOver(hwnd_,placement(client.right,client.bottom,picture_width,picture_height),unsigned(client.right),unsigned(client.bottom),menu);
        if(!other_thread)pump();
        return shown;
    }
    unsigned long long presentedCount() const {return presenter_?presenter_->presentedCount():0;}
    void setScaling(Scaling scaling) {scaling_=scaling;}
    // Where the game's picture of width x height is shown in a client area of client_width x client_height (its shape on
    // screen: 16:9 in widescreen), as the window places it; the in-game menu draws the game behind it there, so opening
    // it does not change the picture's shape (the user, 2026-12-05).
    WindowPresenter::Rect pictureAt(unsigned client_width,unsigned client_height,unsigned width,unsigned height) const {
        return placement(LONG(client_width),LONG(client_height),width,height);
    }
    void setWidescreen(bool widescreen) {
        if(widescreen==widescreen_)return;
        widescreen_=widescreen;
        if(hwnd_)applyLayout();
    }
    void setStatus(std::string text) {status_=std::move(text);} // Drawn in the top left corner; empty for none.
    // The status line changed while no picture comes (the game waits): shown at once over the last picture.
    void showStatusNow(std::string text) {
        status_=std::move(text);
        if(presenter_ && hwnd_) {status_drawn_=status_;status_image_=drawStatus(status_);presenter_->showAgain(status_image_);}
        pump();
    }
    // The multiple of 640 x 448 nearest to the screen the window is on (the main screen before it
    // exists): the largest that fits, or one more when that is closer, which cuts a little off the
    // picture's edges.
    unsigned largestScale() const {
        MONITORINFO monitor{};monitor.cbSize=sizeof monitor;
        LONG width=GetSystemMetrics(SM_CXSCREEN),height=GetSystemMetrics(SM_CYSCREEN);
        if(hwnd_ && GetMonitorInfoA(chosenMonitor(),&monitor)) {width=monitor.rcMonitor.right-monitor.rcMonitor.left;height=monitor.rcMonitor.bottom-monitor.rcMonitor.top;}
        return nearestScale(width,height,LONG(pictureWidth(640,448)),448);
    }
    // The screens, in the system's order: their sizes (the "Display" setting lists them).
    static std::vector<std::pair<unsigned,unsigned>> screens() {
        std::vector<std::pair<unsigned,unsigned>> list;
        EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR,HDC,LPRECT r,LPARAM data){
            reinterpret_cast<std::vector<std::pair<unsigned,unsigned>>*>(data)->push_back({unsigned(r->right-r->left),unsigned(r->bottom-r->top)});return TRUE;},reinterpret_cast<LPARAM>(&list));
        return list;
    }
    // The screen the game uses: 0 the one the desktop chooses (where the window is), 1 and up the system's order.
    void setDisplay(unsigned display) {
        if(display==display_)return;
        display_=display;
        if(hwnd_)applyLayout();
    }
    // The window's size as a multiple of 640 x 448, or the whole screen without a border.
    void setLayout(unsigned scale,bool fullscreen,unsigned custom_width=0,unsigned custom_height=0) {
        if(scale==scale_ && fullscreen==fullscreen_ && custom_width==custom_width_ && custom_height==custom_height_)return;
        scale_=scale;fullscreen_=fullscreen;custom_width_=custom_width;custom_height_=custom_height;
        if(hwnd_)applyLayout();
    }
    // The height the picture takes in the window when it fills it at its proportions (the renderer picks
    // its scanout's resolution by it).
    unsigned fittedHeight() const {
        const auto [width,height]=clientSize();
        return std::min<unsigned>(height,unsigned(std::uint64_t(width)*448/pictureWidth(640,448)));
    }
    // The client area in pixels (640 x 448 times the scale before the window exists).
    std::pair<unsigned,unsigned> clientSize() const {
        RECT client{0,0,LONG(pictureWidth(640*scale_,448*scale_)),LONG(448*scale_)};
        if(custom_width_ && custom_height_)client={0,0,LONG(custom_width_),LONG(custom_height_)};
        if(hwnd_)GetClientRect(hwnd_,&client);
        return {unsigned(std::max<LONG>(client.right,1)),unsigned(std::max<LONG>(client.bottom,1))};
    }
    void pump() {
        MSG msg;
        while(PeekMessageA(&msg,nullptr,0,0,PM_REMOVE)) {TranslateMessage(&msg);DispatchMessageA(&msg);}
    }
    void waitUntilClosed() {
        MSG msg;
        while(hwnd_ && !closed_ && GetMessageA(&msg,nullptr,0,0)>0) {TranslateMessage(&msg);DispatchMessageA(&msg);}
    }
    bool closed() const {return closed_;}
    bool focused() const {return hwnd_ && GetForegroundWindow()==hwnd_;} // Input is taken only then.
    // Brings the window forward where Windows allows it, and flashes it in the taskbar until it has the focus (an online
    // battle connected while the player was in a chat).
    void attention() {
        if(!hwnd_ || focused())return;
        SetForegroundWindow(hwnd_);
        FLASHWINFO flash{sizeof flash,hwnd_,FLASHW_ALL|FLASHW_TIMERNOFG,0,0};FlashWindowEx(&flash);
    }
    bool opened() const {return hwnd_!=nullptr;}
    HWND handle() const {return hwnd_;} // For dialogs that belong to the window.
    // The launcher's window while the game runs (runtime/game/game_main.cpp): hidden once the game's window is up,
    // shown again when the player comes back to the launcher.
    void setVisible(bool visible) {
        if(!hwnd_)return;
        ShowWindow(hwnd_,visible?SW_SHOW:SW_HIDE);
        if(visible)SetForegroundWindow(hwnd_);
    }
    // The window's top left corner on the screen, for the next window to open in the same place.
    std::optional<POINT> position() const {
        RECT at;
        if(!hwnd_ || !GetWindowRect(hwnd_,&at))return std::nullopt;
        return POINT{at.left,at.top};
    }
private:
    Scaling scaling_;HWND hwnd_=nullptr;bool closed_=false;DisplayFrame frame_;
    unsigned scale_=2,custom_width_=0,custom_height_=0,display_=0;bool fullscreen_=false,widescreen_=false;std::string title_,status_;
    WindowPresenter* presenter_=nullptr;bool menu_over_game_=false;
    std::string status_drawn_;DisplayFrame status_image_; // The status text as a picture, for the presenter.
    bool badge_=false;DisplayFrame badge_image_;unsigned badge_unit_=0;
    unsigned fade_left_=0,fade_total_=1;std::function<DisplayFrame()> fade_picture_;
    bool covered_=false;DisplayFrame cover_; // setCovered: black at the game's size.
    void setTitle(const std::string& title) {if(title!=title_) {title_=title;SetWindowTextA(hwnd_,title.c_str());}}
    // Where a picture of width x height goes in a client area: in a window with integer scaling, whole
    // multiples of its shown size; otherwise (the whole screen, scaling off, or a picture larger than the
    // window) the largest size of its shown proportions that fits; centred.
    WindowPresenter::Rect placement(LONG client_width,LONG client_height,unsigned width,unsigned height) const {
        const LONG shown_width=LONG(pictureWidth(width,height)),shown_height=LONG(height);
        // In widescreen the width of a multiple is 16:9 of its height, so a super-sampled picture
        // (1280 x 896) fills the same window as the game's (640 x 448) at half the multiple.
        const int scale=int(client_height/shown_height);
        int w,h;
        if(scaling_==Scaling::Integer && !fullscreen_ && scale>=1 && LONG(pictureWidth(width,height))<=client_width) {
            int fitting=scale;
            while(fitting>1 && LONG(pictureWidth(width*fitting,height*fitting))>client_width)--fitting;
            w=int(pictureWidth(width*fitting,height*fitting));h=int(shown_height)*fitting;
        } else if(std::int64_t(client_width)*shown_height<=std::int64_t(client_height)*shown_width) {
            w=std::max(1,int(client_width));h=std::max(1,int(std::int64_t(client_width)*shown_height/shown_width));
        } else {
            h=std::max(1,int(client_height));w=std::max(1,int(std::int64_t(client_height)*shown_width/shown_height));
        }
        return {int(client_width-w)/2,int(client_height-h)/2,w,h};
    }
    void showOnGpu(const DisplayFrame* frame,unsigned width,unsigned height) {
        RECT client;GetClientRect(hwnd_,&client);
        if(client.right<=0 || client.bottom<=0 || !width || !height)return; // Minimized.
        auto at=placement(client.right,client.bottom,width,height);
        if(status_!=status_drawn_) {status_drawn_=status_;status_image_=drawStatus(status_);}
        // Whole multiples keep pixels as blocks; any other stretch (widescreen, scaling off) is filtered.
        bool smooth=at.width%int(width) || at.height%int(height);
        if(live_flags::smooth_filter.load()==1)smooth=true; // The setting "2D filtering: smooth".
        if(badge_) {
            const unsigned unit=std::max<unsigned>(unsigned(client.bottom)/28,16);
            if(badge_unit_!=unit || badge_image_.bgra.empty()) {badge_image_=drawBadge(unit);badge_unit_=unit;}
            const int margin=int(unit)/2;
            presenter_->show(hwnd_,frame,at,unsigned(client.right),unsigned(client.bottom),smooth,status_image_,
                {at.x+6,at.y+4,int(status_image_.width),int(status_image_.height)},badge_image_,
                {at.x+at.width-int(badge_image_.width)-margin,at.y+at.height-int(badge_image_.height)-margin,int(badge_image_.width),int(badge_image_.height)});
            return;
        }
        presenter_->show(hwnd_,frame,at,unsigned(client.right),unsigned(client.bottom),smooth,status_image_,
            {at.x+6,at.y+4,int(status_image_.width),int(status_image_.height)});
    }
    // The saving icon as a picture: a memory card outline and the word "Saving...", white on dark blue.
    static DisplayFrame drawBadge(unsigned unit) {
        DisplayFrame image;
        const int width=int(unit)*5,height=int(unit)*3/2,u=int(unit);
        HDC screen=GetDC(nullptr);HDC dc=CreateCompatibleDC(screen);ReleaseDC(nullptr,screen);
        BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(bi.bmiHeader);bi.bmiHeader.biWidth=width;bi.bmiHeader.biHeight=-height;
        bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
        void* bits=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!bitmap) {DeleteDC(dc);return image;}
        const auto old=SelectObject(dc,bitmap);
        HBRUSH back=CreateSolidBrush(RGB(16,22,44));RECT all{0,0,width,height};FillRect(dc,&all,back);DeleteObject(back);
        HPEN edge=CreatePen(PS_SOLID,std::max(u/12,1),RGB(232,150,46));HPEN oldpen=HPEN(SelectObject(dc,edge));HBRUSH none=HBRUSH(GetStockObject(NULL_BRUSH));HBRUSH oldbrush=HBRUSH(SelectObject(dc,none));
        Rectangle(dc,0,0,width,height); // The icon's frame.
        // The memory card: a rectangle with a cut corner and a label.
        const int cx=u/3,cy=u/4,cw=u*6/5,ch=height-u/2;
        POINT card[5]={{cx,cy},{cx+cw-u/3,cy},{cx+cw,cy+u/3},{cx+cw,cy+ch},{cx,cy+ch}};
        HPEN white=CreatePen(PS_SOLID,std::max(u/14,1),RGB(240,242,248));SelectObject(dc,white);
        Polygon(dc,card,5);
        Rectangle(dc,cx+u/5,cy+ch/2,cx+cw-u/5,cy+ch-u/6);
        SelectObject(dc,oldpen);SelectObject(dc,oldbrush);DeleteObject(edge);DeleteObject(white);
        HFONT font=CreateFontA(-u*7/10,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,"Segoe UI");
        const auto oldfont=SelectObject(dc,font);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(244,246,252));
        const char* label="Saving...";SIZE size{};GetTextExtentPoint32A(dc,label,int(std::strlen(label)),&size);
        TextOutA(dc,cx+cw+u/2,(height-size.cy)/2,label,int(std::strlen(label)));GdiFlush();
        SelectObject(dc,oldfont);DeleteObject(font);
        image.width=unsigned(width);image.height=unsigned(height);
        const auto* pixels=static_cast<const std::uint32_t*>(bits);
        image.bgra.assign(pixels,pixels+std::size_t(width)*height);
        for(auto& p:image.bgra)p|=0xFF000000u;
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
        return image;
    }
    // The status text as the GDI path draws it (yellow on black), as a picture.
    static DisplayFrame drawStatus(const std::string& text) {
        DisplayFrame image;
        if(text.empty())return image;
        HDC screen=GetDC(nullptr);HDC dc=CreateCompatibleDC(screen);ReleaseDC(nullptr,screen);
        SIZE size{};GetTextExtentPoint32A(dc,text.c_str(),int(text.size()),&size);
        BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(bi.bmiHeader);bi.bmiHeader.biWidth=std::max<LONG>(size.cx,1);
        bi.bmiHeader.biHeight=-std::max<LONG>(size.cy,1);bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
        void* bits=nullptr;HBITMAP bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!bitmap) {DeleteDC(dc);return image;}
        const auto old=SelectObject(dc,bitmap);
        SetBkMode(dc,OPAQUE);SetBkColor(dc,RGB(0,0,0));SetTextColor(dc,RGB(255,255,0));
        TextOutA(dc,0,0,text.c_str(),int(text.size()));GdiFlush();
        image.width=unsigned(bi.bmiHeader.biWidth);image.height=unsigned(-bi.bmiHeader.biHeight);
        const auto* pixels=static_cast<const std::uint32_t*>(bits);
        image.bgra.assign(pixels,pixels+std::size_t(image.width)*image.height);
        for(auto& p:image.bgra)p|=0xFF000000u;
        SelectObject(dc,old);DeleteObject(bitmap);DeleteDC(dc);
        return image;
    }
    // The shown width of a picture: its own (one pixel for one pixel at scale 1), or 16:9 of its height.
    unsigned pictureWidth(unsigned width,unsigned height) const {return widescreen_?(height*16+4)/9:width;}
    static unsigned nearestScale(LONG width,LONG height,LONG picture_width,LONG picture_height) {
        // The tighter of the two directions, rounded to the nearest whole number.
        const bool by_width=std::int64_t(width)*picture_height<=std::int64_t(height)*picture_width;
        const LONG have=by_width?width:height,unit=by_width?picture_width:picture_height;
        return unsigned(std::max<LONG>(1,(have+unit/2)/unit));
    }
    HMONITOR chosenMonitor() const {
        if(display_) {
            struct Search {unsigned wanted,seen;HMONITOR found;} search{display_,0,nullptr};
            EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR monitor,HDC,LPRECT,LPARAM data){
                auto& s=*reinterpret_cast<Search*>(data);if(++s.seen==s.wanted){s.found=monitor;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(&search));
            if(search.found)return search.found;
        }
        return MonitorFromWindow(hwnd_,MONITOR_DEFAULTTONEAREST);
    }
    void applyLayout() {
        if(fullscreen_) {
            MONITORINFO monitor{};monitor.cbSize=sizeof monitor;GetMonitorInfoA(chosenMonitor(),&monitor);
            SetWindowLongPtrA(hwnd_,GWL_STYLE,WS_POPUP|WS_VISIBLE);
            SetWindowPos(hwnd_,HWND_TOP,monitor.rcMonitor.left,monitor.rcMonitor.top,monitor.rcMonitor.right-monitor.rcMonitor.left,
                monitor.rcMonitor.bottom-monitor.rcMonitor.top,SWP_FRAMECHANGED);
        } else {
            RECT r{0,0,LONG(pictureWidth(640*scale_,448*scale_)),LONG(448*scale_)};
            if(custom_width_ && custom_height_)r={0,0,LONG(custom_width_),LONG(custom_height_)}; // A size from the list of resolutions.
            AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
            SetWindowLongPtrA(hwnd_,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);
            RECT at;GetWindowRect(hwnd_,&at);
            if(display_) { // On the chosen screen: at its corner, when the window is not on it.
                MONITORINFO monitor{};monitor.cbSize=sizeof monitor;
                if(GetMonitorInfoA(chosenMonitor(),&monitor) && MonitorFromWindow(hwnd_,MONITOR_DEFAULTTONEAREST)!=chosenMonitor()) {at.left=monitor.rcMonitor.left+40;at.top=monitor.rcMonitor.top+40;}
            }
            SetWindowPos(hwnd_,HWND_TOP,display_?at.left:std::max<LONG>(at.left,0),display_?at.top:std::max<LONG>(at.top,0),r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED);
        }
    }
    void create() {
        SetProcessDPIAware(); // One picture pixel is a whole number of screen pixels; the system does not rescale the window.
        WNDCLASSA wc{};wc.lpfnWndProc=&ViewerWindow::proc;wc.hInstance=GetModuleHandleA(nullptr);
        wc.lpszClassName="BT2RecompViewer";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
        wc.hIcon=LoadIconA(wc.hInstance,MAKEINTRESOURCEA(1)); // The program's icon (runtime/game/*.rc), none in tools.
        RegisterClassA(&wc);
        RECT r{0,0,LONG(pictureWidth(640*scale_,448*scale_)),LONG(448*scale_)};AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,FALSE);
        // BT2_WINDOW_AT=<x>,<y>: where the launcher's window was, so the game's opens in its place (and on its screen,
        // which a fullscreen window then fills): one window from the launcher to the game.
        int x=CW_USEDEFAULT,y=CW_USEDEFAULT;
        if(const char* at=std::getenv("BT2_WINDOW_AT")) {int ax=0,ay=0;if(std::sscanf(at,"%d,%d",&ax,&ay)==2) {x=ax;y=ay;}}
        hwnd_=CreateWindowA(wc.lpszClassName,"BT2 Recomp",WS_OVERLAPPEDWINDOW|WS_VISIBLE,x,y,
            r.right-r.left,r.bottom-r.top,nullptr,nullptr,wc.hInstance,this);
        if(!hwnd_)throw std::runtime_error("Viewer window creation failed");
        SetWindowLongPtrA(hwnd_,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(this));
        if(fullscreen_)applyLayout();
    }
    void paint(HDC dc) {
        if(presenter_)return; // The presenter draws the window.
        RECT client;GetClientRect(hwnd_,&client);
        if(frame_.bgra.empty()) {FillRect(dc,&client,static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));return;}
        BITMAPINFO bi{};bi.bmiHeader.biSize=sizeof(bi.bmiHeader);bi.bmiHeader.biWidth=LONG(frame_.width);
        bi.bmiHeader.biHeight=-LONG(frame_.height);bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;bi.bmiHeader.biCompression=BI_RGB;
        // The picture keeps its shape in every window: whole multiples of its size, or the largest
        // size of the same proportions that fits; the rest of the window is black.
        const auto at=placement(client.right,client.bottom,frame_.width,frame_.height);
        const int x=at.x,y=at.y,w=at.width,h=at.height;
        // Black only the borders around the frame: clearing the whole client area first made every
        // presented frame flash black briefly (flicker).
        const auto black=static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        const RECT borders[4]={{0,0,client.right,y},{0,y+h,client.right,client.bottom},{0,y,x,y+h},{x+w,y,client.right,y+h}};
        for(const auto& border:borders)if(border.right>border.left && border.bottom>border.top)FillRect(dc,&border,black);
        // Pixels are copied, also where the stretch is not a whole multiple (widescreen, scaling off):
        // GDI's filtered stretch (HALFTONE) took about 12 ms per picture at 1592 x 896.
        SetStretchBltMode(dc,COLORONCOLOR);
        StretchDIBits(dc,x,y,w,h,0,0,int(frame_.width),int(frame_.height),frame_.bgra.data(),&bi,DIB_RGB_COLORS,SRCCOPY);
        if(!status_.empty()) {
            SetBkMode(dc,OPAQUE);SetBkColor(dc,RGB(0,0,0));SetTextColor(dc,RGB(255,255,0));
            TextOutA(dc,x+6,y+4,status_.c_str(),int(status_.size()));
        }
    }
    static LRESULT CALLBACK proc(HWND hwnd,UINT message,WPARAM w,LPARAM l) {
        auto* self=reinterpret_cast<ViewerWindow*>(GetWindowLongPtrA(hwnd,GWLP_USERDATA));
        switch(message) {
        case WM_PAINT: {PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);if(self)self->paint(dc);EndPaint(hwnd,&ps);return 0;}
        case WM_ERASEBKGND: return 1;
        case WM_GETMINMAXINFO: { // A window may be larger than the screen (a size chosen as a multiple).
            auto* limits=reinterpret_cast<MINMAXINFO*>(l);limits->ptMaxTrackSize.x=limits->ptMaxTrackSize.y=32000;return 0;
        }
        case WM_CLOSE: if(self)self->closed_=true;DestroyWindow(hwnd);return 0;
        case WM_DESTROY: if(self)self->hwnd_=nullptr;return 0;
        default: return DefWindowProcA(hwnd,message,w,l);
        }
    }
};
#endif
