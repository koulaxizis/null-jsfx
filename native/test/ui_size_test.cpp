/*
 * NULL JSFX - checks that a CLAP plugin's window opens again at the size the user gave it
 * (issue #427, 2026-12-28).
 * Copyright (C) 2026 Christos Koulaxizis / NULL JSFX
 * SPDX-License-Identifier: MIT
 *
 * usage: ui_size_test <plugin.clap>
 *        ui_size_test --vst3 <plugin.so inside the .vst3 bundle>
 *
 * DPF deletes the interface when the host closes the plugin window and builds a new one at the
 * default size when it opens again, so a window the user had made bigger came back small, in
 * REAPER and every other host (VST3 and CLAP alike). NullUI now keeps the size in the plugin
 * instance (native/common/NullWindowSize.hpp) and starts the next interface at it.
 *
 * A stand-in host (X11, embedded, as REAPER on Linux) opens the window of instance A, reads the
 * default size, makes it 1.5 times bigger with gui.set_size, closes it (gui.destroy) and opens it
 * again. The new window must report the bigger size through gui.get_size and must have asked the
 * host for it with request_resize (a CLAP host asks get_size before the interface exists and gets
 * the default). A second instance B, never resized, must still open at the default size: the
 * size belongs to an instance, not to the plugin. Then A's window opens a third time at 2x set
 * before the close, to check a second change is kept too.
 *
 * --vst3 runs the same steps through the VST3 edit controller's view (IPlugView, an IPlugFrame
 * with the Linux IRunLoop): the host resizes with on_size, closes with removed, opens a new view
 * with create_view, asks get_size before attached (as REAPER does) and must then get a
 * resize_view to the kept size from the plugin.
 * Exit code 0 when all hold, 77 (skipped) without an X display or a GUI.
 */

#include <clap/entry.h>
#include <clap/ext/gui.h>
#include <clap/ext/timer-support.h>
#include <clap/plugin-factory.h>
#include <clap/plugin.h>

#include "travesty/base.h"
#include "travesty/component.h"
#include "travesty/edit_controller.h"
#include "travesty/factory.h"
#include "travesty/host.h"
#include "travesty/view.h"

#include <X11/Xlib.h>
#include <dlfcn.h>
#include <unistd.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

struct Timer { clap_id id; const clap_plugin_t* plugin; };
static std::vector<Timer> gTimers;
static clap_id gNextTimer = 1;
static const clap_plugin_t* gCurrent = nullptr;  // the instance whose gui calls come in now
static uint32_t gReqW = 0, gReqH = 0;            // the last request_resize

static bool hostRegisterTimer(const clap_host_t*, uint32_t, clap_id* id)
{
    *id = gNextTimer++;
    gTimers.push_back({ *id, gCurrent });
    return true;
}
static bool hostUnregisterTimer(const clap_host_t*, clap_id id)
{
    for (size_t i = 0; i < gTimers.size(); ++i)
        if (gTimers[i].id == id)
        {
            gTimers.erase(gTimers.begin() + long(i));
            return true;
        }
    return false;
}
static const clap_host_timer_support_t kTimer = { hostRegisterTimer, hostUnregisterTimer };

static void hostResizeHintsChanged(const clap_host_t*) {}
static bool hostRequestResize(const clap_host_t*, uint32_t w, uint32_t h)
{
    gReqW = w;
    gReqH = h;
    return true;
}
static bool hostRequestShow(const clap_host_t*) { return true; }
static bool hostRequestHide(const clap_host_t*) { return true; }
static void hostClosed(const clap_host_t*, bool) {}
static const clap_host_gui_t kGui = { hostResizeHintsChanged, hostRequestResize, hostRequestShow, hostRequestHide, hostClosed };

static const void* hostGetExtension(const clap_host_t*, const char* id)
{
    if (std::strcmp(id, CLAP_EXT_TIMER_SUPPORT) == 0)
        return &kTimer;
    if (std::strcmp(id, CLAP_EXT_GUI) == 0)
        return &kGui;
    return nullptr;
}
static void hostNoop(const clap_host_t*) {}

