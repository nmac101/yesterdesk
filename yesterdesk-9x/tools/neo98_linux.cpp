// SPDX-License-Identifier: GPL-2.0-or-later
// The existing host adapter inspects the runtime's host service methods.
#define private public
#include "../src/x86_app.h"
#undef private
#include "../src/usb_keys.h"
#include "host_audio.h"
#include "host_clipboard_linux.h"
#include "host_gpu.h"
#include "host_input_linux.h"
#include "host_menu_linux.h"
#include "host_mouse_buttons.h"
#include "host_scroll_linux.h"
#include "host_seamless_linux.h"
#include "host_tray_linux.h"
#include "host_canvas_linux.h"
#include "host_desktop_linux.h"
#include "../../yesterdesk-shared/screen/monitor_mode.h"
#include "host_settings_linux.h"
#include "guest_screen_scale.h"
#include "linux_session.h"
#include "../src/neo98_touch_abi.h"
#include "host_pause_mark.h"
#include "host_setup_linux.h"
#include "host_soundfont.h"
#include "host_devices/service.h"
#include "host_hang.h"
#include "host_pacing.h"
#include <algorithm>
#include <sys/resource.h>
#include "host_input_dump.h"
#include <cerrno>
#include <filesystem>
#include <map>
#include <thread>
namespace
{
volatile sig_atomic_t interrupted = 0;
// SIGTERM and SIGHUP end the host in order, as a quit from the menu does and
// as the macOS host ends on them (SDL_QUIT): exit code 0. SIGINT (Ctrl+C in a
// terminal) stays an interruption with 130.
volatile sig_atomic_t quit_requested = 0;
// The guest holds the mouse, as on the Mac (tools/neo98_host.cpp, MouseHold):
// a pointer clip smaller than the screen, the system mouse of DirectInput
// taken exclusively, or a program that puts the pointer back after every
// movement (four SetCursorPos within a second, the last of them not three
// seconds ago). A pause lets such a mouse go and takes it back when it ends.
struct MouseHold
{
    std::chrono::steady_clock::time_point warps[4]{};
    unsigned next = 0;
    bool released = false;
    unsigned released_for = 0; // the foreground window at that moment
    bool released_clip = false; // a pointer clip held it
    int shown = 0;             // 0 free, 1 held, 2 let go
};
MouseHold mouse_hold;
// Where the guest's pointer stands in canvas pixels, as the last motion or
// SetCursorPos put it.
int last_mouse_x = -1, last_mouse_y = -1;
// NEO98_POINTER_TRACE=1 prints each warp of the pointer for a guest.
const bool pointer_trace = getenv("NEO98_POINTER_TRACE") && *getenv("NEO98_POINTER_TRACE") == '1';
// The mouse of the input script (hand=, press=, release=) in SDL's events.
constexpr Uint32 ScriptMouse = 0x5c51;
bool MouseRecentres()
{
    if (mouse_hold.next < 4) return false;
    const auto oldest = mouse_hold.warps[mouse_hold.next & 3], newest = mouse_hold.warps[(mouse_hold.next + 3) & 3];
    return newest - oldest < std::chrono::seconds(1) && std::chrono::steady_clock::now() - newest < std::chrono::seconds(3);
}
bool MouseHeld()
{
    if (X86::Application::DinputMouseExclusive()) return true;
    if (User::PointerClipActive())
    {
        Gdi::RECT clip{};
        int sw = 0, sh = 0, depth = 0;
        User::ScreenMode(sw, sh, depth);
        if (User::PointerClip(&clip) && (clip.right - clip.left < sw || clip.bottom - clip.top < sh)) return true;
    }
    return MouseRecentres();
}
bool MouseRelease(const char *why)
{
    if (mouse_hold.released || !MouseHeld()) return false;
    mouse_hold.released = true;
    mouse_hold.released_for = User::GetForegroundWindow();
    mouse_hold.released_clip = User::PointerClipActive();
    printf("NEO98 HOST mouse released (%s)\n", why);
    fflush(stdout);
    return true;
}
void MouseCapture(const char *why)
{
    if (!mouse_hold.released) return;
    mouse_hold.released = false;
    printf("NEO98 HOST mouse captured (%s)\n", why);
    fflush(stdout);
}
void ServeMouseHold()
{
    // The program that held the mouse is gone: nothing is left to take back.
    if (mouse_hold.released && mouse_hold.released_for && !User::IsWindow(mouse_hold.released_for) && !MouseHeld())
        MouseCapture("the window that held it is gone");
    if (mouse_hold.released && mouse_hold.released_clip && !MouseHeld()) MouseCapture("the pointer clip is gone");
    const int now = mouse_hold.released ? 2 : MouseHeld() ? 1 : 0;
    if (now == mouse_hold.shown) return;
    mouse_hold.shown = now;
    printf("NEO98 HOST mouse hold=%d released=%d\n", now ? 1 : 0, now == 2 ? 1 : 0);
    fflush(stdout);
}
volatile sig_atomic_t dump_requested = 0;
void Signal(int)
{
    interrupted = 1;
}
void QuitSignal(int)
{
    quit_requested = 1;
}
void DumpSignal(int)
{
    dump_requested = 1;
}
void DescribeProcess(X86::Application &app, unsigned slot)
{
    fprintf(stderr, "NEO98 Linux process=%u slot=%u name=%s state=%u calls=%u input=%u\n", app.ProcessId(),
            slot, app.program_name, app.Status(), app.ApiCalls(), app.input_count);
    for (unsigned i = 0; i < 16; ++i)
    {
        const auto &thread = app.threads[i];
        if (!thread.fiber)
            continue;
        const unsigned eip = app.ThreadEip(i);
        fprintf(
            stderr,
            "NEO98 Linux thread=%u block=%u wait=%08x done=%u waiting=%u pending=%08x eip=%08x runnable=%u\n",
            thread.id, thread.block, thread.wait_handle, thread.done, thread.waiting, thread.pending, eip,
            app.Runnable(i));
        if (eip >= X86::Application::GateBase && eip < X86::Application::GateBase + app.import_count * 16 &&
            !((eip - X86::Application::GateBase) & 15))
            fprintf(stderr, "NEO98 Linux gate=%s!%s\n",
                    app.imports[(eip - X86::Application::GateBase) / 16].dll,
                    app.imports[(eip - X86::Application::GateBase) / 16].name);
    }
}
struct SessionEnd
{
    bool requested = false;
    unsigned flags = 0, code = 0;
};
void EndSession(void *context, X86::Application &, unsigned flags, unsigned code)
{
    auto &end = *static_cast<SessionEnd *>(context);
    end.requested = true;
    end.flags = flags;
    end.code = code;
}
std::string GuestPath(const std::string &path, const std::map<char, std::string> &roots)
{
    char real[PATH_MAX];
    if (!realpath(path.c_str(), real))
        return {};
    std::filesystem::path absolute(real);
    for (const auto &drive : roots)
    {
        char root[PATH_MAX];
        if (!realpath(drive.second.c_str(), root))
            continue;
        auto relative = absolute.lexically_relative(root);
        if (relative.empty() || *relative.begin() == "..")
            continue;
        std::string guest(1, drive.first);
        guest += ":\\";
        guest += HostVolume::ToGuest(relative.string());
        std::replace(guest.begin(), guest.end(), '/', '\\');
        return guest;
    }
    return {};
}
// The desktop size that fills the screen in full screen, one canvas pixel
// per point: the whole display, since the menu bar makes
// way in full screen (LinuxGtk::Bars). The display driver offers it as a
// mode like any other, as on the Mac (tools/neo98_host.cpp, FullscreenArea).
// Before the window exists it is the first display, where the window opens.
// NEO98_HOST_SCREEN=WxH stands in for the display of SDL's dummy driver.
SDL_Rect FullscreenArea(SDL_Window *window)
{
    SDL_Rect bounds{0, 0, 0, 0};
    const int display = window ? SDL_GetWindowDisplayIndex(window) : 0;
    if (SDL_GetDisplayBounds(display < 0 ? 0 : display, &bounds) != 0)
        bounds = {0, 0, 0, 0};
    if (const char *screen = getenv("NEO98_HOST_SCREEN"); screen && *screen)
        sscanf(screen, "%dx%d", &bounds.w, &bounds.h);
    return bounds;
}
} // namespace