static const clap_host_t kHost = {
    CLAP_VERSION, nullptr, "null-jsfx-ui-size-test", "NULL JSFX", "https://nulljsfx.tech", "1.0",
    hostGetExtension, hostNoop, hostNoop, hostNoop,
};

static Display* gDisplay = nullptr;
static Window gParent = 0;

// let the interface run for a while: X events and the plugin's timers, as a host's main loop
static void pump(int rounds = 30)
{
    for (int r = 0; r < rounds; ++r)
    {
        while (XPending(gDisplay) > 0)
        {
            XEvent ev;
            XNextEvent(gDisplay, &ev);
        }
        const std::vector<Timer> timers = gTimers;
        for (const Timer& t : timers)
        {
            const auto* ts = static_cast<const clap_plugin_timer_support_t*>(t.plugin->get_extension(t.plugin, CLAP_EXT_TIMER_SUPPORT));
            if (ts != nullptr)
                ts->on_timer(t.plugin, t.id);
        }
        XSync(gDisplay, False);
        usleep(5000);
    }
}

// open the window embedded in the stand-in host's window; false when the plugin has no X11 GUI
static bool openGui(const clap_plugin_t* p, const clap_plugin_gui_t* gui)
{
    gCurrent = p;
    if (!gui->is_api_supported(p, CLAP_WINDOW_API_X11, false) || !gui->create(p, CLAP_WINDOW_API_X11, false))
        return false;
    gui->set_scale(p, 1.0);
    uint32_t w = 0, h = 0;
    gui->get_size(p, &w, &h);  // as a host does before set_parent: DPF answers the default size here
    clap_window_t win = {};
    win.api = CLAP_WINDOW_API_X11;
    win.x11 = gParent;
    if (!gui->set_parent(p, &win))
        return false;
    gui->show(p);
    pump();
    return true;
}

static void closeGui(const clap_plugin_t* p, const clap_plugin_gui_t* gui)
{
    gCurrent = p;
    gui->hide(p);
    gui->destroy(p);
    pump(5);
}

static bool sizeIs(const clap_plugin_t* p, const clap_plugin_gui_t* gui, uint32_t w, uint32_t h, const char* what)
{
    uint32_t gw = 0, gh = 0;
    gui->get_size(p, &gw, &gh);
    const bool ok = gw == w && gh == h;
    std::printf("%s: %ux%u (expected %ux%u) %s\n", what, gw, gh, w, h, ok ? "ok" : "FAIL");
    return ok;
}

// ---- VST3 ---------------------------------------------------------------------------------------