int main(int argc, char **argv)
{
    LinuxHost::UseSettingsMachine(argc, argv);
    if (!LinuxSetup::FirstRun(argc, argv)) return 1;
    LinuxHost::Options options;
    LinuxHost::Preferences preferences;
    if (!preferences.Load(argc, argv, options))
        return 2;
    if (!LinuxHost::Parse(argc, argv, options))
    {
        LinuxHost::Help(true);
        return 2;
    }
    if (options.help)
    {
        LinuxHost::Help(true);
        return 0;
    }
    if (options.open_host.compare(0, 5, "file:") == 0)
    {
        GError *error = nullptr;
        char *host = nullptr;
        char *path = g_filename_from_uri(options.open_host.c_str(), &host, &error);
        const bool local = !host || !*host || !strcasecmp(host, "localhost");
        if (!path || !local) { fprintf(stderr, "Only local file URLs are supported.\n"); g_free(path); g_free(host); if (error) g_error_free(error); return 2; }
        options.open_host = path; g_free(path); g_free(host);
    }
    if (options.open_host.find_first_of("\r\n") != std::string::npos) return 2;
    if (!options.program_action.empty()) options.open_host = HostVolume::ToGuest(options.open_host);
    if (options.program_action == "quit")
    {
        const auto drives = HostVolume::Scan(argc, argv);
        const char *root = drives.drive_c ? drives.drive_c : HostVolume::DefaultDriveC();
        long owner = 0;
        const auto lock = HostSingle::Acquire(root, owner);
        if (lock == HostSingle::Result::Running)
            return HostSingle::Hand(root, options.open_host, "quit") ? 0 : 1;
        HostSingle::Release(root);
        return 0;
    }
    LinuxGtk::persistent_settings = preferences.Enabled();
    const bool restore_seamless_after_fullscreen = options.seamless && options.fullscreen;
    // The safe mode has the desktop of 640 by 480 in a window or in full
    // screen; the seamless view comes back with the next start.
    const bool seamless_after_safe_mode = options.safe_mode && options.seamless;
    if (options.safe_mode) options.desktop_width = 640, options.desktop_height = 480;
    if (options.fullscreen || options.desktop_width)
        options.seamless = false;
    signal(SIGINT, Signal);
    signal(SIGTERM, QuitSignal);
    signal(SIGHUP, QuitSignal);
    signal(SIGUSR1, DumpSignal);
    if (!getenv("SDL_VIDEODRIVER")) setenv("SDL_VIDEODRIVER", "x11", 1);
    if (options.desktop_session)
    {
        // SDL drops the click that gives its window the keyboard, and lets go of
        // a held button when the keyboard changes hands. In the session both
        // happen with every click that leads from a Linux window to Windows.
        SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
        SDL_SetHint(SDL_HINT_MOUSE_AUTO_CAPTURE, "0");
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS))
    {
        fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    struct Sdl
    {
        ~Sdl()
        {
            // The thread of our device may close it just now: two that wait for SDL's end of it wait for ever.
            Sound::SetOutput({});
            SDL_Quit();
        }
    } sdl;
    SDL_Rect usable = {};
    if (options.desktop_session)
    {
        // The desktop of Windows is as large as the screen, one pixel for one.
        LinuxGtk::bare = true;
        if (const char *bar = getenv("YESTERDESK_WINDOWED")) LinuxGtk::bar_height = atoi(bar);
        usable = LinuxDesktop::Desktop::Screen();
        X86::Application::SetHostDisplay(usable.w, usable.h, false);
    }
    else if (options.seamless)
    {
        if (SDL_GetDisplayUsableBounds(0, &usable))
            SDL_GetDisplayBounds(0, &usable);
        X86::Application::SetHostDisplay(usable.w, usable.h, false);
        X86::Application::SetHostWorkArea(!options.seamless_taskbar);
    }
    // Without a desktop size of the host's, the size that fills the screen
    // in full screen is a mode of the display like any other, there before
    // the first program reads the registry's mode.
    else if (!options.desktop_width)
    {
        const SDL_Rect full = FullscreenArea(nullptr);
        X86::Application::OfferHostScreen(full.w, full.h);
    }
    std::vector<std::pair<std::string, std::string>> dos_failures;
    X86::Application::SetDosFailureHook(&dos_failures, [](void *context, const char *path, const char *error) {
        static_cast<std::vector<std::pair<std::string, std::string>> *>(context)->emplace_back(path, error);
    });
    struct DosFailures { ~DosFailures() { X86::Application::SetDosFailureHook(nullptr, nullptr); } } dos_failure_hook;
    HostDeviceService::Service hardware; hardware.Install(); if (options.desktop_session) hardware.OfLinux();
    // Without the session there is no agent: LINUX.EXE runs for each window of ours alone.
    struct : HostDevices::Desktop
    {
        unsigned Exchange(AH_Desktop &record) override
        {
            const AH_Desktop asked = record;
            record = {}; record.version = AH_VERSION;
            return asked.op >= AH_DESK_GUI_PART && asked.op <= AH_DESK_GUI_END ? LinuxWindow::windows.Exchange(asked, record) :
                   asked.op >= AH_DESK_DIALOG_ASK && asked.op <= AH_DESK_DIALOG_END ? LinuxDialog::dialogs.Exchange(asked, record) : 50;
        }
    } alone;
    if (!options.desktop_session)
    {
        HostDevices::desktop = &alone;
        static constexpr auto start = +[](const char *what, unsigned id) {
            if (!User::FindWindow("Shell_TrayWnd", nullptr) || !HostDeviceService::Service::SeedFiles()) return false;
            X86::Application::RequestOpen("", ("C:\\WINDOWS\\LINUX.EXE " + std::string(what) + std::to_string(id)).c_str());
            return true;
        };
        LinuxWindow::windows.start = [](unsigned id) { return start("/window ", id); };
        LinuxDialog::dialogs.start = [](unsigned id) { return start("/dialog ", id); };
        LinuxDialog::dialogs.owner = [](unsigned) { return 0u; };
        LinuxDialog::dialogs.ansi = LinuxWindow::ToWindows;
    }
    // The start in MS-DOS mode after Windows ended for it (the session end
    // with X86::Application::SessionExitToDos), as on macOS: the program
    // that chose it runs alone, in place of the shell, without the sound of
    // Windows; when it has ended, Windows boots again.
    if (const char *program = getenv("NEO98_DOS_MODE"); program && *program)
    {
        options.exe = program;
        const char *line = getenv("NEO98_DOS_MODE_COMMAND");
        options.command = line ? line : "";
        unsetenv("NEO98_DOS_MODE");
        unsetenv("NEO98_DOS_MODE_COMMAND");
        X86::Application::SetDosModeBoot(true);
        printf("NEO98 HOST MS-DOS mode: %s\n", options.exe.c_str());
        fflush(stdout);
    }
    static LinuxHost::Session session(argc, argv, options);
    struct SessionCleanup { LinuxHost::Session &session; ~SessionCleanup() { session.Stop(); } } session_cleanup{session};
    static SessionEnd session_end;
    X86::Application::SetSessionEndHook(&session_end, EndSession);
    X86::Application::session_guests = options.desktop_session;
    static HostAudio::Device audio;
    audio.Install();
    auto *gpu_backend = HostGpu::Install();
    X86::Application::SetGpuBackend(gpu_backend);
    const auto mounted = HostVolume::Scan(argc, argv);
    if (mounted.drive_c) printf("NEO98 HOST drive C: %s\n", mounted.drive_c);
    for (unsigned i = 0; i < mounted.count; ++i) {
        const auto &drive = mounted.extra[i];
        if (!drive.directory) continue;
        printf("NEO98 HOST drive %c: %s %s\n", drive.letter,
               drive.cdrom ? "cdrom" : drive.readonly ? "readonly" : drive.below ? "layer" : "fixed", drive.directory);
        if (drive.below) printf("NEO98 HOST drive %c: below %s\n", drive.letter, drive.below);
    }
    fflush(stdout);
    DosVm::EndWithProgram(X86::Application::DosModeBoot());
    if (options.desktop_session) session.network.update_site = LinuxUpdate::Connection;
    if (!session.Start(true))
        return session.forwarded ? 0 : 1;
    // Windows starts here, not a program: MSGSRV32 plays the sound of the
    // scheme's "SystemStart" before the shell, as on macOS. A program
    // started on its own has none.
    if (options.command.empty() && !strcasecmp(options.exe.c_str(), "C:\\WINDOWS\\EXPLORER.EXE"))
    {
        // The levels first: a change under the sound is a jump in its loudness.
        session.app->PrepareStartupSound();
        if (options.desktop_session) LinuxVolume::Shared().Pump();
        session.app->PlayStartupSound();
    }
    // --directory names the folder itself (LinuxHost::Session::Start enters
    // it); otherwise a program starts in its own folder.
    std::string launch_directory;
    if (options.directory.empty() && HostSystemFont::GuestPath(options.exe.c_str()))
    {
        const auto slash = options.exe.rfind('\\');
        if (slash != std::string::npos)
            launch_directory = options.exe.substr(0, slash == 2 ? 3 : slash);
    }
    if (!launch_directory.empty() && session.app->files.SetDirectory(launch_directory.c_str()))
        fprintf(stderr, "Could not open guest working directory: %s\n", launch_directory.c_str());
    // The monitor takes the mode of a game or a screen saver, so its picture stays in that size too.
    if (options.desktop_session) User::SetHostFrameFollowsMode(true);
    int width, height;
    User::PixelsSize(width, height);
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("Neo98 Linux x64 | Ctrl+Shift+M: Machine", SDL_WINDOWPOS_CENTERED,
                         SDL_WINDOWPOS_CENTERED, width * options.scale, height * options.scale,
                         SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI),
        SDL_DestroyWindow);
    if (!window)
    {
        fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    // The desktop is a finished picture: X copies what changed of it. OpenGL drew
    // all of it again, and the driver of an old card (nouveau) kept the last
    // picture back after another program asked for the monitors.
    if (options.desktop_session) SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
    SDL_Renderer *made = options.desktop_session ? nullptr : SDL_CreateRenderer(window.get(), -1, SDL_RENDERER_ACCELERATED);
    if (!made)
        made = SDL_CreateRenderer(window.get(), -1, SDL_RENDERER_SOFTWARE);
    SDL_RendererInfo drawn_by{};
    if (made) SDL_GetRendererInfo(made, &drawn_by);
    const bool software = drawn_by.flags & SDL_RENDERER_SOFTWARE;
    if (options.desktop_session) fprintf(stderr, "NEO98 desktop drawn by %s\n", drawn_by.name);
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer(made, SDL_DestroyRenderer);
    if (!renderer)
    {
        fprintf(stderr, "%s\n", SDL_GetError());
        return 1;
    }
    if (!LinuxGtk::Create(window.get()))
    {
        fprintf(stderr, "Could not initialize GTK.\n");
        return 1;
    }
    struct GtkEnd
    {
        ~GtkEnd()
        {
            LinuxGtk::Close();
        }
    } gtk_end;
#ifdef NEO98_WITH_OPENGL
    // Whether full-screen pictures go to the screen without the way through guest memory.
    bool opengl_desktop = false;
    if (gpu_backend && !getenv("YESTERDESK_NO_SCANOUT"))
    {
        SDL_SysWMinfo wm; SDL_VERSION(&wm.version);
        opengl_desktop = SDL_GetWindowWMInfo(window.get(), &wm) && wm.subsystem == SDL_SYSWM_X11 && HostOpenGL::AttachX11(wm.info.x11.window);
    }
    bool scanout_enabled = opengl_desktop;
    if (opengl_desktop)
    {
        User::SetHostGammaProvider(HostOpenGL::SetGamma);
        User::SetHostScanoutProvider(&scanout_enabled, [](void *context, const unsigned char *bits, bool read) {
            if (read) { HostOpenGL::ReadScanout(bits); return true; }
            return *static_cast<bool *>(context) && HostOpenGL::CanPresent(bits);
        });
    }
    struct OpenGLEnd { ~OpenGLEnd() { User::SetHostScanoutProvider(nullptr, nullptr); User::SetHostGammaProvider(nullptr); if (attached) HostOpenGL::Detach(); } bool attached; } opengl_end{opengl_desktop};
#endif
    LinuxHost::Seamless seamless;
    if (options.seamless && !seamless.Supported(window.get()))
    {
        fprintf(stderr, "The active window driver does not support seamless windows.\n");
        return 1;
    }
    struct CursorMove
    {
        SDL_Renderer *renderer;
        LinuxHost::Seamless *seamless;
        bool *enabled;
    };
    bool seamless_enabled = options.seamless;
    // A click on a window of the seamless view that has no focus is the
    // guest's too, as on Windows; SDL would only take the focus with it.
    const auto first_click = [](bool seamless) {
        SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, seamless ? "1" : "0");
    };
    first_click(seamless_enabled);
    CursorMove cursor_move{renderer.get(), &seamless, &seamless_enabled};
    X86::Application::SetHostCursorProvider(&cursor_move, [](void *context, int x, int y) {
        auto &move = *static_cast<CursorMove *>(context);
        if (*move.enabled)
        {
            move.seamless->Warp(x, y);
            return;
        }
        auto *renderer = move.renderer;
        int guest_width = 0, guest_height = 0, depth = 0, canvas_width = 0, canvas_height = 0;
        User::ScreenMode(guest_width, guest_height, depth);
        User::PixelsSize(canvas_width, canvas_height);
        GuestScreenScale::GuestToCanvas(x, y, guest_width, guest_height, canvas_width, canvas_height);
        // As on the Mac: each SetCursorPos counts for the hold; a mouse that
        // was let go is the hand's alone, and a warp to where the pointer
        // stands moves nothing.
        mouse_hold.warps[mouse_hold.next++ & 3] = std::chrono::steady_clock::now();
        if (mouse_hold.released) return;
        if (last_mouse_x == x && last_mouse_y == y) return;
        last_mouse_x = x;
        last_mouse_y = y;
        int window_x = 0, window_y = 0;
        SDL_RenderLogicalToWindow(renderer, float(x), float(y), &window_x, &window_y);
        LinuxDesktop::Desktop::at_x = window_x; LinuxDesktop::Desktop::at_y = window_y;
        if (pointer_trace)
        {
            int ww = 0, wh = 0;
            SDL_GetWindowSize(SDL_RenderGetWindow(renderer), &ww, &wh);
            const bool centre = window_x >= ww / 2 && window_x <= (ww + 1) / 2 && window_y >= wh / 2 && window_y <= (wh + 1) / 2;
            printf("NEO98 HOST POINTER warp window=%d,%d size=%dx%d centre=%d\n", window_x, window_y, ww, wh, centre ? 1 : 0);
            fflush(stdout);
        }
        SDL_WarpMouseInWindow(SDL_RenderGetWindow(renderer), window_x, window_y);
    });
    struct CursorProvider
    {
        ~CursorProvider()
        {
            X86::Application::SetHostCursorProvider(nullptr, nullptr);
        }
    } cursor_provider;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    SDL_RenderSetLogicalSize(renderer.get(), width, height);
    // The session on the monitor never stretches a picture; in a window it is not the monitor's mode that changes.
    const bool whole_monitor = options.desktop_session && !getenv("YESTERDESK_WINDOWED");
    SDL_RenderSetIntegerScale(renderer.get(), whole_monitor ? SDL_TRUE : SDL_FALSE);
    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture(nullptr, SDL_DestroyTexture), enlarged(nullptr, SDL_DestroyTexture);
    // The window of --window was closed, or X died: GTK would end here without saving.
    if (options.desktop_session) XSetIOErrorHandler([](Display *) { Registry::Flush(); _exit(1); return 0; });
    auto registry_saved = std::chrono::steady_clock::now();
    static LinuxHost::Clipboard clipboard;
    HostMenu::Install();
    // Static as the clipboard: D-Bus answers may arrive as long as GTK runs.
    static LinuxDesktop::Desktop desktop;
    if (options.desktop_session && !desktop.Start(window.get(), LinuxGtk::shell))
    {
        fprintf(stderr, "The desktop session needs an X11 display without another window manager.\n");
        return 1;
    }
    // MS-DOS mode has the monitor in the mode of the program, as Setup does.
    MonitorMode monitor_mode;
    std::chrono::steady_clock::time_point monitor_returns{};
    LinuxHost::Script input;
    // A person sits in front of this host: an unhandled exception shows the
    // error box of Win98 and ends only its process.
    X86::Application::SetFaultBox(true);
    // Every program the box ended leaves a report, as on macOS.
    X86::Application::SetCrashHook(&session, [](void *context, X86::Application &process, const char *reason) {
        static_cast<LinuxHost::Session *>(context)->Report(reason, process);
    });
    User::ShowPointer(true);
    HostMenu::State menu;
    LinuxScroll::Wheel host_wheel;
    LinuxHost::scroll_input = [&](bool trackpad, double up, double right, bool first, bool momentum) {
        if (trackpad)
        {
            const HostScroll out = host_wheel.wheel.Points(up, right, double(menu.scale), first, momentum);
            printf("NEO98 HOST input scroll up=%g right=%g units=%d,%d flags=%u pointer=%d\n", up, right, out.y, out.x,
                   out.flags, User::WheelToPointer() ? 1 : 0);
            fflush(stdout);
            if (out.y || out.x) session.app->MouseScroll(out.y, out.x, out.flags);
            return;
        }
        const auto step = host_wheel.Convert(up, right, User::CaptureOperation(0), User::GetForegroundWindow(),
                                             double(menu.scale), SDL_GetTicks64());
        if (step.kind == HostWheelStep::Notches) session.app->MouseWheel(step.steps);
        else if (step.kind == HostWheelStep::Scroll) session.app->MouseScroll(step.out.y, step.out.x, step.out.flags);
    };
    if (!options.open_host.empty())
        HostMenu::Perform("open", options.open_host.c_str());
    menu.scale = options.scale;
    menu.fullscreen = options.fullscreen;
    menu.refresh = options.desktop_session ? HostRefresh::Monitor : options.refresh;
    menu.frame_limit = options.frame_limit;
    X86::Application::SetFrameLimit(menu.frame_limit);
    X86::Application::refresh_from_registry = options.desktop_session;
    // The refresh rate of Windows and of the window (tools/host_refresh.h).
    // The monitor is asked once a second: the window can move to another one.
    std::chrono::microseconds present_interval{};
    auto refresh_asked = std::chrono::steady_clock::now();
    auto follow_monitor = [&](bool say) {
        refresh_asked = std::chrono::steady_clock::now();
        SDL_DisplayMode mode{};
        const int display = SDL_GetWindowDisplayIndex(window.get());
        if (SDL_GetCurrentDisplayMode(display < 0 ? 0 : display, &mode)) mode.refresh_rate = 0;
        if (options.desktop_session && LinuxControl::hertz) mode.refresh_rate = LinuxControl::hertz;
        menu.monitor_refresh = HostRefresh::MonitorOr(mode.refresh_rate);
        const unsigned guest = HostRefresh::Guest(menu.refresh, menu.monitor_refresh), before = X86::Application::RefreshHertz();
        X86::Application::SetRefreshRate(guest);
        const unsigned shown = HostRefresh::Shown(guest, menu.monitor_refresh);
        present_interval = HostRefresh::Interval(shown);
        if (!say && guest == before) return;
        printf("NEO98 HOST refresh choice=%s guest=%u shown=%u monitor=%u\n", HostRefresh::Text(menu.refresh).c_str(), guest, shown,
               menu.monitor_refresh);
        fflush(stdout);
    };
    follow_monitor(menu.refresh != HostRefresh::Usual);
    menu.online = !options.offline;
    menu.wifi = options.wifi;
    hardware.SetWifi(menu.wifi);
    // Maschine > Mikrofon in Windows.
    menu.microphone = options.microphone;
    Sound::Microphone::SetEnabled(menu.microphone);
    // Machine > MIDI instruments. A file that is gone leaves the built-in
    // tones; the setting stays.
    menu.soundfont_included = !HostSoundFont::Included().empty();
    menu.soundfont_kept = options.soundfont;
    if (!options.soundfont.empty())
    {
        std::string error;
        const bool okay = HostSoundFont::Choose(options.soundfont, error);
        if (okay) menu.soundfont = options.soundfont;
        printf("NEO98 HOST soundfont %s: %s\n", options.soundfont.c_str(), okay ? "loaded" : error.c_str());
        fflush(stdout);
    }
    menu.extra_soundfont_kept = options.extra_soundfont;
    if (!options.extra_soundfont.empty())
    {
        std::string error;
        const bool okay = HostSoundFont::ChooseExtra(options.extra_soundfont, error);
        if (okay) menu.extra_soundfont = options.extra_soundfont;
        printf("NEO98 HOST extra soundfont %s: %s\n", options.extra_soundfont.c_str(), okay ? "loaded" : error.c_str());
        fflush(stdout);
    }
    menu.net_listen = session.network.ListenPolicy();
    printf("NEO98 network listen=%s\n", menu.net_listen.c_str());
    menu.seamless = options.seamless;
    menu.seamless_taskbar = options.seamless_taskbar;
    menu.seamless_windows = options.seamless_windows;
    menu.seamless_icons = options.seamless_icons;
    menu.seamless_dock = options.seamless_dock;
    LinuxDock::machine = HostSettings::DriveC(HostVolume::DefaultDriveC());
    for (int i = 1; i + 1 < argc; ++i) if (!strcmp(argv[i], "--drive-c")) LinuxDock::machine = argv[i + 1];
    menu.pause_unfocused = options.pause_unfocused;
    menu.wheel_focus = options.wheel_focus;
    // NEO98_WHEEL_FOCUS=1 is --wheel-focus for a test, as on the Mac.
    if (const char *wanted = getenv("NEO98_WHEEL_FOCUS"); wanted && *wanted == '1') menu.wheel_focus = true;
    for (unsigned port = 0; port < 4; ++port)
        if (const char *value = getenv(("NEO98_COM" + std::to_string(port + 1)).c_str()))
            menu.com[port] = value;
    User::SetWheelToPointer(!menu.wheel_focus);
    if (menu.seamless || whole_monitor) LinuxTray::Show(true);
    if (menu.seamless)
    {
        LinuxGtk::SetSeamless(true);
        User::ShowPointer(false);
        if (!menu.seamless_dock)
            LinuxGtk::Show();
    }
    if (options.fullscreen)
        LinuxGtk::Fullscreen(true);
    std::unique_ptr<HostCdImage::Image> cd;
    std::vector<std::unique_ptr<HostVolume::Drive>> clipboard_drives;
    std::string added_drive_d;
    std::map<char, std::string> changed_cdroms;
    std::map<char, std::string> roots{{'C', mounted.drive_c ? mounted.drive_c : HostVolume::DefaultDriveC()}};
    if (const char *config = options.desktop_session ? getenv("YESTERDESK_CONFIG") : nullptr) 
    {
        LinuxLook::Fonts(config, roots['C']);
        gchar *icons = nullptr;
        if (GtkSettings *settings = gtk_settings_get_default()) g_object_get(settings, "gtk-icon-theme-name", &icons, nullptr);
        if (!LinuxIcons::Write(roots['C'], icons && strcmp(icons, LinuxIcons::Theme) ? icons : "Adwaita")) fprintf(stderr, "NEO98 desktop: the icons of Windows were not written\n");
        g_free(icons);
    }
    for (unsigned i = 0; i < mounted.count; ++i)
        if (mounted.extra[i].directory)
        {
            const auto &drive = mounted.extra[i];
            roots[drive.letter] = drive.directory;
            if (mounted.extra[i].letter == 'D' && !mounted.extra[i].cdrom)
                menu.drive_d = mounted.extra[i].directory;
            if (mounted.extra[i].cdrom)
            {
                menu.cdrom = mounted.extra[i].directory;
                menu.cdrom_letter = mounted.extra[i].letter;
            }
        }
    HostMenu::Update(menu);
    hardware.media_changed=[&](char letter,const std::string &path) {
        if(path.empty()||!HostSettings::IsDirectory(path))roots.erase(letter);else roots[letter]=path;
        if(!path.empty()&&Volume::Type(letter)==Volume::Cdrom)session.discs[letter]=path;else session.discs.erase(letter);
        session.RefreshDos(&roots);
    };
    hardware.floppy_changed=[&] { session.RefreshDos(&roots); };
    hardware.in_use=HostDosVm::InUse;
    // What was in the drives when an installer had Windows start again.
    if (const char *images = getenv("YESTERDESK_IMAGES"))
    {
        std::istringstream files(images); char letter = 0;
        for (std::string file; std::getline(files, file);) hardware.Insert(file, *session.app, letter);
        unsetenv("YESTERDESK_IMAGES");
    }
    session.RefreshDos(&roots);
    auto map_host_file = [&](const std::string &path, std::string &guest, bool writable) {
        guest = GuestPath(path, roots);
        if (guest.empty())
            for (char letter = 'C'; letter <= 'Z'; ++letter)
                if (auto *layer = HostVolume::Layer(letter); layer && Volume::Mounted(letter) == layer)
                {
                    guest = GuestPath(path, {{letter, layer->BelowRoot()}});
                    if (!guest.empty())
                        break;
                }
        if (!guest.empty())
            return true;
        char real[PATH_MAX];
        if (!realpath(path.c_str(), real))
            return false;
        const auto parent = std::filesystem::path(real).parent_path().string();
        for (char letter = 'F'; letter <= 'Z'; ++letter)
            if (!Volume::Mounted(letter))
            {
                auto drive = std::make_unique<HostVolume::Drive>();
                if (!drive->Open(parent.c_str(), writable, "HOST"))
                    return false;
                Volume::Mount(letter, drive.get(), Volume::Fixed, writable);
                roots[letter] = parent;
                clipboard_drives.push_back(std::move(drive));
                session.app->ChangeMedium(letter);
                session.RefreshDos(&roots);
                guest = GuestPath(path, roots);
                return !guest.empty();
            }
        return false;
    };
    std::vector<std::string> sdl_dropped;
    const auto drop_files = [&](const std::vector<std::string> &files) {
        std::vector<std::string> guests;
        for (const auto &file : files)
            if (std::string guest; map_host_file(file, guest, false)) guests.push_back(std::move(guest));
        desktop.Drop(*session.app, guests);
    };
    if (options.desktop_session)
    {
        LinuxGtk::dropped = desktop.dropped = drop_files;
        seamless.pointed = [](bool shown, int w, int h, int hot_x, int hot_y, const unsigned *argb) { desktop.Point(shown, w, h, hot_x, hot_y, argb); };
    }
    desktop.dialogs.guest = [&](const std::string &path, std::string &guest) {
        if (std::filesystem::exists(path)) return map_host_file(path, guest, false);
        // A name to save under: only its folder is there.
        const auto file = std::filesystem::path(path);
        if (!map_host_file(file.parent_path().string(), guest, false)) return false;
        guest += "\\" + HostVolume::ToGuest(file.filename().string());
        return true;
    };
    desktop.dialogs.host = [](const std::string &guest, std::string &host) {
        host = LinuxTypes::HostPath(guest);
        if (!host.empty()) return true;
        const size_t cut = guest.rfind('\\');
        if (cut == std::string::npos) return false;
        host = LinuxTypes::HostPath(cut == 2 ? guest.substr(0, 3) : guest.substr(0, cut));
        gchar *name = g_convert(guest.c_str() + cut + 1, -1, "UTF-8", "WINDOWS-1252", nullptr, nullptr, nullptr);
        if (host.empty() || !name) { g_free(name); return false; }
        host += (host.back() == '/' ? "" : "/") + std::string(name);
        g_free(name);
        return true;
    };
    clipboard.Paths(
        [&](const std::string &path, std::string &guest) { return map_host_file(path, guest, false); },
        [&](const std::string &guest, std::string &host) {
            if (guest.size() < 3 || guest[1] != ':')
                return false;
            const char letter = char(HostVolume::Fold(guest[0]));
            if (auto *layer = HostVolume::Layer(letter); layer && Volume::Mounted(letter) == layer)
            {
                host = layer->HostFile(guest.c_str());
                char real[PATH_MAX];
                if (host.empty() || !realpath(host.c_str(), real))
                    return false;
                for (const auto &directory : {layer->Root(), layer->BelowRoot()})
                {
                    char base[PATH_MAX];
                    if (!realpath(directory.c_str(), base))
                        continue;
                    const auto relative = std::filesystem::path(real).lexically_relative(base);
                    if (!relative.empty() && *relative.begin() != "..")
                    {
                        host = real;
                        return true;
                    }
                }
                return false;
            }
            auto root = roots.find(letter);
            if (root == roots.end())
                return false;
            host = root->second;
            std::string prefix = guest.substr(0, 2);
            for (size_t at = 3; at < guest.size();)
            {
                size_t end = guest.find('\\', at);
                if (end == std::string::npos)
                    end = guest.size();
                std::string part = guest.substr(at, end - at);
                at = end + 1;
                if (part.empty())
                    continue;
                prefix += "\\" + part;
                Volume::Entry entry;
                if ((Volume::Mounted(letter) && Volume::Mounted(letter)->Find(prefix.c_str(), entry)) ||
                    (letter == 'C' && HostVolume::TreeDrive() &&
                     HostVolume::TreeDrive()->Find(prefix.c_str(), entry)))
                    part = entry.name;
                if (part == ".." || part == ".")
                    return false;
                host += "/" + HostVolume::ToHost(part);
            }
            // A folder knows how its files are spelled on the disk.
            if (auto *drive = dynamic_cast<HostVolume::Drive *>(Volume::Mounted(letter)))
                if (const std::string known = drive->HostFile(guest.c_str()); !known.empty())
                    host = known;
            char real[PATH_MAX], base[PATH_MAX];
            if (!realpath(host.c_str(), real) || !realpath(root->second.c_str(), base))
                return false;
            auto relative = std::filesystem::path(real).lexically_relative(base);
            if (relative.empty() || *relative.begin() == "..")
                return false;
            host = real;
            return true;
        });
    struct StopSession
    {
        LinuxHost::Session &session;
        ~StopSession()
        {
            session.Stop();
        }
    } stop_session{session};
    bool running = true, reboot = false, safe_mode_next = false, expired = false, exitwindows_reboot = false, power_off = false, restart_pc = false, relaunch = false, windows_ended = false, dos_mode_next = false, dos_mode_end = false;
    unsigned buttons = 0;
    int texture_width = 0, texture_height = 0;
    if (options.desktop_width)
    {
        int offered_width = 0, offered_height = 0;
        X86::Application::HostDisplay(offered_width, offered_height);
        printf("NEO98 HOST desktop %ux%u %s\n", options.desktop_width, options.desktop_height,
               offered_width ? "offered" : "refused");
        fflush(stdout);
    }
    // Where SDL's logical size puts a canvas in a window: as large as it
    // fits with its proportions, in the middle.
    auto guest_area = [](int canvas_width, int canvas_height, int window_width, int window_height) {
        const double fit = std::min(double(window_width) / canvas_width, double(window_height) / canvas_height);
        const int guest_width = int(canvas_width * fit), guest_height = int(canvas_height * fit);
        return SDL_Rect{(window_width - guest_width) / 2, (window_height - guest_height) / 2, guest_width,
                        guest_height};
    };
    // A new canvas size, as the Mac host reports it: in full screen the
    // window keeps the screen, and the canvas of the screen's size fills it.
    auto canvas_line = [&](int canvas_width, int canvas_height, int window_width, int window_height) {
        const SDL_Rect guest = guest_area(canvas_width, canvas_height, window_width, window_height);
        printf("NEO98 HOST canvas %dx%d window=%dx%d guest=%d,%d,%dx%d\n", canvas_width, canvas_height,
               window_width, window_height, guest.x, guest.y, guest.w, guest.h);
        fflush(stdout);
    };
    // The window for a canvas, as on the Mac (tools/neo98_host.cpp,
    // WindowSizeFor): the canvas at the chosen scale, a smaller scale where
    // that does not fit the usable area of the display, and else as large as
    // the area allows with the proportions of the canvas. The dummy driver of
    // the tests has a 1024x768 display; NEO98_HOST_SCREEN=WxH names another.
    auto frame_window = [&](int canvas_width, int canvas_height, bool view_changed) {
        if (seamless_enabled)
            return;
        if (menu.fullscreen)
        {
            int window_width = 0, window_height = 0;
            SDL_GetWindowSize(window.get(), &window_width, &window_height);
            if (!view_changed)
                canvas_line(canvas_width, canvas_height, window_width, window_height);
            return;
        }
        SDL_Rect usable{0, 0, 0, 0};
        const int display = SDL_GetWindowDisplayIndex(window.get());
        if (SDL_GetDisplayUsableBounds(display < 0 ? 0 : display, &usable))
            usable = {0, 0, 0, 0};
        if (const char *screen = getenv("NEO98_HOST_SCREEN"); screen && *screen)
            sscanf(screen, "%dx%d", &usable.w, &usable.h);
        int window_width = 0, window_height = 0;
        GuestScreenScale::WindowForCanvas(canvas_width, canvas_height, int(menu.scale), usable.w, usable.h,
                                          window_width, window_height);
        LinuxGtk::Resize(window_width, window_height);
        if (!LinuxGtk::embedded)
            SDL_GetWindowSize(window.get(), &window_width, &window_height);
        printf("NEO98 HOST window framed %dx%d for %dx%d resizable=0\n", window_width, window_height,
               canvas_width, canvas_height);
        if (view_changed)
        {
            const SDL_Rect guest = guest_area(canvas_width, canvas_height, window_width, window_height);
            printf("NEO98 HOST view scale=%u fullscreen=0 window=%dx%d guest=%d,%d,%dx%d\n", unsigned(menu.scale),
                   window_width, window_height, guest.x, guest.y, guest.w, guest.h);
        }
        else
            canvas_line(canvas_width, canvas_height, window_width, window_height);
        fflush(stdout);
    };
    auto start = std::chrono::steady_clock::now();
    auto last_present = start - std::chrono::milliseconds(16);
    bool texture_dirty = true, display_dirty = true;
    bool uncovered = false; // the window lost pixels, the texture did not
    // A new canvas size (a display mode, the desktop's size): the window
    // follows it, as the Mac window does. False when SDL has no texture of
    // that size.
    LinuxCanvas::Changes changes;
    bool copied = false;
    auto follow_canvas = [&] {
        if (texture_width == width && texture_height == height)
            return true;
        changes.Forget();
        texture.reset(SDL_CreateTexture(renderer.get(), SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width,
                                        height));
        if (!texture)
        {
            fprintf(stderr, "%s\n", SDL_GetError());
            return false;
        }
        frame_window(width, height, false);
        texture_width = width;
        texture_height = height;
        SDL_RenderSetLogicalSize(renderer.get(), width, height);
        texture_dirty = true;
        return true;
    };
    LinuxHost::mask_shot = [&](const std::string &path) {
        const bool okay = seamless_enabled && seamless.WriteMask(path, menu, User::Pixels());
        printf("NEO98 HOST seamless mask %s %s\n", path.c_str(), okay ? "written" : "refused");
        fflush(stdout);
    };
    std::string host_shot_path;
    LinuxHost::host_shot = [&](const std::string &path) { host_shot_path = path; display_dirty = true; };
    const unsigned char *last_console = nullptr;
    unsigned long long last_console_hash = 0, last_frame = User::FrameSerial();
    unsigned long long uploads = 0, presentations = 0;
    unsigned long long gpu_presentations = 0;
    const bool frame_stats = getenv("NEO98_FRAME_STATS") != nullptr;
    auto frame_sample = start;
    unsigned frame_presents = session.app->HalPresents();
    unsigned long long frame_displayed = 0;
    double frame_pump_ms = 0, frame_render_ms = 0, frame_menu_ms = 0;
    auto next_handoff = start;
    bool auto_paused = false;
    bool desktop_active = true;
    auto lose_focus = [&] {
        User::TouchCancelAll(true);
        session.app->KeyboardModifiers(0);
        session.app->MouseButtons(session.app->mouse_x, session.app->mouse_y, 0);
        buttons = 0;
        X86::Application::HostActivation(false);
    };
    bool resize_after_frame = false;
    bool fullscreen_from_seamless = restore_seamless_after_fullscreen;
    bool machine_paused = false;
    // Whether the picture of the current pause was drawn (its probe line).
    bool pause_drawn = false;
    // The focus as the script step focus= gives it; a window without a
    // screen (SDL's dummy driver) has it until a step takes it away.
    int focus_script = -1;
    if (const char *video = SDL_GetCurrentVideoDriver(); video && !strcmp(video, "dummy")) focus_script = 1;
    LinuxHost::focus_input = [&](bool value) { focus_script = value ? 1 : 0; };
    LinuxHost::describe_menu = [&] {
        if (LinuxGtk::menu_bar) LinuxGtk::DescribeItems(LinuxGtk::menu_bar, "");
        else {
            // The dummy driver has no native menu, but its host menu model
            // and shortcuts are the same as those of the windowed host.
            printf("NEO98 HOST menu-item Machine > Pause [pause] %s%s\n",
                   LinuxGtk::ItemKeys("pause"), menu.paused ? " (enabled)" : "");
            fflush(stdout);
        }
    };
    // The keys of the window the guest holds down, by SDL scancode: what the
    // end of a pause releases when the hand let them go meanwhile.
    struct HeldKey { unsigned vk = 0, scan = 0; bool extended = false; };
    std::map<int, HeldKey> held_keys;
    // pause_took_mouse: the pause let go a mouse the guest held, and gives it
    // back when it ends (as on the Mac). `why` goes into the log line.
    bool pause_took_mouse = false;
    auto pause_started = std::chrono::steady_clock::now();
    auto pause_machine = [&](bool value, const char *why = "the host") {
        if (machine_paused == value) return;
        const unsigned tick_standing = value ? 0 : X86::Application::TickCount();
        if (value)
        {
            pause_took_mouse = MouseRelease("pause");
            pause_started = std::chrono::steady_clock::now();
        }
        machine_paused = value;
        pause_drawn = false;
        texture_dirty = display_dirty = true;
        X86::Application::PauseMachine(value);
        HostDosVm::Pause(value);
        if (!value)
        {
            // A key that went up during the pause goes up for the guest
            // now; one that went down during it is not pressed afterwards.
            int count = 0;
            const Uint8 *down = SDL_GetKeyboardState(&count);
            unsigned released = 0;
            for (auto at = held_keys.begin(); at != held_keys.end();)
            {
                if (at->first < count && down[at->first]) { ++at; continue; }
                session.app->RawKey(at->second.vk, 0, false, at->second.scan, at->second.extended);
                at = held_keys.erase(at);
                ++released;
            }
            printf("NEO98 HOST pause keys settled released=%u\n", released);
            session.app->KeyboardModifiers(0);
            session.app->MouseButtons(session.app->mouse_x, session.app->mouse_y, 0);
            buttons = 0;
            // The warps of a program that recentres are as old as before the
            // pause, so it still counts as holding. The mouse the pause let
            // go is the guest's again, and the pointer of the window returns
            // to where the guest's stands: no jump, and no distance for a
            // program that reads movements.
            for (auto &at : mouse_hold.warps)
                if (at.time_since_epoch().count()) at += std::chrono::steady_clock::now() - pause_started;
            if (pause_took_mouse && mouse_hold.released && last_mouse_x >= 0 && last_mouse_y >= 0)
            {
                MouseCapture("the pause is over");
                int window_x = 0, window_y = 0;
                SDL_RenderLogicalToWindow(renderer.get(), float(last_mouse_x), float(last_mouse_y), &window_x, &window_y);
                SDL_WarpMouseInWindow(window.get(), window_x, window_y);
                printf("NEO98 HOST pause pointer back canvas=%d,%d window=%d,%d\n", last_mouse_x, last_mouse_y,
                       window_x, window_y);
            }
            pause_took_mouse = false;
        }
        unsigned dos_machines = 0;
        const unsigned dos_sound = HostDosVm::AudioQueued(&dos_machines) + X86::Application::DosVmSoundQueued();
        printf("NEO98 HOST pause %s (%s) stood=%.3f s tick=%u fast-gates=%llu dos-machines=%u dos-sound=%u\n",
               value ? "on" : "off", why, X86::Application::PausedMicroseconds() / 1e6,
               value ? X86::Application::TickCount() : tick_standing, session.app->fast_gate_calls, dos_machines, dos_sound);
        fflush(stdout);
    };
    // The steps of the input script the macOS host takes through its own
    // mouse (tools/neo98_host.cpp; pause= is a machine step, below): hand=dx,dy moves
    // the pointer of the window by that much and sends the movement as a
    // real mouse does; motion=x,y is the hand on the mouse at a point of the
    // window; press= and release= are the left button at a point of the
    // window.
    // A movement of the mouse: the position in canvas pixels and the
    // distance in points of the window (deliver_motion, below).
    bool script_cursor = true;
    std::function<void(int, int, int, int)> deliver_motion;
    LinuxHost::host_step = [&](const std::string &action, const std::string &value, int x, int y) {
        if (action == "cursor") { script_cursor = x != 0; return true; }
        if (machine_paused && (action == "key" || action == "type" || action == "ctrl" ||
                               action == "keydown" || action == "keyup" || action == "click" ||
                               action == "move" || action == "wheel" || action == "scroll")) return true;
        if (action == "hand")
        {
            // The distance reaches the guest as it is: an event through SDL
            // would carry it rounded to canvas pixels. The pointer of the
            // window follows (its event has no distance).
            int px = 0, py = 0;
            SDL_GetMouseState(&px, &py);
            printf("NEO98 HOST input hand %d,%d -> %d,%d\n", x, y, px + x, py + y);
            fflush(stdout);
            if (!menu.paused && !auto_paused && !machine_paused && !mouse_hold.released && !seamless_enabled)
            {
                float logical_x = 0, logical_y = 0;
                SDL_RenderWindowToLogical(renderer.get(), px + x, py + y, &logical_x, &logical_y);
                deliver_motion(int(logical_x), int(logical_y), x, y);
            }
            SDL_WarpMouseInWindow(window.get(), px + x, py + y);
            return true;
        }
        if (action == "motion")
        {
            // As on the Mac: an SDL motion event in points of the window,
            // which SDL's logical size turns into canvas pixels as it does a
            // real one. Its distance runs from the point of the window where
            // the guest's pointer was last put; motion=x,y,dx,dy names the
            // distance too, as an event SDL queued before the guest's last
            // warp carries it.
            SDL_Event motion{};
            motion.type = SDL_MOUSEMOTION;
            motion.motion.windowID = SDL_GetWindowID(window.get());
            motion.motion.which = ScriptMouse;
            motion.motion.x = x;
            motion.motion.y = y;
            int window_x = 0, window_y = 0;
            SDL_RenderLogicalToWindow(renderer.get(), float(last_mouse_x), float(last_mouse_y), &window_x, &window_y);
            motion.motion.xrel = x - window_x;
            motion.motion.yrel = y - window_y;
            sscanf(value.c_str(), "%d,%d,%d,%d", &motion.motion.x, &motion.motion.y, &motion.motion.xrel,
                   &motion.motion.yrel);
            SDL_PushEvent(&motion);
            return true;
        }
        if (action == "windows")
        {
            // windows=1: the work area, the windows of the seamless view
            // (which this host shows in X11 and lists none of here), and the
            // guest windows of the Window menu, as the macOS host prints them.
            if (Gdi::RECT work{}; User::WorkArea(&work))
                printf("NEO98 HOST seamless work=%d,%d,%d,%d\n", work.left, work.top, work.right, work.bottom);
            printf("NEO98 HOST seamless items 0 mode=off native=0\n");
            for (const auto &entry : menu.guest_windows)
                printf("NEO98 HOST menu window id=%x title=%s\n", entry.first, entry.second.c_str());
            fflush(stdout);
            return true;
        }
        if (action == "press" || action == "release")
        {
            SDL_Event button{};
            button.type = action == "press" ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
            button.button.windowID = SDL_GetWindowID(window.get());
            button.button.which = ScriptMouse;
            button.button.button = SDL_BUTTON_LEFT;
            button.button.state = action == "press" ? SDL_PRESSED : SDL_RELEASED;
            button.button.x = x;
            button.button.y = y;
            SDL_PushEvent(&button);
            return true;
        }
        return false;
    };
    struct HostStepEnd { ~HostStepEnd() { LinuxHost::host_step = nullptr; } } host_step_end;
    LinuxHost::hold_steps = [&] { return !running; };
    auto deliver_touch = [&](unsigned long long device, unsigned long long finger, unsigned phase,
                             int x, int y, int pressure, unsigned timestamp) {
        if (machine_paused) return;
        int guest_width = 0, guest_height = 0, depth = 0;
        User::ScreenMode(guest_width, guest_height, depth);
        GuestScreenScale::CanvasToGuest(x, y, guest_width, guest_height, width, height);
        const auto mouse = User::TouchInput(device, finger, phase, x, y, timestamp, pressure);
        if (mouse.activate) X86::Application::RequestForeground(mouse.activate);
        if (mouse.emit) session.app->MouseButtons(mouse.x, mouse.y, mouse.buttons);
    };
    User::SetTouchscreenProbe([]() {
        for (int i = 0; i < SDL_GetNumTouchDevices(); ++i)
            if (SDL_GetTouchDeviceType(SDL_GetTouchDevice(i)) == SDL_TOUCH_DEVICE_DIRECT) return true;
        return false;
    });
    LinuxHost::machine_step = [&](const std::string &action, const std::string &value) {
        if (action == "touchcancel") User::TouchCancelAll(true);
        else if (action == "touch")
        {
            unsigned long long finger = 0;
            char phase[16] = {};
            int x = 0, y = 0, pressure = -1;
            if (sscanf(value.c_str(), "%llu,%15[^,],%d,%d,%d", &finger, phase, &x, &y, &pressure) >= 4)
            {
                unsigned kind = !strcmp(phase, "down") ? NEO98_TOUCH_DOWN : !strcmp(phase, "move") ? NEO98_TOUCH_MOVE :
                                !strcmp(phase, "up") ? NEO98_TOUCH_UP : !strcmp(phase, "cancel") ? NEO98_TOUCH_CANCEL : 0;
                if (kind) deliver_touch(~0ull, finger, kind, x, y, pressure, SDL_GetTicks());
            }
        }
        else if (action == "pause")
        {
            // pause=1 stops the whole machine as the menu does, pause=0 lets
            // it go on.
            menu.paused = atoi(value.c_str()) != 0;
            pause_machine(menu.paused || auto_paused, "script");
        }
    };
    auto show_seamless = [&](bool value) {
        seamless_enabled = value;
        first_click(value);
        LinuxGtk::SetSeamless(value);
        LinuxTray::Show(value);
        if (value && !menu.seamless_dock)
            LinuxGtk::Show();
        User::ShowPointer(!value);
        if (!value)
        {
            seamless.Close();
            display_dirty = true;
        }
    };
    auto set_seamless = [&](bool value) {
        menu.seamless = value;
        const auto area = seamless.Area(window.get());
        X86::Application::SetHostDisplay(value ? area.w : 0, value ? area.h : 0, true);
        // Back to the size the registry names, with the full-screen size a
        // mode again in place of the seamless one.
        if (!value)
        {
            const SDL_Rect full = FullscreenArea(window.get());
            X86::Application::OfferHostScreen(full.w, full.h);
        }
        X86::Application::SetHostWorkArea(value && !menu.seamless_taskbar);
        show_seamless(value);
        fprintf(stderr, "NEO98 seamless=%d\n", value);
    };
    auto mouse_point = [&](unsigned window_id, int &x, int &y) {
        if (seamless_enabled)
        {
            unsigned guest = 0;
            seamless.Translate(window_id, x, y, guest);
            return;
        }
        int guest_width = 0, guest_height = 0, depth = 0;
        User::ScreenMode(guest_width, guest_height, depth);
        GuestScreenScale::CanvasToGuest(x, y, guest_width, guest_height, width, height);
    };
    // NEO98_HOST_MENU="seconds:item[=argument];..." runs items of the menu
    // as the macOS host takes them: each step waits its seconds after the
    // previous one, and the steps not yet taken stay in the environment for
    // the execv of a restart. A step without seconds runs at once.
    auto menu_previous = start;
    const auto menu_script = [&] {
        const char *script = getenv("NEO98_HOST_MENU");
        if (!script || !*script) return;
        const std::string text = script;
        const auto end = text.find(';');
        const std::string step = text.substr(0, end), rest = end == std::string::npos ? "" : text.substr(end + 1);
        const auto colon = step.find(':');
        const long seconds = colon == std::string::npos ? 0 : strtol(step.c_str(), nullptr, 10);
        if (std::chrono::steady_clock::now() - menu_previous < std::chrono::seconds(seconds)) return;
        menu_previous = std::chrono::steady_clock::now();
        setenv("NEO98_HOST_MENU", rest.c_str(), 1);
        const std::string command = colon == std::string::npos ? step : step.substr(colon + 1);
        const auto split = command.find('=');
        HostMenu::Perform(command.substr(0, split).c_str(),
                          split == std::string::npos ? nullptr : command.substr(split + 1).c_str());
    };
    // NEO98_HOST_DEADLINE=seconds ends the host after that time whatever the
    // guest or a script does.
    const char *deadline = getenv("NEO98_HOST_DEADLINE");
    const char *stats = getenv("NEO98_HOST_STATS");
    auto next_stats = start + std::chrono::seconds(1);
    // Hang observation, as on macOS: the guest has had input it did not
    // answer, or a runnable thread, and made no API call for three seconds.
    unsigned last_calls = HostPacing::TotalCalls(*session.app);
    auto last_call_time = start, last_input_time = start, waiting_since = start;
    // As on the Mac: the hand's distance goes with the position, in
    // mickeys, whatever the display mode and the size of the window. A
    // program that recentres, or DirectInput's exclusive mouse, receives that
    // distance from where the guest's pointer stands; SDL's own position may
    // predate the guest's last SetCursorPos.
    deliver_motion = [&](int canvas_x, int canvas_y, int distance_x, int distance_y) {
        const Gdi::POINT motion{distance_x, distance_y};
        int guest_width = 0, guest_height = 0, depth = 0;
        User::ScreenMode(guest_width, guest_height, depth);
        int gx = canvas_x, gy = canvas_y, mx = 0, my = 0;
        if (MouseRecentres() || X86::Application::DinputMouseExclusive())
        {
            // The guest owns the motion here: the pointer moves by the
            // hand's distance accelerated as Windows 98 does; DirectInput
            // keeps the mickeys as they are.
            Gdi::POINT at{};
            User::CursorPosition(&at);
            int dx = motion.x, dy = motion.y;
            User::AccelerateMouse(dx, dy);
            mx = at.x + dx;
            my = at.y + dy;
            User::ConfinePointer(mx, my);
            gx = mx;
            gy = my;
            GuestScreenScale::GuestToCanvas(gx, gy, guest_width, guest_height, width, height);
        }
        else
        {
            mx = gx;
            my = gy;
            GuestScreenScale::CanvasToGuest(mx, my, guest_width, guest_height, width, height);
        }
        const bool changed = gx != last_mouse_x || gy != last_mouse_y || motion.x || motion.y;
        last_mouse_x = gx;
        last_mouse_y = gy;
        session.app->MouseButtons(mx, my, buttons, &motion);
        if (changed) last_input_time = std::chrono::steady_clock::now();
    };
    bool was_waiting = false, hang_now = false;
    unsigned hang_seconds_shown = 0;
    const bool headless = SDL_GetCurrentVideoDriver() && !strcmp(SDL_GetCurrentVideoDriver(), "dummy");
    // The window has the canvas the machine starts with before the guest
    // runs, as on the Mac: a program that sets another desktop size at once
    // changes it, and the host says both.
    User::PixelsSize(width, height);
    if (!follow_canvas())
        return 1;
    while (running && !interrupted && !quit_requested && !session.Finished())
    {
        if (deadline && *deadline &&
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() >=
                double(strtol(deadline, nullptr, 10)))
        {
            printf("NEO98 HOST deadline %s s reached\n", deadline);
            fflush(stdout);
            break;
        }
        // Without a screen nobody can close the window: as on the Mac, the
        // host ends when its first program has, whatever that started (the
        // dummy driver of the tests).
        if (headless &&
            (session.app->Status() == X86::Application::Exited || session.app->Status() == X86::Application::Failed))
            break;
        menu_script();
        ServeMouseHold();
        // NEO98_HOST_STATS=1 writes a line a second, as the macOS host does:
        // the pictures presented through DirectDraw and the frames the mixer
        // rendered, all and those that were not silence.
        if (stats && *stats && std::chrono::steady_clock::now() >= next_stats)
        {
            next_stats += std::chrono::seconds(1);
            rusage used{}; getrusage(RUSAGE_SELF, &used);
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
            const long long cpu = (used.ru_utime.tv_sec + used.ru_stime.tv_sec) * 100ll + (used.ru_utime.tv_usec + used.ru_stime.tv_usec) / 10000;
            printf("NEO98 HOST stats t=%lld.%02lld presents=%u sound=%llu audible=%llu cpu=%lld.%02lld\n",
                   (long long)elapsed / 1000, ((long long)elapsed % 1000) / 10, session.app->HalPresents(),
                   Sound::Shared().RenderedFrames(), Sound::Shared().AudibleFrames(), cpu / 100, cpu % 100);
            fflush(stdout);
        }
        audio.Rest();
        if(HostDosVm::Wanted('A')&&!(Volume::Wake&&Volume::Wake('A')))HostDosVm::Refuse('A');
        hardware.Pump(*session.app,!options.safe_mode);
        if (options.desktop_session)
        {
            static SDL_Rect screen = usable;
            const SDL_Rect now = LinuxDesktop::Desktop::Screen();
            // Back from the mode of a program; GDK hears of it a little later.
            if (now.w == screen.w && now.h == screen.h) monitor_returns = {};
            // A program sets the mode first and takes the whole screen a moment later.
            static Uint32 mode_seen = 0;
            if ((now.w == screen.w && now.h == screen.h) || desktop.OwnMode()) mode_seen = SDL_GetTicks();
            if ((now.w != screen.w || now.h != screen.h) && SDL_GetTicks() - mode_seen >= 500 && !monitor_mode.Changed() && std::chrono::steady_clock::now() >= monitor_returns && !X86::Application::DosModeBoot() && !X86::Application::HostDisplayPending())
            {
                screen = now;
                X86::Application::SetHostDisplay(now.w, now.h, true);
            }
            static bool agent_asked = false;
            static unsigned agent_tried = 0;
            const unsigned taskbar = agent_asked || (agent_tried && SDL_GetTicks() - agent_tried < 1000) ? 0 : User::FindWindow("Shell_TrayWnd", nullptr);
            if (taskbar && User::IsVisible(taskbar)) agent_tried = SDL_GetTicks() | 1;
            if (taskbar && User::IsVisible(taskbar) && HostDeviceService::Service::SeedFiles())
            {
                agent_asked = true;
                X86::Application::RequestOpen("C:\\WINDOWS\\LINUX.EXE");
            }
            // Explorer crashed: as MSGSRV32 does, start it anew, and the other programs live on.
            // shortcut: Welcome starts again too, and folders open at the end do not come back at the next start; when somebody minds.
            static bool shell_seen = false, shell_left = false;
            static Uint32 shell_asked = 0;
            unsigned ending = 0, code = 0;
            if (!session_end.requested && !X86::Application::SessionCommitted(ending, code) && !X86::Application::DosModeBoot())
            {
                const auto status = session.app->Status();
                if (!shell_left && (status == X86::Application::Exited || status == X86::Application::Failed)) { shell_left = true; session.app->ShellGone(); }
                if (User::FindWindow("Shell_TrayWnd", nullptr)) { shell_seen = true; shell_asked = 0; }
                else if ((shell_seen || shell_left) && (!shell_asked || SDL_GetTicks() - shell_asked > 30000))
                {
                    shell_asked = SDL_GetTicks() | 1;
                    fprintf(stderr, "NEO98 desktop: Explorer is gone and starts again\n");
                    X86::Application::RequestOpen("C:\\WINDOWS\\EXPLORER.EXE");
                }
            }
            desktop.Pump(*session.app);
            SDL_Rect wall{};
            if (Gdi::RECT clip{}; !mouse_hold.released && User::PointerClipActive() && User::PointerClip(&clip))
            {
                int gw = 0, gh = 0, depth = 0, cw = 0, ch = 0, right = 0, bottom = 0;
                User::ScreenMode(gw, gh, depth);
                User::PixelsSize(cw, ch);
                int l = clip.left, t = clip.top, r = clip.right, b = clip.bottom;
                GuestScreenScale::GuestToCanvas(l, t, gw, gh, cw, ch);
                GuestScreenScale::GuestToCanvas(r, b, gw, gh, cw, ch);
                SDL_RenderLogicalToWindow(renderer.get(), float(l), float(t), &wall.x, &wall.y);
                SDL_RenderLogicalToWindow(renderer.get(), float(r), float(b), &right, &bottom);
                wall.w = right - wall.x; wall.h = bottom - wall.y;
            }
            desktop.Confine(wall);
        }
        if (dump_requested)
        {
            dump_requested = 0;
            DescribeProcess(*session.app, 0);
            for (unsigned i = 0; i < X86::Application::ChildCapacity; ++i)
            {
                bool done = false;
                if (auto *child = session.app->ChildApplication(i, done); child && !done)
                    DescribeProcess(*child, i + 1);
            }
            HostDumpInput();
            fflush(stdout);
        }
        if (std::chrono::steady_clock::now() >= next_handoff)
        {
            std::vector<std::string> requests;
            HostSingle::Take(requests);
            for (const auto &request : requests)
            {
                if (seamless_enabled)
                {
                    if (!seamless.Raise())
                        LinuxGtk::Show();
                }
                else
                    LinuxGtk::Show();
                if (request.compare(0, 5, "open ") == 0)
                    HostMenu::Perform("open", request.substr(5).c_str());
                else if (request.compare(0, 3, "in ") == 0)
                {
                    const size_t space = request.find(' ', 3);
                    std::string guest;
                    if (space != std::string::npos && map_host_file(request.substr(space + 1), guest, true))
                        X86::Application::RequestOpen(guest.c_str(), request.substr(3, space - 3).c_str());
                }
                else if (request.compare(0, 9, "activate ") == 0 || request.compare(0, 5, "quit ") == 0)
                {
                    const bool quit = request.compare(0, 5, "quit ") == 0;
                    const auto path = request.substr(quit ? 5 : 9);
                    unsigned windows[User::WindowCapacity], count = 0; bool found = false;
                    if (User::WindowSnapshot(0, windows, User::WindowCapacity, count))
                        for (unsigned i = 0; i < count; ++i)
                        {
                            char program[PATH_MAX] = {};
                            if (!X86::Application::HostWindowProgramPath(windows[i], program, sizeof program) || strcasecmp(path.c_str(), program)) continue;
                            if (quit) User::PostMessage(windows[i], 0x10, 0, 0);
                            else if (!found)
                            {
                                X86::Application::HostActivation(true);
                                X86::Application::RequestForeground(windows[i]);
                                // The foreground can be empty after minimizing;
                                // restore the chosen program's native window.
                                if (seamless_enabled) seamless.Raise(windows[i]);
                            }
                            found = true;
                        }
                    if (!quit && !found) HostMenu::Perform("open-normal", path.c_str());
                    fprintf(stderr, "NEO98 dock %s found=%u\n", quit ? "quit" : "activate", unsigned(found));
                }
            }
            next_handoff = std::chrono::steady_clock::now() + std::chrono::milliseconds(200);
        }
        const auto menu_begin = frame_stats ? std::chrono::steady_clock::now() : start;
        unsigned guest_windows[User::WindowCapacity], guest_count = 0;
        menu.guest_windows.clear();
        if (User::WindowSnapshot(0, guest_windows, User::WindowCapacity, guest_count))
            for (unsigned i = 0; i < guest_count; ++i)
            {
                unsigned h = guest_windows[i];
                if (User::IsVisible(h) && HostSeamless::TaskbarWindow(h))
                {
                    auto title = HostSeamless::WindowTitle(h);
                    if (!title.empty())
                        menu.guest_windows.emplace_back(h, title);
                }
            }
        const char *active_dos = X86::Application::DosSettingsPath(User::GetForegroundWindow());
        if (!active_dos)
            for (unsigned i = 0; i < guest_count; ++i)
                if (User::IsVisible(guest_windows[i]) && (active_dos = X86::Application::DosSettingsPath(guest_windows[i]))) break;
        menu.dos_program = active_dos ? active_dos : "";
        HostMenu::Update(menu);
        HostMenu::Pump();
        if (frame_stats)
            frame_menu_ms += std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - menu_begin).count();
        if (LinuxGtk::redraw)
        {
            display_dirty = true;
            LinuxGtk::redraw = false;
        }
        User::TouchPump();
        const bool embedded_x11 = LinuxGtk::embedded && !seamless_enabled &&
                                  !options.desktop_session;
        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            // The Windows key comes from the grab of the desktop (those events have no window). SDL
            // finds it held when another program gets the rest of a chord, and Start would open.
            if (options.desktop_session && (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) && event.key.windowID &&
                (event.key.keysym.scancode == SDL_SCANCODE_LGUI || event.key.keysym.scancode == SDL_SCANCODE_RGUI)) continue;
            if (event.type == SDL_FINGERDOWN || event.type == SDL_FINGERMOTION || event.type == SDL_FINGERUP)
            {
                if (SDL_GetTouchDeviceType(event.tfinger.touchId) != SDL_TOUCH_DEVICE_DIRECT) continue;
                int window_width = 0, window_height = 0;
                SDL_GetWindowSize(window.get(), &window_width, &window_height);
                float x = 0, y = 0;
                SDL_RenderWindowToLogical(renderer.get(), int(event.tfinger.x * window_width),
                                           int(event.tfinger.y * window_height), &x, &y);
                const unsigned phase = event.type == SDL_FINGERDOWN ? NEO98_TOUCH_DOWN :
                                       event.type == SDL_FINGERUP ? NEO98_TOUCH_UP : NEO98_TOUCH_MOVE;
                if (mouse_hold.released && phase == NEO98_TOUCH_DOWN) continue;
                deliver_touch(event.tfinger.touchId, event.tfinger.fingerId, phase, int(x), int(y),
                              int(event.tfinger.pressure * 1024), event.tfinger.timestamp);
                continue;
            }
            if (getenv("NEO98_INPUT_TRACE") &&
                (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP || event.type == SDL_WINDOWEVENT ||
                 event.type == SDL_MOUSEBUTTONDOWN))
                fprintf(stderr, "NEO98 SDL input type=%x window=%u code=%d focus=%u\n", event.type,
                        event.window.windowID,
                        event.type == SDL_WINDOWEVENT                          ? event.window.event
                        : event.type == SDL_KEYDOWN || event.type == SDL_KEYUP ? event.key.keysym.sym
                                                                               : event.button.button,
                        SDL_GetKeyboardFocus() ? SDL_GetWindowID(SDL_GetKeyboardFocus()) : 0);
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_EXPOSED) uncovered = true;
            if (event.type == SDL_WINDOWEVENT && (event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                                                  event.window.event == SDL_WINDOWEVENT_RESTORED))
                display_dirty = true;
            // The window has the screen: where the picture is in it, as the
            // Mac host says it for the menu's full screen.
            if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED &&
                event.window.windowID == SDL_GetWindowID(window.get()) && menu.fullscreen && !seamless_enabled &&
                width > 0 && height > 0)
            {
                const SDL_Rect guest = guest_area(width, height, event.window.data1, event.window.data2);
                printf("NEO98 HOST view scale=%u fullscreen=1 window=%dx%d guest=%d,%d,%dx%d\n", unsigned(menu.scale),
                       event.window.data1, event.window.data2, guest.x, guest.y, guest.w, guest.h);
                fflush(stdout);
            }
            if (event.type == SDL_QUIT)
                running = false;
            else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
            {
                // In the desktop session the keyboard goes to a Linux window
                // inside Windows' own: the mouse and the foreground stay.
                if (options.desktop_session)
                {
                    User::TouchCancelAll(true);
                    session.app->KeyboardModifiers(0);
                }
                else if (!embedded_x11) lose_focus();
            }
            else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
            {
                if (!embedded_x11) X86::Application::HostActivation(true);
                if (seamless_enabled)
                    if (const unsigned h = seamless.Guest(event.window.windowID); h && h < 0xffff0000u)
                        X86::Application::RequestForeground(h);
            }
            else if (event.type == SDL_WINDOWEVENT && seamless_enabled &&
                     seamless.Contains(event.window.windowID) &&
                     (event.window.event == SDL_WINDOWEVENT_CLOSE ||
                      event.window.event == SDL_WINDOWEVENT_MINIMIZED ||
                      event.window.event == SDL_WINDOWEVENT_RESTORED))
            {
                const unsigned h = seamless.Guest(event.window.windowID);
                if (h && h < 0xffff0000u)
                    User::PostMessage(h, event.window.event == SDL_WINDOWEVENT_CLOSE ? 0x10 : 0x112,
                                      event.window.event == SDL_WINDOWEVENT_MINIMIZED ? 0xf020 : 0xf120, 0);
            }
            else if (event.type == SDL_KEYDOWN && (event.key.keysym.mod & KMOD_CTRL) &&
                     (event.key.keysym.mod & KMOD_SHIFT) && event.key.keysym.sym == SDLK_m)
            {
                HostMenu::ShowLinux();
                session.app->KeyboardModifiers(0);
                session.app->MouseButtons(0, 0, 0);
                buttons = 0;
            }
            else if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_F11 && !options.desktop_session)
                HostMenu::Perform("fullscreen", nullptr);
            else if (event.type == SDL_KEYDOWN && !options.desktop_session && (event.key.keysym.mod & KMOD_CTRL) &&
                     (event.key.keysym.mod & KMOD_SHIFT) && event.key.keysym.sym == SDLK_s)
                HostMenu::Perform("seamless", nullptr);
            else if (event.type == SDL_KEYDOWN && (event.key.keysym.mod & KMOD_CTRL) &&
                     (event.key.keysym.mod & KMOD_SHIFT) && event.key.keysym.sym == SDLK_p)
                HostMenu::Perform("pause", nullptr);
            else if (const auto keys = MediaKeys::Shortcut(event.key.keysym.scancode); options.desktop_session &&
                     (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) && keys.key != SDL_SCANCODE_UNKNOWN)
            {
                const bool down = event.type == SDL_KEYDOWN;
                if (keys.mod && down) LinuxDesktop::Desktop::Press(keys.modifier, keys.mod, true);
                LinuxDesktop::Desktop::Press(keys.key, keys.mod, down);
                if (keys.mod && !down) LinuxDesktop::Desktop::Press(keys.modifier, 0, false);
            }
            else if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP)
            {
                const auto mods = event.key.keysym.mod;
                unsigned usb = (mods & KMOD_LCTRL ? 1 : 0) | (mods & KMOD_LSHIFT ? 2 : 0) |
                               (mods & KMOD_LALT ? 4 : 0) | (mods & KMOD_LGUI ? 8 : 0) |
                               (mods & KMOD_RCTRL ? 16 : 0) | (mods & KMOD_RSHIFT ? 32 : 0) |
                               (mods & KMOD_RALT ? 64 : 0) | (mods & KMOD_RGUI ? 128 : 0);
                const unsigned language = HostKeymap::Language();
                if ((HostKeymap::Live() ? LinuxLayout::alt_gr : language != 0x409) && (mods & KMOD_RALT))
                    usb |= 1;
                if (!machine_paused) session.app->KeyboardModifiers(usb);
                auto key = UsbKeys::Map(event.key.keysym.scancode, language, mods & KMOD_NUM);
                // A key goes up as it went down, also when the layout changed meanwhile.
                if (const auto held = held_keys.find(event.key.keysym.scancode); event.type == SDL_KEYUP && held != held_keys.end())
                    key = {held->second.vk, held->second.scan, held->second.extended};
                // Keys during a pause reach nobody; one held when it began is
                // released when it ends (pause_machine).
                if (key.vk && !machine_paused)
                {
                    if (event.type == SDL_KEYDOWN) held_keys[event.key.keysym.scancode] = {key.vk, key.scan, key.extended};
                    else held_keys.erase(event.key.keysym.scancode);
                    session.app->RawKey(key.vk, 0, event.type == SDL_KEYDOWN, key.scan, key.extended);
                    last_input_time = std::chrono::steady_clock::now();
                }
            }
            else if (event.type == SDL_MOUSEMOTION && !menu.paused && !auto_paused && !machine_paused &&
                     !mouse_hold.released)
            {
                if (seamless_enabled)
                {
                    int x = event.motion.x, y = event.motion.y;
                    mouse_point(event.motion.windowID, x, y);
                    session.app->MouseButtons(x, y, buttons);
                    last_input_time = std::chrono::steady_clock::now();
                    continue;
                }
                // The canvas came up under the pointer, for a game or a screen saver.
                if (options.desktop_session && desktop.Rested(event.motion)) continue;
                // SDL reports where the pointer rests when the window opens. No
                // hand moved it: a screen saver started as the program would
                // take the jump from 0,0 for one and end at once.
                if (last_mouse_x < 0 && !buttons && !event.motion.xrel && !event.motion.yrel && event.motion.which != ScriptMouse)
                {
                    last_mouse_x = event.motion.x;
                    last_mouse_y = event.motion.y;
                    int x = last_mouse_x, y = last_mouse_y, guest_width = 0, guest_height = 0, depth = 0;
                    User::ScreenMode(guest_width, guest_height, depth);
                    GuestScreenScale::CanvasToGuest(x, y, guest_width, guest_height, width, height);
                    session.app->RestPointer(x, y);
                    continue;
                }
                // SDL gives the distance in canvas pixels; the hand's is in
                // points of the window.
                float scale_x = 1, scale_y = 1;
                SDL_RenderGetScale(renderer.get(), &scale_x, &scale_y);
                deliver_motion(event.motion.x, event.motion.y, int(std::lround(event.motion.xrel * scale_x)),
                               int(std::lround(event.motion.yrel * scale_y)));
            }
            else if ((event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) && !machine_paused)
            {
                if (options.desktop_session) event.button.button = Uint8(desktop.Button(event.button.button));
                if (options.desktop_session) desktop.Hold(event.button);
                if (event.type == SDL_MOUSEBUTTONDOWN && !seamless_enabled && LinuxGtk::embedded && !options.desktop_session)
                {
                    // Presenting the GTK shell also queues focus for GTK's
                    // internal window, after our SDL focus request. A canvas
                    // click only needs to raise the shell before focusing SDL.
                    gdk_window_raise(gtk_widget_get_window(LinuxGtk::shell));
                    LinuxGtk::FocusCanvas();
                }
                // Let go, the mouse is the window's again with a press.
                if (mouse_hold.released)
                {
                    if (event.type != SDL_MOUSEBUTTONDOWN) continue;
                    MouseCapture("press");
                }
                buttons =
                    HostMouseButtons::Apply(buttons, event.button.button, event.type == SDL_MOUSEBUTTONDOWN);
                int x = event.button.x, y = event.button.y;
                mouse_point(event.button.windowID, x, y);
                if (!seamless_enabled)
                {
                    // SDL reports movement separately: for a program that
                    // recentres or DirectInput's exclusive mouse the press is
                    // where the guest's pointer stands, without movement.
                    int guest_width = 0, guest_height = 0, depth = 0;
                    User::ScreenMode(guest_width, guest_height, depth);
                    if (MouseRecentres() || X86::Application::DinputMouseExclusive())
                    {
                        Gdi::POINT at{};
                        User::CursorPosition(&at);
                        x = at.x;
                        y = at.y;
                    }
                    int gx = x, gy = y;
                    GuestScreenScale::GuestToCanvas(gx, gy, guest_width, guest_height, width, height);
                    last_mouse_x = gx;
                    last_mouse_y = gy;
                    const Gdi::POINT motion{};
                    session.app->MouseButtons(x, y, buttons, &motion);
                }
                else
                    session.app->MouseButtons(x, y, buttons);
                last_input_time = std::chrono::steady_clock::now();
            }
            else if (event.type == SDL_MOUSEWHEEL && !machine_paused)
            {
                const double sign = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
                const auto step = host_wheel.Convert(sign * event.wheel.preciseY,
                    sign * event.wheel.preciseX, User::CaptureOperation(0), User::GetForegroundWindow(),
                    double(menu.scale), SDL_GetTicks64());
                if (step.kind == HostWheelStep::Notches) session.app->MouseWheel(step.steps);
                else if (step.kind == HostWheelStep::Scroll) session.app->MouseScroll(step.out.y, step.out.x, step.out.flags);
            }
            else if (event.type == SDL_DROPFILE && options.desktop_session)
            {
                sdl_dropped.push_back(event.drop.file);
                SDL_free(event.drop.file);
            }
            else if (event.type == SDL_DROPCOMPLETE && options.desktop_session)
                drop_files(std::exchange(sdl_dropped, {}));
            else if (event.type == SDL_DROPFILE)
            {
                HostMenu::Perform("open", event.drop.file);
                SDL_free(event.drop.file);
            }
        }
        HostMenu::Request request;
        while (HostMenu::Next(request))
        {
            using Action = HostMenu::Action;
            if (getenv("NEO98_MENU_TRACE"))
                fprintf(stderr, "NEO98 menu action=%u value=%d path=%s\n", unsigned(request.action),
                        request.value, request.path.c_str());
            if (request.action == Action::Quit)
                running = false;
            else if (request.action == Action::DosSettings)
            {
                std::string path = request.path.empty() ? menu.dos_program : request.path;
                if (!path.empty() && !HostSystemFont::GuestPath(path.c_str())) {
                    std::string guest;
                    if (!map_host_file(path, guest, true)) continue;
                    path = std::move(guest);
                }
                const unsigned owner = User::GetForegroundWindow();
                const char *active = X86::Application::DosSettingsPath(owner);
                session.app->RequestDosSettings(path.c_str(), active && path == active ? owner : 0);
            }
            else if (request.action == Action::Reboot)
            {
                reboot = true;
                safe_mode_next = request.value;
                running = false;
            }
            else if (request.action == Action::Pause)
            {
                menu.paused = !menu.paused;
                pause_machine(menu.paused || auto_paused, "menu");
            }
            else if (request.action == Action::NetworkListen)
            {
                session.network.SetListen(request.value ? "any" : "127.0.0.1");
                menu.net_listen = session.network.ListenPolicy();
                printf("NEO98 network listen=%s (new listeners)\n", menu.net_listen.c_str());
            }
            else if (request.action == Action::Network)
            {
                menu.online = request.value;
                session.network.SetOnline(menu.online);
            }
            else if (request.action == Action::Wifi)
            {
                menu.wifi = request.value;
                hardware.SetWifi(menu.wifi);
            }
            else if (request.action == Action::Microphone)
            {
                menu.microphone = request.value;
                Sound::Microphone::SetEnabled(menu.microphone);
                printf("NEO98 HOST microphone %s\n", menu.microphone ? "on" : "off");
                fflush(stdout);
            }
            else if (request.action == Action::SoundFont)
            {
                std::string error;
                const bool okay = HostSoundFont::Choose(request.path, error);
                printf("NEO98 HOST soundfont %s: %s\n", request.path.empty() ? "(built-in tones)" : request.path.c_str(),
                       okay ? "loaded" : error.c_str());
                fflush(stdout);
                if (okay) menu.soundfont = menu.soundfont_kept = request.path;
                else HostMenu::Notice("Could not use the SoundFont", (error + " The instruments were not changed.").c_str());
            }
            else if (request.action == Action::ExtraSoundFont)
            {
                std::string error;
                const bool okay = HostSoundFont::ChooseExtra(request.path, error);
                printf("NEO98 HOST extra soundfont %s: %s\n", request.path.empty() ? "(none)" : request.path.c_str(),
                       okay ? "loaded" : error.c_str());
                fflush(stdout);
                if (okay) menu.extra_soundfont = menu.extra_soundfont_kept = request.path;
                else HostMenu::Notice("Could not use the SoundFont", (error + " The instruments were not changed.").c_str());
            }
            else if (request.action == Action::Report)
                session.Report("host-request");
            else if (request.action == Action::Preferences)
            {
                LinuxGtk::Preferences();
            }
            else if (request.action == Action::CtrlAltDelete)
                X86::Application::RequestCtrlAltDelete();
            else if (request.action == Action::SendKey)
            {
                X86::Application::HostActivation(true);
                HostSendKey::Send(*session.app, request.value);
                last_input_time = std::chrono::steady_clock::now();
                if (menu.seamless)
                    seamless.Raise();
                else
                    LinuxGtk::FocusCanvas();
            }
            else if (request.action == Action::Fullscreen)
            {
                menu.fullscreen = !menu.fullscreen;
                if (menu.fullscreen && seamless_enabled)
                {
                    fullscreen_from_seamless = true;
                    set_seamless(false);
                }
                LinuxGtk::Fullscreen(menu.fullscreen);
                if (!menu.fullscreen && fullscreen_from_seamless)
                {
                    fullscreen_from_seamless = false;
                    set_seamless(true);
                }
            }
            else if (request.action == Action::Scale)
            {
                if (menu.seamless)
                    set_seamless(false);
                menu.scale = request.value;
                resize_after_frame = true;
            }
            else if (request.action == Action::FrameLimit)
            {
                menu.frame_limit = unsigned(request.value);
                X86::Application::SetFrameLimit(menu.frame_limit);
                printf("NEO98 HOST frame limit %s\n", HostRefresh::LimitText(menu.frame_limit).c_str());
                fflush(stdout);
            }
            else if (request.action == Action::RefreshRate)
            {
                menu.refresh = unsigned(request.value);
                follow_monitor(true);
            }
            else if (request.action == Action::Seamless)
            {
                if (!menu.seamless && !seamless.Supported(window.get()))
                {
                    LinuxGtk::Notice(
                        "Nahtlose Ansicht",
                        "The active window driver does not support seamless windows.");
                    continue;
                }
                if (menu.fullscreen)
                {
                    menu.fullscreen = false;
                    LinuxGtk::Fullscreen(false);
                }
                fullscreen_from_seamless = false;
                set_seamless(!menu.seamless);
            }
            else if (request.action == Action::SeamlessTaskbar)
            {
                menu.seamless_taskbar = !menu.seamless_taskbar;
                X86::Application::SetHostWorkArea(menu.seamless && !menu.seamless_taskbar);
            }
            else if (request.action == Action::SeamlessWindows)
            {
                menu.seamless_windows = !menu.seamless_windows;
                seamless.Close();
            }
            else if (request.action == Action::SeamlessIcons)
                menu.seamless_icons = !menu.seamless_icons;
            else if (request.action == Action::SeamlessDock)
            {
                menu.seamless_dock = !menu.seamless_dock;
                seamless.Close();
            }
            else if (request.action == Action::WheelFocus)
            {
                menu.wheel_focus = !menu.wheel_focus;
                User::SetWheelToPointer(!menu.wheel_focus);
            }
            else if (request.action == Action::PauseUnfocused)
                menu.pause_unfocused = !menu.pause_unfocused;
            else if (request.action == Action::GuestWindow)
            {
                X86::Application::RequestForeground(request.value);
                if (menu.seamless)
                    seamless.Raise(request.value);
                else
                    LinuxGtk::Show();
            }
            else if (request.action == Action::Minimize)
            {
                if (menu.seamless)
                    User::PostMessage(User::GetForegroundWindow(), 0x112, 0xf020, 0);
                else if (LinuxGtk::shell)
                    gtk_window_iconify(GTK_WINDOW(LinuxGtk::shell));
            }
            else if (request.action == Action::StartMenu)
            {
                X86::Application::HostActivation(true);
                const unsigned tray = User::FindWindow("Shell_TrayWnd", nullptr);
                const unsigned button = tray ? User::FindWindowEx(tray, 0, "Button", nullptr) : 0;
                if (seamless_enabled && !menu.seamless_taskbar && button)
                {
                    User::PostMessage(button, 0x201, 1, 10 | (10 << 16));
                    User::PostMessage(button, 0x202, 0, 10 | (10 << 16));
                }
                else
                {
                    Gdi::RECT bar = {};
                    if (tray && User::GetWindowRect(tray, &bar))
                    {
                        session.app->MouseButtons(std::max(0, bar.left) + 20, std::max(0, bar.top) + 14, 1);
                        session.app->MouseButtons(std::max(0, bar.left) + 20, std::max(0, bar.top) + 14, 0);
                    }
                }
            }
            else if (request.action == Action::Edit)
            {
                X86::Application::HostActivation(true);
                session.app->Key(request.value, 0, false, true);
                session.app->KeyUp(request.value);
                session.app->KeyboardModifiers(0);
                if (menu.seamless)
                    seamless.Raise();
                else
                    LinuxGtk::FocusCanvas();
            }
            else if (request.action == Action::MouseRelease)
            {
                SDL_SetRelativeMouseMode(SDL_FALSE);
                SDL_CaptureMouse(SDL_FALSE);
                session.app->KeyboardModifiers(0);
                session.app->MouseButtons(0, 0, 0);
                buttons = 0;
            }
            else if (request.action == Action::ComPort)
            {
                const std::string name = "NEO98_COM" + std::to_string(request.value);
                if (request.path.empty())
                    unsetenv(name.c_str());
                else
                    setenv(name.c_str(), request.path.c_str(), 1);
                menu.com[request.value - 1] = request.path;
            }
            else if (request.action == Action::Open)
            {
                if (request.path.find_first_of("\r\n") != std::string::npos)
                { LinuxGtk::Notice("Open program", "The filename contains a line break."); continue; }
                if (LinuxTypes::Link(request.path)) { X86::Application::RequestOpen(request.path.c_str()); continue; }
                if (options.desktop_session && hardware.IsImage(request.path))
                {
                    char letter = 0; unsigned found = 0;
                    const std::string error = hardware.Insert(request.path, *session.app, letter);
                    if (!error.empty()) { LinuxGtk::Notice("Disc image", error.c_str()); continue; }
                    // Explorer starts a CD that has something to start.
                    const std::string root = std::string(1, letter) + ":\\";
                    if (letter == 'A' || Files::System().Lookup((root + "AUTORUN.INF").c_str(), found)) X86::Application::RequestOpen(root.c_str());
                    continue;
                }
                if (HostCdImage::IsImage(request.path))
                { HostMenu::Perform("cdrom", request.path.c_str()); continue; }
                auto guest = HostSystemFont::GuestPath(request.path.c_str()) ? request.path
                                                                             : GuestPath(request.path, roots);
                if (guest.empty())
                    map_host_file(request.path, guest, true);
                if (!guest.empty())
                    X86::Application::RequestOpen(guest.c_str());
                else
                    LinuxGtk::Notice("Open program", "Could not open the file.");
            }
            else if (request.action == Action::ChooseDriveD)
            {
                // A read-only D: stays read-only with another folder.
                const bool writable = !(Volume::Mounted('D') && Volume::Type('D') == Volume::Fixed && !Volume::Writable('D'));
                auto drive = std::make_unique<HostVolume::Drive>();
                if (drive->Open(request.path.c_str(), writable, "HOST"))
                {
                    CdAudio::Stop('D');
                    CdAudio::Insert('D', nullptr);
                    Volume::Mount('D', drive.get(), Volume::Fixed, writable);
                    clipboard_drives.push_back(std::move(drive));
                    roots['D'] = request.path;
                    menu.drive_d = added_drive_d = request.path;
                    if (menu.cdrom_letter == 'D')
                    {
                        menu.cdrom.clear();
                        menu.cdrom_letter = 0;
                        changed_cdroms['D'].clear();
                        session.discs.erase('D');
                    }
                    session.app->ChangeMedium('D');
                    session.RefreshDos(&roots);
                }
                else
                    LinuxGtk::Notice("Drive D:", "Could not mount the folder.");
            }
            else if (request.action == Action::InsertCdrom)
            {
                const char letter = menu.cdrom_letter ? menu.cdrom_letter : 'E';
                if (Volume::Mounted(letter) && !menu.cdrom_letter)
                {
                    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "NEO98",
                                             "Drive E: is already in use.", window.get());
                    continue;
                }
                std::string error;
                auto image = std::make_unique<HostCdImage::Image>();
                auto folder = std::make_unique<HostVolume::Drive>();
                if (HostSettings::IsDirectory(request.path) &&
                    folder->Open(request.path.c_str(), false, "CDROM"))
                {
                    CdAudio::Stop(letter);
                    CdAudio::Insert(letter, nullptr);
                    Volume::Mount(letter, folder.get(), Volume::Cdrom, false);
                    cd.reset();
                    clipboard_drives.push_back(std::move(folder));
                    roots[letter] = request.path;
                    menu.cdrom = request.path;
                    menu.cdrom_letter = letter;
                    changed_cdroms[letter] = request.path;
                    session.app->ChangeMedium(letter);
                    session.discs[letter] = request.path;
                    session.RefreshDos(&roots);
                }
                else if (image->Open(request.path.c_str(), error))
                {
                    CdAudio::Stop(letter);
                    CdAudio::Insert(letter, nullptr);
                    Volume::Mount(letter, nullptr, Volume::Cdrom, false);
                    cd = std::move(image);
                    Volume::Mount(letter, cd.get(), Volume::Cdrom, false);
                    CdAudio::Insert(letter, cd.get());
                    roots.erase(letter);
                    menu.cdrom = request.path;
                    menu.cdrom_letter = letter;
                    changed_cdroms[letter] = request.path;
                    session.app->ChangeMedium(letter);
                    session.discs[letter] = request.path;
                    session.RefreshDos(&roots);
                }
                else
                    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "CD-ROM", error.c_str(), window.get());
            }
            else if (request.action == Action::EjectCdrom && menu.cdrom_letter)
            {
                const char letter = menu.cdrom_letter;
                CdAudio::Stop(letter);
                CdAudio::Insert(letter, nullptr);
                Volume::Mount(letter, nullptr, Volume::Cdrom, false);
                session.app->ChangeMedium(letter);
                cd.reset();
                roots.erase(letter);
                changed_cdroms[letter].clear();
                session.discs.erase(letter);
                session.RefreshDos(&roots);
                menu.cdrom.clear();
                menu.cdrom_letter = 0;
            }
        }
        const bool host_focused =
            LinuxGtk::Active() || (options.desktop_session && desktop.HasFocus()) ||
            (seamless_enabled ? seamless.HasFocus() : SDL_GetKeyboardFocus() == window.get());
        // X11 can move focus between the GTK shell and its SDL child on
        // a click. Only leaving both windows should dismiss guest menus.
        // Check every frame since GTK can lose focus without another SDL event.
        if (embedded_x11 && host_focused != desktop_active)
        {
            if (host_focused) X86::Application::HostActivation(true);
            else lose_focus();
        }
        desktop_active = host_focused;
        const bool focused = focus_script >= 0 ? focus_script != 0 : host_focused;
        const bool pause_now = menu.pause_unfocused && !focused;
        if (auto_paused != pause_now)
        {
            auto_paused = pause_now;
            pause_machine(menu.paused || auto_paused, pause_now ? "NEO98 lost the focus" : "NEO98 has the focus again");
        }
        pause_machine(menu.paused || auto_paused, "the host");
        const auto pump_begin = frame_stats ? std::chrono::steady_clock::now() : start;
        if (!menu.paused && !auto_paused)
            session.app->Pump(8);
        if (frame_stats)
            frame_pump_ms += std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - pump_begin).count();
        // Publish acquisition changes made by this guest turn before a script
        // observes its title or sends the next input packet.
        ServeMouseHold();
        input.Pump(session, window.get());
        {
            const auto now = std::chrono::steady_clock::now();
            if (input.last_input > last_input_time) last_input_time = input.last_input;
            if (const unsigned calls = HostPacing::TotalCalls(*session.app); calls != last_calls)
            {
                last_calls = calls;
                last_call_time = now;
            }
            // A deliberate pause is not time spent answering guest input.
            if (machine_paused) last_call_time = now;
            const bool input_waiting = last_input_time > last_call_time;
            // It tells of seconds, so it need not look at every thread each turn.
            static bool runnable = false;
            static auto looked = start;
            if (now - looked >= std::chrono::milliseconds(100)) { runnable = session.app->SystemRunnable(); looked = now; }
            const bool waiting = !machine_paused && (input_waiting || runnable);
            HostHang::Observe(waiting_since, was_waiting, now, last_call_time, last_input_time, input_waiting, waiting);
            const bool stalled = waiting && now - waiting_since >= std::chrono::seconds(3);
            const unsigned stalled_seconds =
                stalled ? unsigned(std::chrono::duration_cast<std::chrono::seconds>(now - waiting_since).count()) : 0;
            if (stalled != hang_now)
            {
                fprintf(stderr, "NEO98 HOST hang %s\n", stalled ? "begin" : "end");
                fflush(stderr);
            }
            // The window title says it, as on macOS.
            if (LinuxGtk::shell && (stalled != hang_now || stalled_seconds != hang_seconds_shown))
            {
                const std::string name = "Neo98";
                const std::string title =
                    stalled ? name + " [unresponsive for " + std::to_string(stalled_seconds) + " s]" : name;
                gtk_window_set_title(GTK_WINDOW(LinuxGtk::shell), title.c_str());
            }
            hang_now = stalled;
            hang_seconds_shown = stalled_seconds;
        }
        std::vector<std::pair<std::string, std::string>> failures;
        failures.swap(dos_failures);
        for (const auto &failure : failures)
        {
            printf("NEO98 HOST DOS failure %s: %s\n", failure.first.c_str(), failure.second.c_str());
            fflush(stdout);
            if (const char *action = getenv("NEO98_DOS_FAILURE_ACTION")) {
                if (!strcmp(action, "settings")) session.app->RequestDosSettings(failure.first.c_str());
                if (!strcmp(action, "retry")) {
                    X86::Application::RequestOpen(failure.first.c_str());
                    unsigned windows[User::WindowCapacity], count = 0;
                    if (User::WindowSnapshot(0, windows, User::WindowCapacity, count))
                        for (unsigned i = 0; i < count; ++i)
                            if (User::WindowProcess(windows[i]) == session.app->process_id) {
                                User::PostMessage(windows[i], 0, 0, 0);
                                break;
                            }
                }
                continue;
            }
            LinuxGtk::Window("window 'DOS program'\nrow\nicon error\ntext " + LinuxWindow::Quoted(LinuxWindow::Plain(failure.second.substr(0, 900))) +
                                 "\nend\nrow center\nbutton Close name=close default cancel\nbutton '&Settings...' name=dos-settings\nbutton &Restart name=open\nend\n",
                [path = failure.first](const std::string &name, const std::string &, bool closed) { if (closed && !name.empty() && name != "close") HostMenu::Perform(name.c_str(), path.c_str()); });
        }
        if (X86::Application::SessionCloses()) { desktop.CloseAll(); X86::Application::SessionClosed(); }
        // The machine goes when ExitWindowsEx has run to its end (the hook),
        // or, as on macOS, when the shell ended on WM_ENDSESSION of an
        // ExitWindowsEx another process runs. The agreed session alone is not
        // the end: USER still plays "SystemExit" to its end after it.
        unsigned end_flags = 0, end_code = 0;
        if (session_end.requested || (session.app->Status() == X86::Application::Exited &&
                                      X86::Application::SessionCommitted(end_flags, end_code)))
        {
            printf("NEO98 HOST exitwindows flags=%08x code=%u\n", session_end.requested ? session_end.flags : end_flags,
                   session_end.requested ? session_end.code : end_code);
            fflush(stdout);
            reboot = !((session_end.requested ? session_end.flags : end_flags) & 9) ||
                     ((session_end.requested ? session_end.flags : end_flags) & 2);
            dos_mode_next = (session_end.requested ? session_end.code : end_code) == X86::Application::SessionExitToDos;
            // Log Off ends the session as on every Linux desktop; Shut Down
            // and Restart are for yesterdesk-session to carry out.
            const unsigned end = session_end.requested ? session_end.flags : end_flags;
            if (options.desktop_session && !(end & 0xb) && !dos_mode_next) reboot = false;
            relaunch = options.desktop_session && !dos_mode_next && X86::Application::SessionRestartsWindows();
            if (relaunch) { reboot = true; desktop.Away(); }
            power_off = options.desktop_session && !reboot && (end & 9);
            exitwindows_reboot = reboot;
            windows_ended = true;
            restart_pc = options.desktop_session && reboot && !dos_mode_next && !relaunch;
            if (restart_pc) reboot = false;
            running = false;
        }
        clipboard.Pump();
        const bool mouse_in_guest = SDL_GetMouseFocus() == window.get();
        if (options.desktop_session && !last_console)
        {
            // X11 shows the pointer, so it is the same one over Linux windows.
            User::ShowPointer(false);
            seamless.Pointer();
        }
        else if (!seamless_enabled)
        {
            User::ShowPointer(script_cursor && mouse_in_guest && !last_console);
            SDL_ShowCursor(mouse_in_guest && !last_console ? SDL_DISABLE : SDL_ENABLE);
        }
        const auto render_begin = frame_stats ? std::chrono::steady_clock::now() : start;