namespace vst3 {

struct Timer { v3_timer_handler** h; };
struct Fd { v3_event_handler** h; int fd; };
static std::vector<Timer> gTimers;
static std::vector<Fd> gFds;
static v3_plugin_view** gView = nullptr; // the open view
static int32_t gReqW = 0, gReqH = 0;     // the last resize_view

static uint32_t V3_API one(void*) { return 1; }

struct RunLoop {
    const v3_run_loop_cpp* vtbl;
    static v3_result V3_API query(void* self, const v3_tuid iid, void** obj)
    {
        if (v3_tuid_match(iid, v3_funknown_iid) || v3_tuid_match(iid, v3_run_loop_iid)) { *obj = self; return V3_OK; }
        *obj = nullptr;
        return V3_NO_INTERFACE;
    }
    static v3_result V3_API regFd(void*, v3_event_handler** h, int fd) { gFds.push_back({ h, fd }); return V3_OK; }
    static v3_result V3_API unregFd(void*, v3_event_handler** h)
    {
        for (size_t i = 0; i < gFds.size(); ++i)
            if (gFds[i].h == h) { gFds.erase(gFds.begin() + long(i)); return V3_OK; }
        return V3_INVALID_ARG;
    }
    static v3_result V3_API regTimer(void*, v3_timer_handler** h, uint64_t) { gTimers.push_back({ h }); return V3_OK; }
    static v3_result V3_API unregTimer(void*, v3_timer_handler** h)
    {
        for (size_t i = 0; i < gTimers.size(); ++i)
            if (gTimers[i].h == h) { gTimers.erase(gTimers.begin() + long(i)); return V3_OK; }
        return V3_INVALID_ARG;
    }
    RunLoop()
    {
        static v3_run_loop_cpp k;
        k.query_interface = query; k.ref = one; k.unref = one;
        k.loop.register_event_handler = regFd; k.loop.unregister_event_handler = unregFd;
        k.loop.register_timer = regTimer; k.loop.unregister_timer = unregTimer;
        vtbl = &k;
    }
};
static RunLoop gRunLoop;

static v3_plugin_view_cpp* V(v3_plugin_view** v) { return *reinterpret_cast<v3_plugin_view_cpp**>(v); }

struct Frame {
    const v3_plugin_frame_cpp* vtbl;
    static v3_result V3_API query(void* self, const v3_tuid iid, void** obj)
    {
        if (v3_tuid_match(iid, v3_funknown_iid) || v3_tuid_match(iid, v3_plugin_frame_iid)) { *obj = self; return V3_OK; }
        if (v3_tuid_match(iid, v3_run_loop_iid)) { *obj = &gRunLoop; return V3_OK; }
        *obj = nullptr;
        return V3_NO_INTERFACE;
    }
    // the plugin asks for a size: a host grants it and sets it with on_size
    static v3_result V3_API resize(void*, v3_plugin_view** view, v3_view_rect* r)
    {
        gReqW = r->right - r->left;
        gReqH = r->bottom - r->top;
        return V(view)->view.on_size(view, r);
    }
    Frame()
    {
        static v3_plugin_frame_cpp k;
        k.query_interface = query; k.ref = one; k.unref = one;
        k.frame.resize_view = resize;
        vtbl = &k;
    }
};
static Frame gFrame;

static void pump(int rounds = 30)
{
    for (int r = 0; r < rounds; ++r)
    {
        while (XPending(gDisplay) > 0)
        {
            XEvent ev;
            XNextEvent(gDisplay, &ev);
        }
        const std::vector<Fd> fds = gFds;
        for (const Fd& f : fds)
            (*reinterpret_cast<v3_event_handler_cpp**>(f.h))->handler.on_fd_is_set(f.h, f.fd);
        const std::vector<Timer> timers = gTimers;
        for (const Timer& t : timers)
            (*reinterpret_cast<v3_timer_handler_cpp**>(t.h))->timer.on_timer(t.h);
        XSync(gDisplay, False);
        usleep(5000);
    }
}

// a host application: DPF's controller makes no view without one
struct HostApp {
    const v3_host_application_cpp* vtbl;
    static v3_result V3_API query(void* self, const v3_tuid iid, void** obj)
    {
        if (v3_tuid_match(iid, v3_funknown_iid) || v3_tuid_match(iid, v3_host_application_iid)) { *obj = self; return V3_OK; }
        *obj = nullptr;
        return V3_NO_INTERFACE;
    }
    static v3_result V3_API name(void*, v3_str_128 n)
    {
        const char* s = "ui_size_test";
        int i = 0;
        for (; s[i] != '\0'; ++i)
            n[i] = int16_t(s[i]);
        n[i] = 0;
        return V3_OK;
    }
    static v3_result V3_API create(void*, v3_tuid, v3_tuid, void** obj) { *obj = nullptr; return V3_NOT_IMPLEMENTED; }
    HostApp()
    {
        static v3_host_application_cpp k;
        k.query_interface = query; k.ref = one; k.unref = one;
        k.app.get_name = name; k.app.create_instance = create;
        vtbl = &k;
    }
};
static HostApp gHostApp;

struct Instance {
    v3_component** comp = nullptr;
    v3_edit_controller** ctrl = nullptr;
    v3_edit_controller_cpp* E() const { return *reinterpret_cast<v3_edit_controller_cpp**>(ctrl); }