#ifdef NEO98_WITH_OPENGL
        scanout_enabled = opengl_desktop && !seamless_enabled;
#endif
        texture_dirty |= User::Render();
        if (frame_stats)
            frame_render_ms += std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - render_begin).count();
        User::PixelsSize(width, height);
        texture_dirty |= last_frame != User::FrameSerial();
        if (options.desktop_session) texture_dirty |= desktop.Moved();
        last_frame = User::FrameSerial();
        const unsigned char *pixels = reinterpret_cast<const unsigned char *>(session.app->ConsolePixels());
        texture_dirty |=
            pixels != last_console || (pixels && last_console_hash != session.app->ConsoleFrameHash());
        last_console_hash = session.app->ConsoleFrameHash();
        last_console = pixels;
        if (pixels)
        {
            if (!User::DisplayPower())
            {
                width = 800;
                height = 600;
            }
        }
        else if (!User::DeferScreenRead())
            pixels = User::Pixels();
        // A DOS program on the whole screen: the monitor in its mode, and on it
        // the picture of the machine instead of the one stretched for Windows.
        const unsigned *dos_picture = nullptr; unsigned dos_w = 0, dos_h = 0;
        const auto *dos = options.desktop_session && !User::DisplayPower() ? X86::Application::FullscreenDosVm() : nullptr;
        if (dos && whole_monitor && dos->DosVmPicture(dos_picture, dos_w, dos_h))
        {
            // The text and the 200 lines of VGA are 400 lines on the monitor.
            int w = int(dos_w), h = int(dos_h), x = 0, y = 0;
            if (h == 400 || h == 200) { w = w == 320 || w == 640 ? 640 : 720; h = 400; }
            else if (h < 480) { w = 640; h = 480; }
            if (monitor_mode.Set(w, h, x, y)) { printf("NEO98 HOST DOS mode %dx%d for %ux%u\n", w, h, dos_w, dos_h); fflush(stdout); display_dirty = true; }
            pixels = reinterpret_cast<const unsigned char *>(dos_picture);
            width = int(dos_w); height = int(dos_h);
        }
        // The mode a game or a screen saver chose for itself. One the user chose
        // is no longer the size of the host (LinuxControl::Panel::Monitor).
        else if (whole_monitor && !X86::Application::DosModeBoot() && !User::DisplayPower())
        {
            int own_w = 0, own_h = 0, w = 0, h = 0, depth = 0, x = 0, y = 0;
            X86::Application::HostDisplay(own_w, own_h);
            User::ScreenMode(w, h, depth);
            if (own_w && !X86::Application::HostDisplayPending() && (w != own_w || h != own_h))
            {
                if (monitor_mode.Set(w, h, x, y, false))
                {
                    printf("NEO98 HOST monitor %dx%d\n", w, h); fflush(stdout);
                    display_dirty = true;
                    // X pushed the pointer onto the smaller monitor. No hand did: a screen saver would end.
                    Display *x11 = gdk_x11_get_default_xdisplay();
                    Window at = 0; int px = 0, py = 0, in_x = 0, in_y = 0; unsigned held = 0;
                    if (XQueryPointer(x11, DefaultRootWindow(x11), &at, &at, &px, &py, &in_x, &in_y, &held) && (px - x != last_mouse_x || py - y != last_mouse_y))
                    {
                        LinuxDesktop::Desktop::at_x = last_mouse_x = px - x;
                        LinuxDesktop::Desktop::at_y = last_mouse_y = py - y;
                        session.app->RestPointer(last_mouse_x, last_mouse_y);
                    }
                }
            }
            else if (monitor_mode.Changed())
            {
                monitor_mode.Restore();
                monitor_returns = std::chrono::steady_clock::now() + std::chrono::seconds(3);
                display_dirty = true;
            }
            else monitor_mode.Restore(); // the next one asks again
        }
        desktop.Borrowed(monitor_mode.Changed() || std::chrono::steady_clock::now() < monitor_returns);
        // As Windows 98 did: a crash or a power cut costs seconds of settings, not the session's.
        if (options.desktop_session && std::chrono::steady_clock::now() - registry_saved >= std::chrono::seconds(10))
        {
            Registry::Flush();
            registry_saved = std::chrono::steady_clock::now();
        }
        if (resize_after_frame && !menu.paused && !auto_paused)
        {
            frame_window(width, height, true);
            resize_after_frame = false;
            display_dirty = true;
        }
        int overlay_width = 0, overlay_height = 0;
        unsigned overlay_serial = 0;
        const bool program_view = last_console || User::ScreenModeActive() || User::ExclusiveMode() ||
                                  User::Overlay(overlay_width, overlay_height, overlay_serial) != nullptr;
        if (frame_stats)
        {
            const auto now = std::chrono::steady_clock::now();
            const double seconds = std::chrono::duration<double>(now - frame_sample).count();
            if (seconds >= 1)
            {
                const unsigned presents = session.app->HalPresents();
                fprintf(stderr, "NEO98 FRAMES seconds=%.6f presents=%u fps=%.3f displayed=%llu "
                        "display_fps=%.3f calls=%u pump_ms=%.3f render_ms=%.3f menu_ms=%.3f\n",
                        seconds, presents - frame_presents, (presents - frame_presents) / seconds,
                        presentations - frame_displayed, (presentations - frame_displayed) / seconds,
                        session.app->ApiCalls(), frame_pump_ms, frame_render_ms, frame_menu_ms);
                frame_sample = now;
                frame_presents = presents;
                frame_displayed = presentations;
                frame_pump_ms = frame_render_ms = frame_menu_ms = 0;
            }
        }
        if (std::chrono::steady_clock::now() - refresh_asked >= std::chrono::seconds(1)) follow_monitor(false);
        bool native_view = menu.seamless && !menu.fullscreen && !program_view;
        if (native_view)
        {
            int wanted_width = 0, wanted_height = 0;
            X86::Application::HostDisplay(wanted_width, wanted_height);
            const auto area = seamless.Area(window.get());
            if (!X86::Application::HostDisplayPending() && !wanted_width)
            {
                menu.seamless = native_view = false;
            }
            else
            {
                if (wanted_width != area.w || wanted_height != area.h)
                    X86::Application::SetHostDisplay(area.w, area.h, true);
                native_view = width == area.w && height == area.h;
            }
        }
        if (native_view != seamless_enabled)
        {
            show_seamless(native_view);
            fprintf(stderr, "NEO98 seamless presentation=%d program=%d\n", native_view, program_view);
        }
        if (seamless_enabled)
        {
            const auto now = std::chrono::steady_clock::now();
            if (now - last_present >= present_interval)
            {
                seamless.Present(window.get(), menu, pixels, texture_dirty || display_dirty || uncovered);
                uncovered = false;
                last_present = now;
                texture_dirty = display_dirty = false;
                if (const char *path = getenv("NEO98_SEAMLESS_DUMP"))
                    seamless.Describe(path);
            }
            if (options.seconds &&
                std::chrono::steady_clock::now() - start >= std::chrono::seconds(options.seconds))
            {
                expired = true;
                break;
            }
            if (machine_paused || !session.app->SystemRunnable())
                SDL_Delay(1);
            continue;
        }
        if (!follow_canvas())
            return 1;
        const auto now = std::chrono::steady_clock::now();
        if ((texture_dirty || display_dirty || uncovered) && now - last_present >= present_interval)
        {
            bool gpu_shown = false;
#ifdef NEO98_WITH_OPENGL
            if (!pixels && opengl_desktop && !machine_paused)
            {
                int output_width = 0, output_height = 0;
                SDL_GetWindowSize(window.get(), &output_width, &output_height);
                gpu_shown = HostOpenGL::Present(User::ScanoutBits(), output_width, output_height, whole_monitor, display_dirty || uncovered);
                gpu_presentations += gpu_shown;
            }
            if (opengl_desktop && !gpu_shown) HostOpenGL::Hide();
#endif
            if (gpu_shown) { changes.Forget(); if (options.desktop_session) desktop.OnCanvas(); }
            else
            {
                bool shown = false; // already, or nothing changed
                if (!pixels) pixels = User::Pixels();
                // A machine that stands shows its picture dimmed, with the
                // mark of the pause over it, as on macOS.
                if (machine_paused && !seamless_enabled && pixels && width > 0 && height > 0)
                {
                    static std::vector<unsigned char> paused_copy;
                    const size_t bytes = size_t(width) * height * 4;
                    paused_copy.assign(pixels, pixels + bytes);
                    for (size_t i = 0; i < bytes; i += 4)
                        for (size_t c = 0; c < 3; ++c) paused_copy[i + c] = (unsigned char)(paused_copy[i + c] * 2 / 5);
                    const int unit = std::max(2, height / 150), cx = width / 2, cy = height / 2;
                    PauseMark(cx, cy, unit, [&](int x, int y, int w, int h, bool light) {
                        const unsigned char shade = light ? 255 : 24;
                        for (int row = std::max(0, y); row < std::min(height, y + h); ++row)
                            for (int column = std::max(0, x); column < std::min(width, x + w); ++column)
                            {
                                unsigned char *at = &paused_copy[(size_t(row) * width + column) * 4];
                                at[0] = at[1] = at[2] = shade;
                            }
                    });
                    // NEO98_HOST_PAUSE_PROBE=1 tells once a pause what the
                    // guest drew and what the window shows: a corner, the left
                    // bar of the mark and a grid of five by five points
                    // without the middle one (tools/test_pause_host.py).
                    static const bool probe = getenv("NEO98_HOST_PAUSE_PROBE") != nullptr;
                    if (probe && !pause_drawn)
                    {
                        const auto at = [&](const unsigned char *bits, int x, int y) {
                            return *reinterpret_cast<const unsigned *>(bits + (size_t(y) * width + x) * 4) & 0xffffff;
                        };
                        const int bar_x = cx - 22 * unit + 16 * unit, bar_y = cy - 20 * unit + 13 * unit;
                        printf("NEO98 HOST pause picture guest=%06x shown=%06x bar=%06x\n", at(pixels, 2, 2),
                               at(paused_copy.data(), 2, 2), at(paused_copy.data(), bar_x, bar_y));
                        printf("NEO98 HOST pause grid");
                        for (int gy = 0; gy < 5; ++gy)
                            for (int gx = 0; gx < 5; ++gx)
                            {
                                if (gx == 2 && gy == 2) continue;
                                const int px = (2 * gx + 1) * width / 10, py = (2 * gy + 1) * height / 10;
                                printf(" %d,%d=%06x>%06x", px, py, at(pixels, px, py), at(paused_copy.data(), px, py));
                            }
                        printf("\n");
                        fflush(stdout);
                    }
                    pause_drawn = true;
                    pixels = paused_copy.data();
                    texture_dirty = true;
                }
                {
                    SDL_Rect part{0, 0, width, height};
                    if (options.desktop_session && pixels)
                    {
                        int shown_w = 0, shown_h = 0;
                        SDL_GetWindowSize(window.get(), &shown_w, &shown_h);
                        int left = 0, top = 0, right = width, bottom = height;
                        const bool all = display_dirty || pixels != User::Pixels();
                        if (pixels == User::Pixels()) User::TakeTouched(left, top, right, bottom);
                        const Gdi::RECT touched = all ? Gdi::RECT{0, 0, width, height} : Gdi::RECT{left, top, right, bottom};
                        // A program in a mode of its own gets it enlarged, on the canvas.
                        int mode_w = 0, mode_h = 0, mode_depth = 0;
                        User::ScreenMode(mode_w, mode_h, mode_depth);
                        const bool in_windows = pixels == User::Pixels() && !monitor_mode.Changed() && shown_w == width && shown_h == height &&
                                                mode_w == width && mode_h == height &&
                                                host_shot_path.empty() && desktop.Show(pixels, touched);
                        const bool hidden = !in_windows && desktop.OwnMode();
                        if (in_windows || hidden) changes.Forget();
                        else desktop.OnCanvas();
                        SDL_Surface *surface = !in_windows && !hidden && software && shown_w == width && shown_h == height && host_shot_path.empty() ? LinuxCanvas::Surface(window.get(), width, height) : nullptr;
                        const bool copy = surface;
                        if (copy != copied || display_dirty || (copy && uncovered)) changes.Forget();
                        copied = copy;
                        part = in_windows || hidden ? SDL_Rect{} : changes.Next(reinterpret_cast<const uint32_t *>(pixels), width, height, {left, top, right, bottom},
                                            copy ? static_cast<uint32_t *>(surface->pixels) : nullptr, copy ? size_t(surface->pitch) / 4 : 0);
                        shown = in_windows || hidden || (!part.h && !uncovered) || (copy && !SDL_UpdateWindowSurfaceRects(window.get(), &part, 1));
                        if (copy && !shown) changes.Forget();
                    }
                    if ((texture_dirty || options.desktop_session) && !shown)
                    {
                        if (part.h) SDL_UpdateTexture(texture.get(), &part, pixels + (size_t(part.y) * width + part.x) * 4, width * 4);
                        ++uploads;
                    }
                    if (!shown)
                    {
                        SDL_RenderClear(renderer.get());
                        SDL_RenderCopy(renderer.get(), LinuxCanvas::Enlarge(renderer.get(), texture.get(), enlarged, width, height), nullptr, nullptr);
                    }
                }
                if (!host_shot_path.empty())
                {
                    // The whole window in its own pixels, bars included.
                    int out_w = 0, out_h = 0;
                    SDL_GetRendererOutputSize(renderer.get(), &out_w, &out_h);
                    std::vector<uint32_t> shot(size_t(std::max(out_w, 0)) * std::max(out_h, 0));
                    SDL_RenderSetLogicalSize(renderer.get(), 0, 0);
                    SDL_RenderSetViewport(renderer.get(), nullptr);
                    if (!shot.empty() && !SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_ARGB8888, shot.data(), out_w * 4))
                        if (FILE *file = fopen(host_shot_path.c_str(), "wb"))
                        {
                            CrashFiles::FileSink sink(file);
                            CrashReport::WritePng(sink, reinterpret_cast<const unsigned char *>(shot.data()), out_w, out_h);
                            fclose(file);
                        }
                    SDL_RenderSetLogicalSize(renderer.get(), width, height);
                    fprintf(stderr, "NEO98 Linux host shot %s %dx%d\n", host_shot_path.c_str(), out_w, out_h);
                    host_shot_path.clear();
                }
                if (!shown) SDL_RenderPresent(renderer.get());
            }
            ++presentations;
            last_present = now;
            texture_dirty = display_dirty = uncovered = false;
        }
        if (options.seconds &&
            std::chrono::steady_clock::now() - start >= std::chrono::seconds(options.seconds))
        {
            expired = true;
            break;
        }
        // Yield when the guest waits, as the macOS host does. Sleeping after
        // every pump adds several milliseconds to each frame of a busy game.
        if (machine_paused || !session.app->SystemRunnable())
        {
            // Nothing for a while, no sound and no picture to show: only a
            // slow timer or the user ends that, and X tells of the user.
            static unsigned long long heard = 0;
            static auto sounded = start;
            const auto now = std::chrono::steady_clock::now();
            if (const auto audible = Sound::Shared().AudibleFrames(); audible != heard) { heard = audible; sounded = now; }
            const auto quiet = now - std::max(last_call_time, sounded);
            // The longer the quiet, the longer the rest: a timer is late by a
            // quarter of its period at most, by 10 ms at most up to a quarter
            // of a second, and by 4 % (30 ms at most) after that.
            const int rest = int(std::max(std::min<long long>(quiet / std::chrono::milliseconds(4), 10),
                                          std::min<long long>(quiet / std::chrono::milliseconds(25), 30)));
            if (options.desktop_session && !texture_dirty && !display_dirty && !uncovered && rest > 1) desktop.Rest(rest);
            else SDL_Delay(1);
        }
    }
    if (menu.paused || auto_paused)
        pause_machine(false);
    auto saved_view = menu;
    saved_view.seamless |= fullscreen_from_seamless || seamless_after_safe_mode;
    preferences.Save(saved_view);
    seamless.Close();
    if (getenv("NEO98_PRESENT_STATS"))
        printf("NEO98 PRESENT uploads=%llu presentations=%llu seconds=%.3f gpu=%llu\n", uploads, presentations,
               std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(), gpu_presentations);
    if (expired || !options.quiet)
        session.Describe();
    // The line of the macOS host when the first program has ended.
    if (session.app->Status() == X86::Application::Exited || session.app->Status() == X86::Application::Failed)
    {
        printf("NEO98 HOST %s code=%u calls=%u error=%s\n",
               session.app->Status() == X86::Application::Exited ? "exited" : "failed", session.app->ExitCode(),
               session.app->ApiCalls(), session.app->Error() ? session.app->Error() : "(null)");
        fflush(stdout);
    }
    // MS-DOS mode ends with its program (`exit`, `win`): Windows boots
    // again, as WIN.COM starts it.
    if (X86::Application::DosModeBoot() && !reboot && !interrupted && !quit_requested && !expired &&
        (session.app->Status() == X86::Application::Exited || session.app->Status() == X86::Application::Failed))
    {
        printf("NEO98 HOST MS-DOS mode ends; Windows starts again\n");
        fflush(stdout);
        reboot = true;
        dos_mode_end = true;
    }
    if (!options.screenshot.empty() && !session.Screenshot(options.screenshot))
        return 1;
    // The report of a stop was written when it happened (the crash hook).
    if (session.app->Status() == X86::Application::Failed)
        fprintf(stderr, "%s\n", session.app->Error());
    monitor_mode.Restore();
    if (options.desktop_session && windows_ended && !relaunch) desktop.CloseAll();
    if (options.desktop_session)
    {
        Files::System().Flush();
        if (const std::string images = hardware.TakeImages(); reboot && !images.empty()) setenv("YESTERDESK_IMAGES", images.c_str(), 1);
    }
    if (restart_pc) X86::Application::SystemExitHives();
    if (reboot)
    {
        std::vector<std::string> arguments;
        for (int i = 0; i < argc; ++i)
        {
            if ((!strcmp(argv[i], "--load-state") || !strcmp(argv[i], "--open-host") || !strcmp(argv[i], "--open-in") ||
                 !strcmp(argv[i], "--activate-program") || !strcmp(argv[i], "--quit-program")) && i + 1 < argc)
            { ++i; continue; }
            // Only the menu's "Restart in safe mode" starts in it again.
            if (!strcmp(argv[i], "--safe-mode")) continue;
            if ((!strcmp(argv[i], "--drive") || !strcmp(argv[i], "--drive-readonly")) && i + 1 < argc &&
                !added_drive_d.empty() && (argv[i + 1][0] == 'D' || argv[i + 1][0] == 'd') &&
                argv[i + 1][1] == '=')
            {
                ++i;
                continue;
            }
            if (!strcmp(argv[i], "--cdrom") && i + 1 < argc)
            {
                const char *path = argv[i + 1];
                const char letter = path[0] && path[1] == '=' ? char(HostVolume::Fold(path[0])) : 'D';
                if (changed_cdroms.count(letter))
                {
                    ++i;
                    continue;
                }
            }
            arguments.emplace_back(argv[i]);
        }
        if (!added_drive_d.empty())
        {
            arguments.emplace_back(Volume::Writable('D') ? "--drive" : "--drive-readonly");
            arguments.emplace_back("D=" + added_drive_d);
        }
        for (const auto &medium : changed_cdroms)
            if (!medium.second.empty())
            {
                arguments.emplace_back("--cdrom");
                arguments.emplace_back(std::string(1, medium.first) + "=" + medium.second);
            }
        if (safe_mode_next) arguments.emplace_back("--safe-mode");
        arguments.emplace_back(menu.seamless || seamless_after_safe_mode ? "--seamless" : "--no-seamless");
        arguments.emplace_back(menu.fullscreen ? "--fullscreen" : "--no-fullscreen");
        arguments.emplace_back(menu.online ? "--online" : "--offline");
        arguments.emplace_back(menu.wifi ? "--wifi" : "--no-wifi");
        arguments.emplace_back(menu.microphone ? "--microphone" : "--no-microphone");
        arguments.insert(arguments.end(), {"--soundfont", menu.soundfont_kept});
        arguments.insert(arguments.end(), {"--soundfont-extra", menu.extra_soundfont_kept});
        arguments.insert(arguments.end(), {"--net-listen", menu.net_listen});
        arguments.emplace_back(menu.seamless_taskbar ? "--seamless-taskbar" : "--seamless-no-taskbar");
        arguments.emplace_back(menu.seamless_windows ? "--seamless-windows" : "--seamless-layer");
        arguments.emplace_back(menu.seamless_icons ? "--seamless-icons" : "--seamless-no-icons");
        arguments.emplace_back(menu.seamless_dock ? "--seamless-dock" : "--seamless-no-dock");
        arguments.emplace_back(menu.pause_unfocused ? "--pause-unfocused" : "--no-pause-unfocused");
        arguments.emplace_back(menu.wheel_focus ? "--wheel-focus" : "--wheel-pointer");
        arguments.emplace_back("--scale");
        arguments.emplace_back(std::to_string(menu.scale));
        arguments.insert(arguments.end(), {"--refresh-rate", HostRefresh::Text(menu.refresh)});
        arguments.insert(arguments.end(), {"--frame-limit", HostRefresh::LimitText(menu.frame_limit)});
        std::vector<char *> again;
        for (auto &argument : arguments)
            again.push_back(argument.data());
        again.push_back(nullptr);
        printf("NEO98 HOST restart reason=%s\n", exitwindows_reboot ? "exitwindows" : dos_mode_end ? "ms-dos mode" : safe_mode_next ? "safe mode" : "menu");
        fflush(stdout);
        // The new image starts from the drive and the registry's journal:
        // what Windows wrote goes there first, as on macOS. exec runs no
        // atexit handler, and the journal (Registry::Flush at exit) lost
        // every change of the session, the ones of a restart through
        // ExitWindowsEx included. That restart is Windows 98's own end of the
        // session, where VMM swaps a replaced hive; the menu's is the reset
        // button and does not.
        if (exitwindows_reboot) X86::Application::SystemExitHives();
        // Windows ended for MS-DOS mode: the next start is that of the
        // program alone.
        if (exitwindows_reboot && dos_mode_next && *X86::Application::DosModeProgram())
        {
            setenv("NEO98_DOS_MODE", X86::Application::DosModeProgram(), 1);
            setenv("NEO98_DOS_MODE_COMMAND", X86::Application::DosModeCommand(), 1);
        }
        Files::System().Flush();
        Registry::Flush();
        session.PrepareRestart();
        session.Stop();
        cd.reset();
        setenv(LinuxAutomation::Kept, LinuxAutomation::allowed.c_str(), 1);
        execvp(again[0], again.data());
        fprintf(stderr, "Restart failed: %s\n", strerror(errno));
        return 1;
    }
    if (interrupted)
        return 130;
    if (expired)
        return 124;
    if (power_off)
        return LinuxHost::ExitPowerOff;
    if (restart_pc)
        return LinuxHost::ExitRestart;
    // As on macOS: a host that ended in order ends with 0, whatever its
    // program returned or where it stopped (a fault box ends a program with
    // the code of the fault). The exit line above says which.
    return 0;
}