    bool create(v3_plugin_factory** factory, const v3_tuid cid)
    {
        auto* F = *reinterpret_cast<v3_plugin_factory_cpp**>(factory);
        if (F->v1.create_instance(factory, cid, v3_component_iid, reinterpret_cast<void**>(&comp)) != V3_OK || !comp)
            return false;
        auto* C = *reinterpret_cast<v3_component_cpp**>(comp);
        if (C->base.initialize(comp, reinterpret_cast<v3_funknown**>(&gHostApp)) != V3_OK)
            return false;
        C->query_interface(comp, v3_edit_controller_iid, reinterpret_cast<void**>(&ctrl));
        return ctrl && E()->base.initialize(ctrl, reinterpret_cast<v3_funknown**>(&gHostApp)) == V3_OK;
    }
};

// a new view, its size asked before it is attached (as REAPER does), attached to the host window
static bool open(Instance& in)
{
    gView = in.E()->ctrl.create_view(in.ctrl, "editor");
    if (gView == nullptr)
        return false;
    V(gView)->view.set_frame(gView, reinterpret_cast<v3_plugin_frame**>(&gFrame));
    v3_view_rect r {};
    V(gView)->view.get_size(gView, &r);
    if (V(gView)->view.attached(gView, reinterpret_cast<void*>(gParent), V3_VIEW_PLATFORM_TYPE_X11) != V3_OK)
        return false;
    pump();
    return true;
}

static void close()
{
    V(gView)->view.removed(gView);
    V(gView)->unref(gView);
    gView = nullptr;
    pump(5);
}

static bool sizeIs(int32_t w, int32_t h, const char* what)
{
    v3_view_rect r {};
    V(gView)->view.get_size(gView, &r);
    const int32_t gw = r.right - r.left, gh = r.bottom - r.top;
    const bool ok = gw == w && gh == h;
    std::printf("%s: %dx%d (expected %dx%d) %s\n", what, gw, gh, w, h, ok ? "ok" : "FAIL");
    return ok;
}

// the user drags the host's window: the host sets the size with on_size
static void userResize(int32_t w, int32_t h)
{
    v3_view_rect r { 0, 0, w, h };
    V(gView)->view.on_size(gView, &r);
    pump();
}

static int check(const char* path)
{
    void* lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) { std::fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }
    if (auto entry = reinterpret_cast<bool (*)(void*)>(dlsym(lib, "ModuleEntry")))
        entry(lib);
    auto getFactory = reinterpret_cast<v3_plugin_factory** (*)()>(dlsym(lib, "GetPluginFactory"));
    if (!getFactory) { std::fprintf(stderr, "no GetPluginFactory\n"); return 2; }
    v3_plugin_factory** factory = getFactory();
    auto* F = *reinterpret_cast<v3_plugin_factory_cpp**>(factory);
    v3_tuid cid {};
    bool found = false;
    for (int32_t k = 0; k < F->v1.num_classes(factory) && !found; ++k)
    {
        v3_class_info info {};
        F->v1.get_class_info(factory, k, &info);
        if (std::strcmp(info.category, "Audio Module Class") == 0) { std::memcpy(cid, info.class_id, sizeof(v3_tuid)); found = true; }
    }
    Instance a, b;
    if (!found || !a.create(factory, cid) || !b.create(factory, cid)) { std::fprintf(stderr, "cannot create the plugin\n"); return 2; }

    bool ok = true;
    if (!open(a)) { std::printf("no X11 view: skipped\n"); return 77; }
    v3_view_rect r {};
    V(gView)->view.get_size(gView, &r);
    const int32_t dw = r.right, dh = r.bottom;
    std::printf("default: %dx%d\n", dw, dh);
    userResize(dw * 3 / 2, dh * 3 / 2);
    ok &= sizeIs(dw * 3 / 2, dh * 3 / 2, "A resized");
    close();

    gReqW = gReqH = 0;
    if (!open(a)) return 1;
    ok &= sizeIs(dw * 3 / 2, dh * 3 / 2, "A reopened");
    const bool asked = gReqW == dw * 3 / 2 && gReqH == dh * 3 / 2;
    std::printf("A asked the host for %dx%d %s\n", gReqW, gReqH, asked ? "ok" : "FAIL");
    ok &= asked;
    userResize(dw * 2, dh * 2);
    close();
    if (!open(a)) return 1;
    ok &= sizeIs(dw * 2, dh * 2, "A reopened after 2x");
    close();

    if (!open(b)) return 1;
    ok &= sizeIs(dw, dh, "B (never resized)");
    close();

    std::printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}

} // namespace vst3

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: ui_size_test <plugin.clap> | --vst3 <plugin.so>\n");
        return 2;
    }
    if (std::getenv("DISPLAY") == nullptr || (gDisplay = XOpenDisplay(nullptr)) == nullptr)
    {
        std::printf("no X display: skipped\n");
        return 77;
    }
    gParent = XCreateSimpleWindow(gDisplay, DefaultRootWindow(gDisplay), 0, 0, 2400, 1800, 0, 0, 0);
    XMapWindow(gDisplay, gParent);
    XSync(gDisplay, False);
    if (std::strcmp(argv[1], "--vst3") == 0)
        return argc > 2 ? vst3::check(argv[2]) : 2;

    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (lib == nullptr)
    {
        std::fprintf(stderr, "%s\n", dlerror());
        return 2;
    }
    const auto* entry = static_cast<const clap_plugin_entry_t*>(dlsym(lib, "clap_entry"));
    if (entry == nullptr || !entry->init(argv[1]))
        return 2;
    const auto* factory = static_cast<const clap_plugin_factory_t*>(entry->get_factory(CLAP_PLUGIN_FACTORY_ID));
    const clap_plugin_descriptor_t* desc = factory->get_plugin_descriptor(factory, 0);

    const clap_plugin_t* a = factory->create_plugin(factory, &kHost, desc->id);
    const clap_plugin_t* b = factory->create_plugin(factory, &kHost, desc->id);
    if (a == nullptr || b == nullptr || !a->init(a) || !b->init(b))
        return 2;
    const auto* gui = static_cast<const clap_plugin_gui_t*>(a->get_extension(a, CLAP_EXT_GUI));
    if (gui == nullptr)
    {
        std::printf("no GUI: skipped\n");
        return 77;
    }

    bool ok = true;
    if (!openGui(a, gui))
    {
        std::printf("no X11 GUI: skipped\n");
        return 77;
    }
    uint32_t dw = 0, dh = 0;
    gui->get_size(a, &dw, &dh);
    std::printf("default: %ux%u\n", dw, dh);

    // the user makes the window 1.5 times bigger, then closes it
    const uint32_t w15 = dw * 3 / 2, h15 = dh * 3 / 2;
    gui->set_size(a, w15, h15);
    pump();
    ok &= sizeIs(a, gui, w15, h15, "A resized");
    closeGui(a, gui);

    // opened again: the bigger size, and the host was asked for it
    gReqW = gReqH = 0;
    if (!openGui(a, gui))
        return 1;
    ok &= sizeIs(a, gui, w15, h15, "A reopened");
    const bool asked = gReqW == w15 && gReqH == h15;
    std::printf("A asked the host for %ux%u %s\n", gReqW, gReqH, asked ? "ok" : "FAIL");
    ok &= asked;

    // a second change is kept too
    gui->set_size(a, dw * 2, dh * 2);
    pump();
    closeGui(a, gui);
    if (!openGui(a, gui))
        return 1;
    ok &= sizeIs(a, gui, dw * 2, dh * 2, "A reopened after 2x");
    closeGui(a, gui);

    // another instance, never resized, opens at the default
    gReqW = gReqH = 0;
    if (!openGui(b, gui))
        return 1;
    ok &= sizeIs(b, gui, dw, dh, "B (never resized)");
    const bool quiet = gReqW == 0 && gReqH == 0;
    std::printf("B asked the host for nothing %s\n", quiet ? "ok" : "FAIL");
    ok &= quiet;
    closeGui(b, gui);

    a->destroy(a);
    b->destroy(b);
    entry->deinit();
    XDestroyWindow(gDisplay, gParent);
    XCloseDisplay(gDisplay);
    std::printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
