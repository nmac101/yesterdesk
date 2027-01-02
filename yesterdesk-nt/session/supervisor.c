/* Session supervisor with shell readiness checks and bounded recovery.
 *
 *   supervisor [--config ~/.config/yesterdesk-nt/session.json]
 *
 * It starts bridge-wm, the window manager.
 *
 * It starts the shell's Wine programs (the proxy and the shell), waits until
 * the shell's taskbar is there, starts the session's helpers, starts the
 * shell again when it fails (or Wine's own explorer after too many
 * failures), and ends the session after the shell's log off, shut down or
 * restart. The screen savers, the lock screen and the permission prompt are
 * session/screen.c's. */
#define _GNU_SOURCE
#include "dpi.h"
#include "logoff.h"
#include "prefix-update.h"
#include "screen.h"
#include "shells.h"
#include "w4w.h"
#include "xsettings.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <glob.h>
#include <limits.h>
#include <math.h>
#include <poll.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <xcb/randr.h>
#include <xcb/xcb.h>

#ifndef PR_SET_THP_DISABLE
#define PR_SET_THP_DISABLE 41
#endif

/* How long the started shell's taskbar may be away before the shell counts as
 * failed. A program that changes the display mode (a full-screen game going
 * to 640x480) leaves the taskbar outside the new screen for a moment, and
 * Wine unmaps a window that is wholly outside it until Explorer moves it in. */
#define TASKBAR_GRACE 10
/* A shell that is not ready after readiness_timeout may go on starting while
 * the login uses this share of a CPU, looked at every so many seconds, and for
 * this many seconds in all. */
#define PROGRESS_CPU 0.1
#define PROGRESS_INTERVAL 10
#define READINESS_LIMIT 300
/* An X11 WM that ends is started again this many times within this many seconds */
#define WM_RESTARTS 3
#define WM_RESTART_WINDOW 60
/* The lock screen checks the password with this PAM service (greeter/install.sh) */
#define LOCK_PAM "/etc/pam.d/yesterdesk-nt-lock"
/* polkit's setuid helper checks the password for the permission prompt (package polkitd) */
#define POLKIT_HELPER "/usr/lib/polkit-1/polkit-agent-helper-1"
/* The prefix tools, in Go (w4w/; scripts/setup.sh builds them) */
#define W4W ".local/bin/w4w"

typedef void (*Task)(void);
typedef struct {
    double when;
    Task task;
} Due;

static struct {
    Json *config;
    const Shell *shell;
    char *root;
    char *wine, *prefix, *state, *ipc, *request, *proxy;
    char *template; /* the shell's own prefix, when PREFIX is the one that all shells share */
    char *config_path;
    char *language_notice; /* why the shell will not start in this locale, for the stop screen */
    const char *stop;      /* the stop code of what comes to a fatal end now */
    char *reason;          /* why it did */
    bool xp, win7, win2k, guarded;
    bool wine_waits; /* an update's Wine stays beside the one in use */
    char **env;
    GPtrArray *wine_envs;          /* char ** each */
    const char *input_method;
    int dpi;
    enum smoothing smoothing;
    char *cursor_theme;
    char *linux_font;
    bool windows_again;             /* the icon's "Restart" */
    char *gtk_font;                 /* linux_font with its size, or NULL */
    bool linux_menu;
    Json *network_places, *removable;
    Proc *look, *network, *menu, *mounter, *drive_watch, *shares, *welcome, *wm;
    GArray *due;
    bool composite;
    bool tear_free;
    GArray *wm_starts;
    char **shutdown_command, **reboot_command;
    Screen *guard;
    bool screen_saver, lock_screen, lock_on_suspend, permission_prompt;
    int dpms;
    GPtrArray *processes;          /* Proc *, all started with spawn() */
    const char *welcome_screen;
    bool powering_off;
    volatile sig_atomic_t stopping;
    double readiness_timeout;
    int failures;
    xcb_connection_t *x;
    uint8_t randr_event;      /* RandR's first event; 0: monitors are not watched */
    GHashTable *monitors;     /* the outputs that are connected (their ids) */
    GPtrArray *plugged;       /* the names of those connected since hotplug() last ran */
    double hotplug_at;        /* when it runs; 0: not now */
    xcb_window_t root_window;
    int screen_number;
    xcb_atom_t class_atom;
    int wakeup[2];
    xcb_window_t tray_window;      /* XCB_NONE: none found */
    xcb_window_t xsettings;
    jmp_buf fatal;
} S;

static void fatal(const char *format, ...) G_GNUC_PRINTF(1, 2);
static void fatal(const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    g_free(S.reason);
    S.reason = g_strdup_vprintf(format, ap);
    va_end(ap);
    fprintf(stderr, "supervisor: %s\n", S.reason);
    fflush(stderr);
    longjmp(S.fatal, 1);
}

static void say(const char *format, ...) G_GNUC_PRINTF(1, 2);
static void say(const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    vfprintf(stderr, format, ap);
    fputc('\n', stderr);
    va_end(ap);
    fflush(stderr);
}

static char *path(const char *first, ...) G_GNUC_NULL_TERMINATED;
static char *path(const char *first, ...)
{
    va_list ap;
    va_start(ap, first);
    char *result = g_build_filename_valist(first, &ap);
    va_end(ap);
    return result;
}

static char *bridge(const char *name)
{
    return path(S.root, ".local/bridge", name, NULL);
}

static double json_number(const Json *object, const char *key, double fallback, bool *valid)
{
    Json *v = json_get(object, key);
    *valid = true;
    if (!v)
        return fallback;
    if (v->type == J_NUMBER)
        return v->number;
    if (v->type == J_BOOL)
        return v->boolean;
    if (v->type == J_STRING) {
        char *end;
        double d = g_ascii_strtod(v->string, &end);
        if (end != v->string && !*g_strchug(end))
            return d;
    }
    *valid = false;
    return fallback;
}

/* A command list of strings from the configuration, or FALLBACK. */
static char **json_command(const Json *object, const char *key, char **fallback)
{
    Json *v = json_get(object, key);
    if (!v || v->type != J_ARRAY)
        return fallback;
    char **command = NULL;
    for (guint i = 0; i < v->items->len; i++) {
        Json *item = v->items->pdata[i];
        char *text = item->type == J_STRING ? g_strdup(item->string) : json_dump(item);
        strv_append(&command, text);
        g_free(text);
    }
    g_strfreev(fallback);
    return command;
}

/* Environment ------------------------------------------------------------- */

static char **env_set(char **env, const char *name, const char *value)
{
    return g_environ_setenv(env, name, value, TRUE);
}

/* BASE with the variables every Wine program of the shell's session needs
 * (session/shells.c, which yesterdesk-nt-wine shares). */
static char **environment(char **env)
{
    char *settings = bridge("settings");
    env = shell_environment(env, S.shell, S.wine, S.prefix, json_str(S.config, "locale", NULL), settings);
    g_free(settings);
    return env;
}

/* ENV with session/app-defaults as the user's folder of X programs' defaults:
 * xterm's own fonts have no Japanese. The X resources (~/.Xresources) go before
 * these. Someone with such a folder or file of their own keeps it. */
static char **terminal_defaults(char **env)
{
    static const char *const own[] = { "XTerm", "UXTerm" };
    if (g_environ_getenv(env, "XAPPLRESDIR") || g_environ_getenv(env, "XUSERFILESEARCHPATH"))
        return env;
    for (size_t i = 0; i < G_N_ELEMENTS(own); i++) {
        char *file = path(g_get_home_dir(), own[i], NULL);
        bool there = is_file(file);
        g_free(file);
        if (there)
            return env;
    }
    char *folder = path(checkout_root(), "session/app-defaults", NULL);
    env = env_set(env, "XAPPLRESDIR", folder);
    g_free(folder);
    return env;
}

/* X ------------------------------------------------------------------------ */

static xcb_atom_t atom(const char *name)
{
    xcb_intern_atom_reply_t *r = xcb_intern_atom_reply(S.x, xcb_intern_atom(S.x, 0, strlen(name), name), NULL);
    xcb_atom_t a = r ? r->atom : XCB_NONE;
    free(r);
    return a;
}

static char *atom_name(xcb_atom_t a)
{
    xcb_get_atom_name_reply_t *r = xcb_get_atom_name_reply(S.x, xcb_get_atom_name(S.x, a), NULL);
    if (!r)
        return NULL;
    char *name = g_strndup(xcb_get_atom_name_name(r), xcb_get_atom_name_name_length(r));
    free(r);
    return name;
}

/* A property's reply (any type), or NULL when the window has none. */
static xcb_get_property_reply_t *property(xcb_window_t w, xcb_atom_t a)
{
    xcb_get_property_reply_t *r =
        xcb_get_property_reply(S.x, xcb_get_property(S.x, 0, w, a, XCB_GET_PROPERTY_TYPE_ANY, 0, 1 << 24), NULL);
    if (r && r->type == XCB_NONE) {
        free(r);
        return NULL;
    }
    return r;
}

static bool viewable(xcb_window_t w)
{
    xcb_get_window_attributes_reply_t *r =
        xcb_get_window_attributes_reply(S.x, xcb_get_window_attributes(S.x, w), NULL);
    bool v = r && r->map_state == XCB_MAP_STATE_VIEWABLE;
    free(r);
    return v;
}

static void event_mask(xcb_window_t w, uint32_t mask)
{
    xcb_change_window_attributes(S.x, w, XCB_CW_EVENT_MASK, &mask);
}

/* The root's top-level windows; *n of them. */
static xcb_window_t *top_level(int *n)
{
    xcb_query_tree_reply_t *r = xcb_query_tree_reply(S.x, xcb_query_tree(S.x, S.root_window), NULL);
    if (!r) {
        *n = 0;
        return NULL;
    }
    *n = xcb_query_tree_children_length(r);
    xcb_window_t *children = g_memdup2(xcb_query_tree_children(r), *n * sizeof(xcb_window_t));
    free(r);
    return children;
}

/* Whether an XIM server of this name is registered on the display and
 * running: its name stays in XIM_SERVERS when the server ends (a crash), but
 * the selection of that name has no owner then. */
static bool xim_server(const char *name)
{
    xcb_get_property_reply_t *r = property(S.root_window, atom("XIM_SERVERS"));
    if (!r)
        return false;
    char *wanted = g_strconcat("@server=", name, NULL);
    bool found = false;
    if (r->format == 32) {
        xcb_atom_t *atoms = xcb_get_property_value(r);
        int n = xcb_get_property_value_length(r) / 4;
        for (int i = 0; i < n && !found; i++) {
            char *atom_text = atom_name(atoms[i]);
            if (atom_text && !strcmp(atom_text, wanted)) {
                xcb_get_selection_owner_reply_t *owner =
                    xcb_get_selection_owner_reply(S.x, xcb_get_selection_owner(S.x, atoms[i]), NULL);
                found = owner && owner->owner != XCB_NONE;
                free(owner);
            }
            g_free(atom_text);
        }
    }
    g_free(wanted);
    free(r);
    return found;
}

/* Processes ----------------------------------------------------------------- */

static Proc *spawn_env(char **args, const char *name, char **env)
{
    char *log = g_strdup_printf("%s/%s.log", S.state, name);
    char *banner = g_strdup_printf("\n--- start %f ---\n", wall_time());
    SpawnOptions o = { .log = log, .banner = banner, .new_session = true, .env = env ? env : S.env };
    Proc *p = proc_spawn(args, &o);
    int e = errno;
    g_free(log);
    g_free(banner);
    if (!p) {
        errno = e;
        fatal("cannot start %s: %s", args[0], strerror(e));
    }
    g_ptr_array_add(S.processes, p);
    return p;
}

static Proc *spawn(char **args, const char *name)
{
    return spawn_env(args, name, NULL);
}

/* Once the shell is up: what Windows' controls look like, for the themes of GTK
 * and Qt programs, now and after each change (session/look.c). */
static void start_look(void)
{
    const char *folder = g_environ_getenv(S.env, "YESTERDESK_NT_LOOK");
    if (!folder || (S.look && !proc_poll(S.look)))
        return;
    char *look = bridge("look.exe"), *theme = bridge("look-theme"), *windows = windows_path(folder);
    char **command = strv_new(S.wine, look, windows, theme, NULL);
    S.look = spawn(command, "look");
    g_strfreev(command);
    g_free(windows);
    g_free(theme);
    g_free(look);
}

/* The themes that session/look-theme.cpp writes: GTK hears of them from the
 * XSETTINGS manager, first of that of the last session, and Qt reads the
 * kdeglobals in the first folder of XDG_CONFIG_DIRS. */
static void linux_look(void)
{
    char *theme = bridge("look-theme"), *folder = path(S.state, "look", NULL), *qt = bridge("qt");
    if (is_executable(theme)) {
        g_mkdir_with_parents(folder, 0700);
        const char *dirs = g_environ_getenv(S.env, "XDG_CONFIG_DIRS"), *plugins = g_environ_getenv(S.env, "QT_PLUGIN_PATH");
        char *config = g_strconcat(folder, ":", dirs && *dirs ? dirs : "/etc/xdg", NULL);
        bool style = g_file_test(qt, G_FILE_TEST_IS_DIR);
        S.env = env_set(S.env, "YESTERDESK_NT_LOOK", folder);
        S.env = env_set(S.env, "XDG_CONFIG_DIRS", config);
        S.env = env_set(S.env, "KDE_SESSION_VERSION", "5");
        S.env = env_set(S.env, "QT_QPA_PLATFORMTHEME", "kde");
        S.env = env_set(S.env, "QT_STYLE_OVERRIDE", style ? "Yesterdesk" : "Windows");
        S.env = g_environ_unsetenv(S.env, "GTK_THEME");
        if (style) {
            char *all = g_strconcat(qt, "/5:", qt, "/6", plugins && *plugins ? ":" : "", plugins ? plugins : "", NULL);
            S.env = env_set(S.env, "QT_PLUGIN_PATH", all);
            g_free(all);
        }
        g_free(config);
        char *file = path(folder, "name", NULL), *name = read_text(file);
        char *themes = name ? path(g_get_home_dir(), ".themes", name, NULL) : NULL;
        if (S.xsettings && themes && g_file_test(themes, G_FILE_TEST_IS_DIR))
            xsettings_look(S.x, name, NULL);
        g_free(themes);
        g_free(name);
        g_free(file);
    }
    g_free(qt);
    g_free(folder);
    g_free(theme);
}

/* The child processes that have ended are reaped (no zombies). */
static void reap(void)
{
    for (guint i = 0; i < S.processes->len; i++)
        proc_poll(S.processes->pdata[i]);
}

/* End the processes' groups: SIGTERM together, then SIGKILL after three
 * seconds. At the end of a login the display manager kills what is left
 * soon; waiting for each group in turn could leave the later ones running. */
static void halt(Proc **procs, int count)
{
    GPtrArray *alive = g_ptr_array_new();
    for (int i = 0; i < count; i++)
        if (procs[i] && !proc_poll(procs[i]) && kill(-procs[i]->pid, SIGTERM) == 0)
            g_ptr_array_add(alive, procs[i]);
    double deadline = monotonic() + 3;
    for (guint i = 0; i < alive->len; i++) {
        Proc *p = alive->pdata[i];
        double left = deadline - monotonic();
        proc_wait(p, left > 0 ? left : 0);
        /* Children that ignore SIGTERM, such as Wine's start.exe waiting for
         * its program, go with the group. */
        kill(-p->pid, SIGKILL);
    }
    g_ptr_array_free(alive, TRUE);
}

static void halt1(Proc *p)
{
    halt(&p, 1);
}

/* The CPU seconds that the programs of this login have used (their control
 * group's), or -1. */
static double session_cpu(void)
{
    double used = -1;
    char *text = NULL;
    if (!g_file_get_contents("/proc/self/cgroup", &text, NULL, NULL))
        return -1;
    char **lines = g_strsplit(text, "\n", -1);
    g_free(text);
    for (char **line = lines; *line; line++) {
        if (!g_str_has_prefix(*line, "0::"))
            continue;
        char *file = g_strconcat("/sys/fs/cgroup", *line + 3, "/cpu.stat", NULL), *stat = NULL;
        if (g_file_get_contents(file, &stat, NULL, NULL)) {
            const char *value = strstr(stat, "usage_usec ");
            if (value)
                used = g_ascii_strtod(value + strlen("usage_usec "), NULL) / 1e6;
            g_free(stat);
        }
        g_free(file);
    }
    g_strfreev(lines);
    return used;
}

/* Is a shell that is late still starting? The first start after an
 * installation can take minutes, and one that is ended begins again from
 * nothing. A shell that hangs leaves the CPU idle. */
typedef struct {
    double since, cpu;
    bool busy;
} Progress;

static bool still_starting(Progress *p)
{
    double now = monotonic();
    if (now - p->since >= PROGRESS_INTERVAL) {
        double cpu = session_cpu();
        p->busy = cpu >= 0 && p->cpu >= 0 && cpu - p->cpu > PROGRESS_CPU * (now - p->since);
        p->since = now;
        p->cpu = cpu;
    }
    return p->busy;
}

static void status_write(const char *state, const char *extra)
{
    char *t = g_strdup_printf("%.7f", wall_time());
    char *text = g_strdup_printf("{\n  \"state\": \"%s\",\n  \"time\": %s%s\n}\n", state, t, extra ? extra : "");
    char *target = path(S.state, "status.json", NULL), *tmp = path(S.state, "status.tmp", NULL);
    write_atomic(target, text, tmp);
    g_free(target);
    g_free(tmp);
    g_free(text);
    g_free(t);
}

static void status(const char *state)
{
    status_write(state, NULL);
}

/* Call each task that many seconds from now. What the desktop does not need
 * at once waits until it is up: each helper costs time of an Atom's CPU to start. */
static void later(Due *tasks, int count)
{
    g_array_set_size(S.due, 0);
    double now = monotonic();
    for (int i = 0; i < count; i++) {
        Due d = { now + tasks[i].when, tasks[i].task };
        g_array_append_val(S.due, d);
    }
}

/* Call what is due; the seconds until the next, or -1. */
static double run_due(void)
{
    double now = monotonic();
    GArray *ready = g_array_new(FALSE, FALSE, sizeof(Due));
    for (guint i = 0; i < S.due->len;) {
        Due d = g_array_index(S.due, Due, i);
        if (d.when <= now) {
            g_array_append_val(ready, d);
            g_array_remove_index(S.due, i);
        } else
            i++;
    }
    for (guint i = 0; i < ready->len; i++)
        g_array_index(ready, Due, i).task();
    g_array_free(ready, TRUE);
    if (!S.due->len)
        return -1;
    double next = INFINITY;
    for (guint i = 0; i < S.due->len; i++)
        next = fmin(next, g_array_index(S.due, Due, i).when);
    return fmax(0, next - monotonic());
}

/* The shell's files ------------------------------------------------------------ */

static Json *marker(void)
{
    char *file = path(S.prefix, S.shell->marker, NULL);
    Json *m = json_read_file(file, NULL);
    g_free(file);
    return m;
}

/* The language of the prefix's media: "language" in the XP prefix's marker
 * (w4w create), "lang" in the ReactOS and Windows 7 prefixes' (w4w reactos,
 * w4w win7); English when none is named. */
static char *language(void)
{
    Json *m = marker();
    const char *language = NULL;
    Json *v = json_get(m, "language");
    if (v && json_is_true(v) && v->type == J_STRING)
        language = v->string;
    else if ((v = json_get(m, "lang")) && json_is_true(v) && v->type == J_STRING)
        language = v->string;
    char *result = g_strdup(language ? language : "en");
    json_free(m);
    return result;
}

/* The XP files the prefix was made from (xp-shell.json), or this checkout's. */
static char *xp_assets(void)
{
    char *file = path(S.prefix, "xp-shell.json", NULL);
    Json *m = json_read_file(file, NULL);
    g_free(file);
    Json *assets = json_get(m, "assets");
    char *result = assets && assets->type == J_STRING ? g_strdup(assets->string) : path(S.root, ".local/assets", NULL);
    json_free(m);
    return result;
}

/* The shell's files the prefix was made from: XP's (xp_assets) or, for
 * ReactOS's and Windows 7's shells, their marker's "assets". */
static char *shell_assets(void)
{
    if (S.shell->name) {
        Json *m = marker();
        Json *assets = json_get(m, "assets");
        char *result;
        if (assets && assets->type == J_STRING)
            result = g_strdup(assets->string);
        else {
            char *name = g_strdup_printf(".local/assets-%s", S.shell->name);
            result = path(S.root, name, NULL);
            g_free(name);
        }
        json_free(m);
        return result;
    }
    return xp_assets();
}

static bool find_cursor_theme(const char *name)
{
    const char *data = g_getenv("XDG_DATA_HOME");
    char *icons = data && *data ? path(data, "icons", NULL) : path(g_get_home_dir(), ".local/share/icons", NULL);
    char *candidates[] = { icons, path(g_get_home_dir(), ".icons", NULL), g_strdup("/usr/share/icons") };
    bool found = false;
    for (int i = 0; i < 3; i++) {
        char *file = path(candidates[i], name, "cursors/left_ptr", NULL);
        found = found || is_file(file);
        g_free(file);
        g_free(candidates[i]);
    }
    return found;
}

static char *xml_escape(const char *text)
{
    GString *out = g_string_new(NULL);
    for (const char *p = text; *p; p++) {
        if (*p == '&')
            g_string_append(out, "&amp;");
        else if (*p == '<')
            g_string_append(out, "&lt;");
        else if (*p == '>')
            g_string_append(out, "&gt;");
        else
            g_string_append_c(out, *p);
    }
    return g_string_free(out, FALSE);
}

/* Prefer one family for Linux applications' sans-serif text.
 *
 * The prefix's Fonts directory is added so that the XP shell's own fonts,
 * such as MS UI Gothic, serve Linux applications too. The system
 * configuration, and through it the user's, still applies. With XP's
 * ClearType, fonts are drawn in its RGB subpixel order. */
static char *font_config(void)
{
    char *directory = path(S.state, "fontconfig", NULL);
    mkdir(directory, 0700);
    char *family = xml_escape(S.linux_font);
    char *fonts = path(S.prefix, "drive_c/windows/Fonts", NULL);
    char *fonts_escaped = xml_escape(fonts);
    GString *text = g_string_new("<?xml version=\"1.0\"?>\n<!DOCTYPE fontconfig SYSTEM \"urn:fontconfig:fonts.dtd\">\n"
                                 "<fontconfig>\n"
                                 "  <include ignore_missing=\"yes\">/etc/fonts/fonts.conf</include>\n");
    g_string_append_printf(text, "  <dir>%s</dir>\n", fonts_escaped);
    const char *generics[] = { "sans-serif", "Sans", "system-ui" };
    for (int i = 0; i < 3; i++)
        g_string_append_printf(text, "  <alias binding=\"strong\"><family>%s</family>"
                               "<prefer><family>%s</family></prefer></alias>\n", generics[i], family);
    g_string_append_printf(text, "  <match target=\"pattern\"><edit name=\"dpi\" mode=\"assign\">"
                               "<double>%d</double></edit></match>\n", S.dpi);
    /* Windows' other fonts for the other generic names: Internet Explorer's, and the console's. */
    bool japanese = !strcmp(S.linux_font, "MS UI Gothic");
    const char *others[][2] = { { "serif", japanese ? "MS PMincho" : "Times New Roman" },
                                { "monospace", japanese ? "MS Gothic" : "Lucida Console" },
                                { "MS Shell Dlg", "Microsoft Sans Serif" }, { "MS Shell Dlg 2", "Tahoma" } };
    for (size_t i = 0; i < G_N_ELEMENTS(others); i++)
        g_string_append_printf(text, "  <alias binding=\"strong\"><family>%s</family>"
                               "<prefer><family>%s</family></prefer></alias>\n", others[i][0], others[i][1]);
    /* Programs that name the font of another desktop get the system font too. */
    const char *desktops[] = { "Cantarell", "Adwaita Sans", "Ubuntu", "Ubuntu Sans" };
    for (size_t i = 0; i < G_N_ELEMENTS(desktops); i++)
        g_string_append_printf(text, "  <alias binding=\"same\"><family>%s</family>"
                               "<prefer><family>%s</family></prefer></alias>\n", desktops[i], family);
    /* Windows' fonts are drawn by their own hints. Without ClearType no font is smoothed, whoever made it. */
    const char *hints = "<edit name=\"hinting\" mode=\"assign\"><bool>true</bool></edit>"
                        "<edit name=\"autohint\" mode=\"assign\"><bool>false</bool></edit>"
                        "<edit name=\"hintstyle\" mode=\"assign\"><const>hintfull</const></edit>";
    if (S.smoothing == SMOOTHING_CLEARTYPE)
        g_string_append_printf(text, "  <match target=\"font\"><test name=\"file\" compare=\"contains\"><string>%s</string></test>"
                               "%s</match>\n  <match target=\"font\"><edit name=\"antialias\" mode=\"assign\"><bool>true</bool></edit>"
                               "<edit name=\"rgba\" mode=\"assign\"><const>rgb</const></edit>"
                               "<edit name=\"lcdfilter\" mode=\"assign\"><const>lcddefault</const></edit></match>\n",
                               fonts_escaped, hints);
    else
        g_string_append_printf(text, "  <match target=\"font\">%s<edit name=\"antialias\" mode=\"assign\"><bool>false</bool></edit>"
                               "<edit name=\"rgba\" mode=\"assign\"><const>none</const></edit></match>\n", hints);
    g_string_append(text, "</fontconfig>\n");
    char *target = path(directory, "fonts.conf", NULL), *tmp = path(directory, "fonts.tmp", NULL);
    write_atomic(target, text->str, tmp);
    g_string_free(text, TRUE);
    g_free(tmp);
    g_free(fonts);
    g_free(fonts_escaped);
    g_free(family);
    g_free(directory);
    return target;
}

/* Input method --------------------------------------------------------------- */

/* Add the options of WANTED ("key=value" each) that CONFIG does not set, under SECTION. */
static void fcitx_option(const char *config, const char *section, const char *const *wanted)
{
    char *text = read_text(config);
    char **lines = text ? g_strsplit(text, "\n", -1) : g_new0(char *, 1);
    g_free(text);
    guint count = g_strv_length(lines);
    if (count && !*lines[count - 1]) {
        g_free(lines[count - 1]);
        lines[--count] = NULL;
    }
    GHashTable *keys = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    for (guint i = 0; i < count; i++) {
        char *eq = strchr(lines[i], '=');
        if (eq) {
            char *key = g_strstrip(g_strndup(lines[i], eq - lines[i]));
            g_hash_table_add(keys, key);
        }
    }
    GPtrArray *missing = g_ptr_array_new();
    for (const char *const *w = wanted; *w; w++) {
        char *key = g_strndup(*w, strchr(*w, '=') - *w);
        if (!g_hash_table_contains(keys, key))
            g_ptr_array_add(missing, (gpointer)*w);
        g_free(key);
    }
    g_hash_table_destroy(keys);
    if (!missing->len) {
        g_ptr_array_free(missing, TRUE);
        g_strfreev(lines);
        return;
    }
    GPtrArray *out = g_ptr_array_new();
    if (!section) {
        g_ptr_array_extend(out, missing, NULL, NULL);
        for (guint i = 0; i < count; i++)
            g_ptr_array_add(out, lines[i]);
    } else {
        guint index = count;
        for (guint i = 0; i < count; i++)
            if (!strcmp(lines[i], section)) {
                index = i;
                break;
            }
        if (index < count) {
            for (guint i = 0; i <= index; i++)
                g_ptr_array_add(out, lines[i]);
            g_ptr_array_extend(out, missing, NULL, NULL);
            for (guint i = index + 1; i < count; i++)
                g_ptr_array_add(out, lines[i]);
        } else {
            for (guint i = 0; i < count; i++)
                g_ptr_array_add(out, lines[i]);
            g_ptr_array_add(out, (gpointer)section);
            g_ptr_array_extend(out, missing, NULL, NULL);
        }
    }
    GString *joined = g_string_new(NULL);
    for (guint i = 0; i < out->len; i++) {
        g_string_append(joined, out->pdata[i]);
        g_string_append_c(joined, '\n');
    }
    char *parent = g_path_get_dirname(config);
    g_mkdir_with_parents(parent, 0755);
    char *temporary = g_strconcat(config, ".yesterdesk-nt", NULL);
    write_atomic(config, joined->str, temporary);
    g_free(temporary);
    g_free(parent);
    g_string_free(joined, TRUE);
    g_ptr_array_free(out, TRUE);
    g_ptr_array_free(missing, TRUE);
    g_strfreev(lines);
}

/* XP's IME shows its mode in the taskbar, not beside the caret.
 *
 * fcitx5 shows the input method's name at the caret when it changes or a
 * window gets the focus; for XIM clients (Wine) it then leaves that window
 * black until it hides it. The tray icon already shows the mode. Options
 * that the user set in fcitx5's configuration are kept. */
static void fcitx_defaults(void)
{
    const char *config = g_getenv("XDG_CONFIG_HOME");
    char *base = config && *config ? path(config, "fcitx5", NULL) : path(g_get_home_dir(), ".config/fcitx5", NULL);
    char *main_config = path(base, "config", NULL), *xim = path(base, "conf/xim.conf", NULL);
    const char *behavior[] = { "ShowInputMethodInformation=False", "showInputMethodInformationWhenFocusIn=False",
                               NULL };
    fcitx_option(main_config, "[Behavior]", behavior);
    /* Japanese input shows the text being converted in the text box itself
     * (on-the-spot); fcitx5 offers XIM clients only over-the-spot otherwise,
     * which shows it in the candidate window. Wine gives the caret's place. */
    const char *spot[] = { "UseOnTheSpot=True", NULL };
    fcitx_option(xim, NULL, spot);
    g_free(main_config);
    g_free(xim);
    g_free(base);
}

/* Installed Qt versions without fcitx5's input context plugin. Without it,
 * Qt applications ignore QT_IM_MODULE=fcitx silently and take only the
 * keyboard's own characters. */
static GPtrArray *missing_frontends(void)
{
    GPtrArray *missing = g_ptr_array_new_with_free_func(g_free);
    glob_t g;
    GPtrArray *libraries = g_ptr_array_new_with_free_func(g_free);
    if (glob("/usr/lib/*-linux-gnu", 0, NULL, &g) == 0) {
        for (size_t i = 0; i < g.gl_pathc; i++)
            g_ptr_array_add(libraries, g_strdup(g.gl_pathv[i]));
        globfree(&g);
    }
    g_ptr_array_add(libraries, g_strdup("/usr/lib"));
    const char *versions[][2] = { { "qt5", "libQt5Core.so.5" }, { "qt6", "libQt6Core.so.6" } };
    for (int v = 0; v < 2; v++) {
        bool core = false, plugin = false;
        for (guint i = 0; i < libraries->len; i++) {
            char *file = path(libraries->pdata[i], versions[v][1], NULL);
            core = core || access(file, F_OK) == 0;
            g_free(file);
            char *pattern = g_strdup_printf("%s/%s/plugins/platforminputcontexts/libfcitx5platforminputcontextplugin*",
                                            (char *)libraries->pdata[i], versions[v][0]);
            if (glob(pattern, 0, NULL, &g) == 0) {
                plugin = plugin || g.gl_pathc > 0;
                globfree(&g);
            }
            g_free(pattern);
        }
        if (core && !plugin)
            g_ptr_array_add(missing, g_strdup_printf("fcitx5-frontend-%s", versions[v][0]));
    }
    g_ptr_array_free(libraries, TRUE);
    return missing;
}

/* Ubuntu's login (im-config) has started IBus on this display, unless the user
 * chose otherwise. fcitx5 ends it when it is ready; until then IBus starts up
 * on a processor that the shell needs. The daemon comes first (the lowest
 * number), then its panel and helpers, which would wait for another daemon. */
static void end_ibus(void)
{
    const char *display = g_getenv("DISPLAY");
    if (!display)
        return;
    char *ours = g_strconcat("DISPLAY=", display, NULL);
    DIR *d = opendir("/proc");
    struct dirent *e;
    while (d && (e = readdir(d))) {
        int pid = atoi(e->d_name);
        char *folder = pid > 0 ? g_strdup_printf("/proc/%d", pid) : NULL, *name = NULL, *environment = NULL;
        struct stat st;
        gsize size = 0;
        if (folder && !stat(folder, &st) && st.st_uid == getuid()) {
            char *comm = g_build_filename(folder, "comm", NULL), *env = g_build_filename(folder, "environ", NULL);
            if (g_file_get_contents(comm, &name, NULL, NULL) && g_str_has_prefix(name, "ibus-") &&
                strcmp(name, "ibus-portal\n") &&
                g_file_get_contents(env, &environment, &size, NULL)) {
                for (char *v = environment; v < environment + size; v += strlen(v) + 1)
                    if (!strcmp(v, ours)) {
                        kill(pid, SIGTERM);
                        break;
                    }
            }
            g_free(comm);
            g_free(env);
        }
        g_free(folder);
        g_free(name);
        g_free(environment);
    }
    if (d)
        closedir(d);
    g_free(ours);
}

static Proc *start_input_method(void)
{
    if (!S.input_method || xim_server("fcitx"))
        return NULL; /* Not configured, or started by the login already. */
    GPtrArray *missing = missing_frontends();
    if (missing->len) {
        char *log = path(S.state, "fcitx5.log", NULL);
        FILE *f = fopen(log, "a");
        if (f) {
            for (guint i = 0; i < missing->len; i++)
                fprintf(f, "%s is not installed: Qt applications get no input method\n", (char *)missing->pdata[i]);
            fclose(f);
        }
        g_free(log);
    }
    g_ptr_array_free(missing, TRUE);
    fcitx_defaults();
    end_ibus();
    char **command = strv_new("fcitx5", NULL);
    Proc *p = spawn(command, "fcitx5");
    g_strfreev(command);
    return p;
}

/* Restart an input method that exited, at most three times in two minutes. */
static Proc *restart_input_method(GArray *restarts)
{
    double now = monotonic();
    g_array_append_val(restarts, now);
    while (restarts->len && now - g_array_index(restarts, double, 0) > 120)
        g_array_remove_index(restarts, 0);
    if (restarts->len > 3) {
        say("input method keeps exiting; see fcitx5.log");
        return NULL;
    }
    return start_input_method();
}

/* Helpers started once the shell is up ----------------------------------------- */

/* Once the shell is up: put the Linux applications into the Start menu and
 * follow changes. The menu keeps them between sessions, so it has them from
 * the beginning; what changed since comes in now. */
static void start_linux_menu(void)
{
    if (S.menu)
        return;
    if (!S.linux_menu) { /* no applications */
        char *apps = bridge("linux-apps");
        char **command = strv_new(apps, S.prefix, "--wine", S.wine, "--remove", NULL);
        S.menu = spawn(command, "linux-apps");
        g_strfreev(command);
        g_free(apps);
        return;
    }
    char *watch = bridge("linux-apps-watch");
    if (!is_executable(watch)) {
        say("linux-apps-watch is not built (bridge-wm/build.sh): no Linux applications");
        g_free(watch);
        return;
    }
    char *apps = bridge("linux-apps");
    char **command = strv_new(watch, "--", apps, S.prefix, "--wine", S.wine, NULL);
    S.menu = spawn(command, "linux-apps");
    g_strfreev(command);
    g_free(apps);
    g_free(watch);
}

/* Once the shell is up: it starts Wine, whose desktop process the shell must
 * be the first to start. Switched off, it removes its shortcuts. */
static void start_network_places(void)
{
    if (S.network || (!S.xp && !S.win2k))
        return;
    char *links = bridge("linux-links.exe");
    bool have = is_file(links);
    g_free(links);
    if (!have)
        return;
    char *watch = bridge("network-places");
    char **command = NULL;
    if (S.network_places && S.network_places->type == J_BOOL && !S.network_places->boolean) {
        char *shortcuts = bridge("network-shortcuts");
        command = strv_new(shortcuts, S.prefix, "--wine", S.wine, "--remove", NULL);
        g_free(shortcuts);
    } else if (!is_executable(watch)) {
        say("network-places is not built (bridge-wm/build.sh): no My Network Places");
        g_free(watch);
        return;
    } else {
        command = strv_new(watch, S.prefix, "--wine", S.wine, NULL);
        if (S.network_places && S.network_places->type == J_OBJECT) {
            char *options = json_dump(S.network_places);
            strv_append(&command, "--options");
            strv_append(&command, options);
            g_free(options);
        }
    }
    S.network = spawn(command, "network-places");
    g_strfreev(command);
    g_free(watch);
}

/* Once the shell is up, so that it sees the drives arrive. Any shell: Wine's
 * mountmgr.sys makes the drives. In the XP shell xptray.exe and autoplay.exe
 * do the rest of XP's hotplug UI; the other shells have no password dialog
 * for an encrypted stick, which stays locked there. */
static void start_removable(void)
{
    if (S.mounter || (S.removable->type == J_BOOL && !S.removable->boolean))
        return;
    char *udisks = which("udisksctl");
    g_free(udisks);
    if (!udisks)
        return; /* no UDisks2 (the Debian package udisks2) */
    char *mounter = bridge("removable");
    if (!is_executable(mounter)) {
        say("removable is not built (bridge-wm/build.sh): no USB sticks");
        g_free(mounter);
        return;
    }
    char **command = strv_new(mounter, S.prefix, "--wine", S.wine, NULL);
    S.mounter = spawn(command, "removable");
    g_strfreev(command);
    g_free(mounter);
}

/* Once the shell is up: "Mount" on .iso files and "Open" on .desktop files
 * for the ReactOS, Windows 7 and Windows 2000 shells (session/shell-verbs.c; the XP shell
 * has them from w4w extras). Nothing is done while they are
 * registered already. */
static void start_shell_verbs(void)
{
    char *launch = bridge("linux-launch.exe"), *verbs = bridge("shell-verbs");
    if (!S.xp && is_file(launch) && is_executable(verbs)) {
        char **command = strv_new(verbs, S.prefix, "--wine", S.wine, NULL);
        spawn(command, "shell-verbs");
        g_strfreev(command);
    }
    g_free(verbs);
    g_free(launch);
}

/* Yesterdesk's own icon and menu in the notification area (session/tray.c). */
static void start_tray_icon(void)
{
    char *program = bridge("yesterdesk-tray.exe"), *security = bridge("win2k-security");
    if (is_file(program)) {
        char *file = path(S.ipc, "restart-windows", NULL), *restart = windows_path(file), *line = NULL;
        if (S.win2k && is_executable(security))
            line = g_strdup_printf("\"%s\" --ipc \"%s\" --logon-time %lld", security, S.ipc, (long long)time(NULL));
        char **command = strv_new(S.wine, program, restart, line, NULL);
        spawn(command, "tray-icon");
        g_strfreev(command);
        g_free(line);
        g_free(restart);
        g_free(file);
    }
    g_free(security);
    g_free(program);
}

/* What yesterdesk-mcp asks (session/automation.cpp). It lives until the log off,
 * and with it the computers that the user has allowed. */
static void start_automation(void)
{
    static Proc *running;
    char *program = bridge("yd-automation");
    if (is_executable(program) && (!running || proc_poll(running))) {
        char **command = strv_new(program, S.wine, NULL);
        running = spawn(command, "automation");
        g_strfreev(command);
    }
    g_free(program);
}

/* Windows Update in XP's Start menu (session/wupdmgr.c). The shells share the
 * menu, so the item is set aside while another one runs. */
static void start_windows_update(void)
{
    char *program = bridge("wupdmgr.exe");
    char *item = g_strdup_printf("%s/drive_c/users/%s/AppData/Roaming/Microsoft/Windows/Start Menu/Windows Update.lnk", S.prefix, g_get_user_name());
    char *aside = path(S.prefix, "drive_c/windows/Windows Update.lnk", NULL);
    if (S.xp) {
        rename(aside, item);
        char **command = strv_new(S.wine, program, "--install", NULL);
        spawn(command, "windows-update");
        g_strfreev(command);
    } else {
        rename(item, aside);
    }
    g_free(program);
    g_free(item);
    g_free(aside);
}

/* Once the shell is up: the network drives to be reconnected at logon, as
 * Windows 2000 and 7 restore them (the XP shell's xptray.exe does it there). */
static void reconnect_drives(void)
{
    char *provider = path(S.prefix, S.win7 ? "drive_c/w7/bin/linuxnp.dll" : "drive_c/win2k/bin/linuxnp.dll", NULL);
    if ((S.win2k || S.win7) && is_file(provider)) {
        char **command = strv_new(S.wine, S.win7 ? "C:\\windows\\system32\\rundll32.exe"
                                                 : "C:\\windows\\syswow64\\rundll32.exe",
                                  S.win7 ? "C:\\w7\\bin\\linuxnp.dll,ReconnectRunDll"
                                         : "C:\\win2k\\bin\\linuxnp.dll,ReconnectRunDll", NULL);
        spawn(command, "reconnect");
        g_strfreev(command);
    }
    g_free(provider);
}

/* What Linux programs have of a desktop: dialogs, screen sharing, keys, sounds and
 * the programs of a login (session/linux-desktop.cpp). */
static void start_linux_desktop(void)
{
    static Proc *running;
    char *program = bridge("linux-desktop");
    if (is_executable(program) && (!running || proc_poll(running))) {
        char **command = strv_new(program, S.wine, S.shell->key, NULL);
        running = spawn(command, "linux-desktop");
        g_strfreev(command);
    }
    g_free(program);
}

/* Once the shell is up: Windows 2000's AutoRun of the CDs that arrive, which
 * its own Explorer does not take from Wine's drives (autoplay.exe --watch). */
static void start_autorun(void)
{
    char *program = path(S.prefix, "drive_c/win2k/bin/autoplay.exe", NULL);
    if (S.win2k && is_file(program)) {
        char **command = strv_new(S.wine, "C:\\win2k\\bin\\autoplay.exe", "--watch", NULL);
        spawn(command, "autorun");
        g_strfreev(command);
    }
    g_free(program);
}

/* Once the shell is up: network drives (linuxnp.dll) whose computer does not
 * answer are disconnected until it does. Not the ReactOS shell. */
static void start_drive_watch(void)
{
    if (S.drive_watch || (!S.xp && !S.win2k && !S.win7))
        return;
    char *watch = bridge("netdrive-watch");
    if (!is_executable(watch)) {
        say("netdrive-watch is not built (bridge-wm/build.sh)");
        g_free(watch);
        return;
    }
    char **command = strv_new(watch, S.prefix, NULL);
    S.drive_watch = spawn(command, "netdrives");
    g_strfreev(command);
    g_free(watch);
}

/* Once the shell is up: Samba, if folders are shared (linuxshare.dll,
 * session/smb-share.c). It runs on after the session, as Windows' shares do. */
static void start_shares(void)
{
    if (S.shares || (!S.xp && !S.win2k && !S.win7))
        return;
    char *share = bridge("smb-share");
    char **command = strv_new(share, "--start", NULL);
    S.shares = spawn(command, "shares");
    g_strfreev(command);
    g_free(share);
}

/* An event of XP's, Windows 7's or Windows 2000's sound scheme, as they play it (session/playsound.c). */
static Proc *play_sound(const char *event)
{
    char *player = bridge("playsound.exe");
    if ((!S.xp && !S.win7 && !S.win2k) || !is_file(player)) {
        g_free(player);
        return NULL;
    }
    char **command = strv_new(S.wine, player, event, NULL);
    Proc *p = spawn(command, "sounds");
    g_strfreev(command);
    g_free(player);
    return p;
}

/* Whether this is the first logon since the machine started, when Windows plays
 * its startup sound instead of the logon sound. The kernel's boot id tells: the
 * state folder keeps the last one seen. */
static bool first_logon(void)
{
    char *boot = read_text("/proc/sys/kernel/random/boot_id");
    char *stamp = path(S.state, "boot-id", NULL);
    char *seen = read_text(stamp);
    bool first = !boot || !seen || strcmp(g_strstrip(boot), g_strstrip(seen));
    if (boot)
        g_file_set_contents(stamp, boot, -1, NULL);
    g_free(boot);
    g_free(seen);
    g_free(stamp);
    return first;
}

/* The session's keyboard layout from XP's, Windows 7's or Windows 2000's input
 * languages (Wine patch win32u-external-input-languages), or the Linux system's while the prefix has none. */
static Proc *keyboard(void)
{
    if (!S.xp && !S.win7 && !S.win2k)
        return NULL;
    char *program = bridge("keyboard");
    char **command = strv_new(program, "apply", S.prefix, NULL);
    Proc *p = spawn(command, "keyboard");
    g_strfreev(command);
    g_free(program);
    return p;
}

/* Welcome screen -------------------------------------------------------------- */

static void hide_welcome(void)
{
    if (S.welcome) {
        halt1(S.welcome);
        proc_wait(S.welcome, 1);
        proc_free(S.welcome);
        S.welcome = NULL;
    }
}

static void show_welcome(const char *mode)
{
    if (!S.welcome_screen)
        return;
    hide_welcome();
    char *log = path(S.state, "welcome.log", NULL);
    /* A program of .local/bridge */
    char *script = bridge(S.welcome_screen);
    char *dpi = g_strdup_printf("%d", S.dpi);
    char **command = strv_new(script, mode, "--dpi", dpi, NULL);
    /* The session's own files: the logon screen may not be installed (setup.sh without --greeter). */
    char *assets = shell_assets();
    strv_append(&command, "--assets");
    strv_append(&command, assets);
    g_free(assets);
    if (!S.xp && !S.win7) {
        char *lang = language();
        strv_append(&command, "--lang");
        strv_append(&command, lang);
        g_free(lang);
    }
    /* Not one of S.processes: close_session keeps it until the end. */
    SpawnOptions o = { .log = log, .pipe_in = true, .new_session = true };
    S.welcome = proc_spawn(command, &o);
    if (!S.welcome)
        say("cannot start the welcome screen: %s", strerror(errno));
    g_strfreev(command);
    g_free(dpi);
    g_free(script);
    g_free(log);
}

static void sleep_seconds(double seconds)
{
    struct timespec t = { (time_t)seconds, (long)((seconds - floor(seconds)) * 1e9) };
    while (nanosleep(&t, &t) && errno == EINTR)
        ;
}

/* Wait until the screen is up (it names its window), so that the session's
 * end, shut down at once by a fast machine, does not take it away unseen. */
static void wait_welcome(double timeout)
{
    double end = monotonic() + timeout;
    xcb_atom_t wm_name = XCB_ATOM_WM_NAME;
    while (S.welcome && !proc_poll(S.welcome) && monotonic() < end) {
        int n;
        xcb_window_t *children = top_level(&n);
        bool up = false;
        for (int i = 0; i < n && !up; i++) {
            xcb_get_property_reply_t *r = property(children[i], wm_name);
            if (r && xcb_get_property_value_length(r) == strlen("yesterdesk-nt-splash") &&
                !memcmp(xcb_get_property_value(r), "yesterdesk-nt-splash", strlen("yesterdesk-nt-splash")))
                up = viewable(children[i]);
            free(r);
        }
        g_free(children);
        if (up)
            return;
        sleep_seconds(0.05);
    }
}

/* Change the line of the log-off screen ('saving', 'shutdown'). */
static void tell_welcome(const char *word)
{
    if (S.welcome && !proc_poll(S.welcome) && S.welcome->in >= 0) {
        char *line = g_strconcat(word, "\n", NULL);
        (void)!write(S.welcome->in, line, strlen(line));
        g_free(line);
    }
}

/* WM --------------------------------------------------------------------------- */

static void start_wm(void)
{
    char *wm = bridge("wm");
    if (!is_executable(wm))
        fatal("No WM at %s: run bridge-wm/build.sh (scripts/setup.sh does)", wm);
    char **command = strv_new(wm, "--ipc", S.ipc, NULL);
    if (!S.composite)
        strv_append(&command, "--no-composite");
    S.wm = spawn(command, "wm");
    g_strfreev(command);
    g_free(wm);
}

/* Whether a graphics card draws the screen, not a virtual machine's card or a
 * plain framebuffer: one with a render node and none of these drivers. */
static bool real_gpu(void)
{
    static const char *const virtual[] = { "virtio_gpu", "virtio-pci", "vmwgfx", "vboxvideo", "qxl", "bochs-drm", "cirrus",
                                           "cirrus-qemu", "hyperv_drm", "simple-framebuffer", "vkms", "vgem", NULL };
    bool found = false;
    glob_t g;
    if (glob("/sys/class/drm/renderD*/device/driver", 0, NULL, &g) != 0)
        return false;
    for (size_t i = 0; i < g.gl_pathc && !found; i++) {
        char *driver = realpath(g.gl_pathv[i], NULL);
        if (driver) {
            char *name = g_path_get_basename(driver);
            found = !g_strv_contains(virtual, name);
            g_free(name);
        }
        free(driver);
    }
    globfree(&g);
    return found;
}

/* session.json "tear_free": by default where a graphics card does the work. */
static bool tear_free(Json *config)
{
    Json *value = json_get(config, "tear_free");
    return value && value->type != J_NULL ? json_truthy(config, "tear_free", false) : real_gpu();
}

/* X draws straight into the picture that the monitor is showing, so a moving
 * window's edges are out of line between two parts of the screen (tearing).
 * bridge-wm/frames.c shows whole pictures in step with the monitor. */
static Proc *start_frames(void)
{
    if (!S.tear_free)
        return NULL;
    char *program = bridge("frames");
    Proc *p = NULL;
    if (is_executable(program)) {
        char **command = strv_new(program, NULL);
        p = spawn(command, "frames");
        g_strfreev(command);
    } else
        say("No %s: run bridge-wm/build.sh (scripts/setup.sh does)", program);
    g_free(program);
    return p;
}

/* Again when it ended, at most three times in two minutes; X then draws by
 * itself. Not when it cannot work here (3), as with a compositing manager. */
static Proc *restart_frames(Proc *ended, GArray *restarts)
{
    if (ended->status == 3) {
        say("whole pictures are not available here; see frames.log");
        return NULL;
    }
    double now = monotonic();
    g_array_append_val(restarts, now);
    while (restarts->len && now - g_array_index(restarts, double, 0) > 120)
        g_array_remove_index(restarts, 0);
    if (restarts->len > 3) {
        say("frames keeps exiting; see frames.log");
        return NULL;
    }
    return start_frames();
}

/* Wait until the WM manages the screen (_NET_SUPPORTING_WM_CHECK), or has
 * ended (check_wm then decides). */
static void wait_wm(double timeout)
{
    xcb_atom_t check = atom("_NET_SUPPORTING_WM_CHECK");
    double end = monotonic() + timeout;
    while (monotonic() < end) {
        if (proc_poll(S.wm))
            return;
        xcb_get_property_reply_t *r = property(S.root_window, check);
        free(r);
        if (r)
            return;
        sleep_seconds(0.02);
    }
}

/* Start the WM again when it has ended; fatal when it ends too often. */
static void check_wm(const char *when)
{
    if (!S.wm || !proc_poll(S.wm) || S.stopping)
        return;
    double now = monotonic();
    while (S.wm_starts->len && now - g_array_index(S.wm_starts, double, 0) > WM_RESTART_WINDOW)
        g_array_remove_index(S.wm_starts, 0);
    if (S.wm_starts->len >= WM_RESTARTS)
        fatal("The window manager ended %s again and again; see wm.log.", when);
    g_array_append_val(S.wm_starts, now);
    char *message = g_strdup_printf("wm exited %s (%d); starting it again", when, S.wm->status);
    say("%s, see wm.log", message);
    /* wm.log, where the message points: after the ended WM's output. */
    char *log = path(S.state, "wm.log", NULL);
    FILE *f = fopen(log, "a");
    if (f) {
        fprintf(f, "%s\n", message);
        fclose(f);
    }
    g_free(log);
    g_free(message);
    start_wm();
    wait_wm(3);
    if (proc_poll(S.wm))
        fatal("The window manager ended %s; see wm.log.", when);
}

/* Screen savers, lock, permission prompt --------------------------------------- */

/* The polkit agent with its permission prompt, or NULL. */
static char **agent_command(void)
{
    if (!S.permission_prompt)
        return NULL;
    char *assets = shell_assets(), *agent = bridge("polkit-agent");
    char *request = S.lock_screen ? path(S.ipc, "lock-request", NULL) : NULL;
    char **command = screen_agent_command(agent, POLKIT_HELPER, assets, S.shell->name, S.dpi, request);
    g_free(request);
    g_free(agent);
    g_free(assets);
    return command;
}

/* The shell's lock screen, or NULL. XP's (greeter/xp-lock.c) is kept ready
 * (session/screen.c's standby); Windows 7's and ReactOS's
 * (greeter/shell-lock.c) start when the screen locks, so that they take no
 * memory while it is unlocked. */
static char **lock_command(void)
{
    if (!S.lock_screen)
        return NULL;
    char **command = NULL;
    if (S.shell->name) {
        char *program = bridge("shell-lock");
        if (!is_executable(program))
            say("shell-lock is not built (bridge-wm/build.sh): no lock screen");
        else {
            char *assets = shell_assets(), *lang = language();
            command = screen_shell_lock_command(program, S.shell->name, assets, lang, S.dpi);
            g_free(lang);
            g_free(assets);
        }
        g_free(program);
        return command;
    }
    char *locker = bridge("xp-lock");
    if (!is_executable(locker))
        say("xp-lock is not built (bridge-wm/build.sh): no lock screen");
    else {
        char *assets = xp_assets(), *dpi = g_strdup_printf("%d", S.dpi);
        command = strv_new(locker, "--dpi", dpi, "--assets", assets, NULL);
        g_free(dpi);
        g_free(assets);
    }
    g_free(locker);
    return command;
}

/* Screen savers, the lock screen and the permission prompt, once the shell is up. */
static void start_guard(void)
{
    if (!S.guarded || S.guard)
        return;
    char *idle = bridge("idle-watch");
    bool idle_ok = is_executable(idle);
    /* In the Windows 7 session idle-watch serves the power plan only: its
     * screen savers are not there yet. */
    if (S.screen_saver && !idle_ok)
        say("idle-watch is not built (bridge-wm/build.sh): no screen saver");
    char **lock = lock_command();
    char **logind = NULL;
    if (lock) {
        char *watch = bridge("logind-watch");
        if (S.lock_on_suspend && is_executable(watch))
            logind = strv_new(watch, NULL);
        else if (S.lock_on_suspend)
            say("logind-watch is not built (bridge-wm/build.sh): no lock on suspend");
        g_free(watch);
    }
    char **saver = strv_new(S.wine, NULL);
    char *windows_half = bridge("linux-desktop.exe");
    char **windows_command = is_file(windows_half) ? strv_new(S.wine, windows_half, NULL) : NULL;
    g_free(windows_half);
    char **idle_command = S.screen_saver && idle_ok ? strv_new(idle, NULL) : NULL;
    char **agent = agent_command();
    ScreenConfig c = { .prefix = S.prefix, .ipc = S.ipc, .logs = S.state, .env = S.env, .saver_command = saver,
                       .windows_half = windows_command,
                       .idle_command = idle_command, .lock_command = lock, .logind_command = logind,
                       .agent_command = agent, .dpms = S.dpms, .standby = S.xp, .win7 = S.win7, .batteries = -1 };
    S.guard = screen_new(&c);
    screen_start(S.guard);
    g_strfreev(saver);
    g_strfreev(windows_command);
    g_strfreev(idle_command);
    g_strfreev(agent);
    g_strfreev(lock);
    g_strfreev(logind);
    g_free(idle);
}

static void close_guard(void)
{
    if (S.guard) {
        screen_close(S.guard, halt);
        screen_free(S.guard);
        S.guard = NULL;
    }
    S.guarded = false;
}

/* Taskbar and waiting ------------------------------------------------------------ */

/* Wake for the changes of TASKBAR only, or of every top-level window while
 * there is none. Each step of a window drag changes top-level windows, and
 * waking for them cost a tenth of a core on an Atom. */
static void watch(xcb_window_t taskbar)
{
    if (taskbar) {
        xcb_void_cookie_t c = xcb_change_window_attributes_checked(
            S.x, taskbar, XCB_CW_EVENT_MASK, (uint32_t[]){ XCB_EVENT_MASK_STRUCTURE_NOTIFY });
        xcb_generic_error_t *e = xcb_request_check(S.x, c);
        if (e) {
            free(e);
            event_mask(S.root_window, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY);
            return;
        }
        event_mask(S.root_window, XCB_EVENT_MASK_NO_EVENT);
    } else
        event_mask(S.root_window, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY);
}

/* Whether the shell's taskbar is there. The taskbar found last time is
 * checked first; a full search asks the X server about every top-level window. */
static bool tray(void)
{
    int n;
    xcb_window_t *windows;
    if (S.tray_window == XCB_NONE)
        windows = top_level(&n);
    else {
        windows = g_new(xcb_window_t, 1);
        windows[0] = S.tray_window;
        n = 1;
    }
    for (int i = 0; i < n; i++) {
        xcb_window_t w = windows[i];
        xcb_get_property_reply_t *p = property(w, S.class_atom);
        bool match = false;
        if (p) {
            int length = xcb_get_property_value_length(p);
            char *value = g_strndup(xcb_get_property_value(p), length);
            match = !g_ascii_strcasecmp(value, "shell_traywnd");
            g_free(value);
            free(p);
        }
        if (!match || !viewable(w))
            continue;
        if (S.tray_window != w)
            watch(w);
        S.tray_window = w;
        xcb_get_geometry_reply_t *g = xcb_get_geometry_reply(S.x, xcb_get_geometry(S.x, w), NULL);
        if (!g)
            continue;
        /* Along the screen's edge it is docked to: Windows 7's taskbar
         * properties (and dragging an unlocked taskbar) dock it left or
         * right too, where it is narrow and tall. */
        int width = g->width, height = g->height;
        free(g);
        g_free(windows);
        return MAX(width, height) >= 200 && MIN(width, height) >= 20;
    }
    g_free(windows);
    if (S.tray_window != XCB_NONE) {
        S.tray_window = XCB_NONE;
        watch(XCB_NONE);
        return tray();
    }
    return false;
}

/* Monitors plugged in or out on X (session/settings.c, "display-hotplug"). */

/* Note whether OUTPUT is connected; its name when it just was, for the caller to free. */
static char *note_monitor(xcb_randr_output_t output, bool *changed)
{
    char *name = NULL;
    xcb_randr_get_output_info_reply_t *info = xcb_randr_get_output_info_reply(
        S.x, xcb_randr_get_output_info(S.x, output, XCB_CURRENT_TIME), NULL);
    if (!info)
        return NULL;
    bool known = g_hash_table_contains(S.monitors, GUINT_TO_POINTER(output));
    bool connected = info->connection == XCB_RANDR_CONNECTION_CONNECTED;
    if (connected && !known) {
        g_hash_table_add(S.monitors, GUINT_TO_POINTER(output));
        name = g_strndup((const char *)xcb_randr_get_output_info_name(info),
                         xcb_randr_get_output_info_name_length(info));
    } else if (!connected && known) {
        g_hash_table_remove(S.monitors, GUINT_TO_POINTER(output));
    }
    *changed = connected != known;
    free(info);
    return name;
}

/* After the recorded modes are set: those outputs are there from the start. */
static void watch_monitors(void)
{
    const xcb_query_extension_reply_t *randr = xcb_get_extension_data(S.x, &xcb_randr_id);
    if (!randr || !randr->present)
        return;
    /* (RandR's requests need the client's version first.) */
    free(xcb_randr_query_version_reply(S.x, xcb_randr_query_version(S.x, 1, 3), NULL));
    S.monitors = g_hash_table_new(NULL, NULL);
    S.plugged = g_ptr_array_new_with_free_func(g_free);
    xcb_randr_select_input(S.x, S.root_window, XCB_RANDR_NOTIFY_MASK_OUTPUT_CHANGE);
    xcb_randr_get_screen_resources_current_reply_t *r = xcb_randr_get_screen_resources_current_reply(
        S.x, xcb_randr_get_screen_resources_current(S.x, S.root_window), NULL);
    if (!r)
        return;
    xcb_randr_output_t *outputs = xcb_randr_get_screen_resources_current_outputs(r);
    bool changed;
    for (int i = 0; i < xcb_randr_get_screen_resources_current_outputs_length(r); i++)
        g_free(note_monitor(outputs[i], &changed));
    free(r);
    S.randr_event = randr->first_event;
}

/* An event of the X connection: a monitor's waits for the others of a docking
 * station, and for a program of the user's that sets the outputs itself. */
static void monitor_event(const xcb_generic_event_t *e)
{
    const xcb_randr_notify_event_t *notify = (const void *)e;
    if (!S.randr_event || (e->response_type & 0x7f) != S.randr_event + XCB_RANDR_NOTIFY ||
        notify->subCode != XCB_RANDR_NOTIFY_OUTPUT_CHANGE)
        return;
    bool changed = false;
    char *name = note_monitor(notify->u.oc.output, &changed);
    if (name)
        g_ptr_array_add(S.plugged, name);
    if (changed)
        S.hotplug_at = monotonic() + 1;
}

static void hotplug(void)
{
    S.hotplug_at = 0;
    char *helper = bridge("settings"), *layout = path(S.ipc, "displays-before.json", NULL);
    char **command = strv_new(helper, "display-hotplug", layout, NULL);
    for (guint i = 0; i < S.plugged->len; i++)
        strv_append(&command, S.plugged->pdata[i]);
    g_ptr_array_set_size(S.plugged, 0);
    spawn(command, "settings");
    g_strfreev(command);
    g_free(layout);
    g_free(helper);
}

static void check_x(void)
{
    if (xcb_connection_has_error(S.x)) {
        S.stopping = true;
        fatal("the X server connection was lost");
    }
}

/* Sleep until a window changes, one of the processes exits, a signal comes or
 * the timeout passes (< 0: none). It also wakes for the screen savers and the
 * lock screen, and handles them. */
static void wait_for(Proc **procs, int count, double timeout)
{
    reap();
    GArray *fds = g_array_new(FALSE, FALSE, sizeof(int));
    int x_fd = xcb_get_file_descriptor(S.x);
    g_array_append_val(fds, x_fd);
    g_array_append_val(fds, S.wakeup[0]);
    GPtrArray *all = g_ptr_array_new();
    for (int i = 0; i < count; i++)
        if (procs[i])
            g_ptr_array_add(all, procs[i]);
    /* Every child: one that ends is reaped at once (no zombies). */
    for (guint i = 0; i < S.processes->len; i++)
        if (!g_ptr_array_find(all, S.processes->pdata[i], NULL))
            g_ptr_array_add(all, S.processes->pdata[i]);
    if (S.guard) {
        screen_fds(S.guard, fds);
        if (screen_processes(S.guard, all))
            timeout = 0; /* exited since it was handled */
    }
    for (guint i = 0; i < all->len; i++) {
        Proc *p = all->pdata[i];
        if (!proc_poll(p) && p->pidfd >= 0)
            g_array_append_val(fds, p->pidfd);
    }
    g_ptr_array_free(all, TRUE);
    struct pollfd *pfds = g_new0(struct pollfd, fds->len);
    for (guint i = 0; i < fds->len; i++)
        pfds[i] = (struct pollfd){ g_array_index(fds, int, i), POLLIN, 0 };
    for (;;) {
        bool other = false;
        xcb_flush(S.x);
        xcb_generic_event_t *queued = xcb_poll_for_queued_event(S.x);
        if (!queued && !S.stopping) {
            for (guint i = 0; i < fds->len; i++)
                pfds[i].revents = 0;
            double sleep = timeout;
            if (S.hotplug_at) {
                double left = fmax(0, S.hotplug_at - monotonic());
                sleep = timeout < 0 ? left : fmin(timeout, left);
            }
            int r = poll(pfds, fds->len, sleep < 0 ? -1 : (int)ceil(sleep * 1000));
            if (r > 0)
                for (guint i = 1; i < fds->len; i++)
                    other = other || pfds[i].revents;
        }
        char drain[512];
        while (read(S.wakeup[0], drain, sizeof(drain)) > 0)
            ;
        bool moves = true;
        for (xcb_generic_event_t *e = queued ? queued : xcb_poll_for_event(S.x); e; e = xcb_poll_for_event(S.x)) {
            moves = (e->response_type & 0x7f) == XCB_CONFIGURE_NOTIFY && moves;
            monitor_event(e);
            xsettings_event(S.x, e);
            free(e);
        }
        check_x();
        if (S.hotplug_at && monotonic() >= S.hotplug_at && !S.stopping)
            hotplug();
        /* Without a timeout the taskbar is up: windows that only move or
         * change size (each step of a drag) need no check. */
        if (timeout >= 0 || !moves || S.stopping || other) {
            if (S.guard && !S.stopping)
                screen_handle(S.guard);
            break;
        }
    }
    g_free(pfds);
    g_array_free(fds, TRUE);
}

/* Wine ---------------------------------------------------------------------------- */

static void stop_wine(void)
{
    char *directory = g_path_get_dirname(S.wine);
    char *server = path(directory, "wineserver", NULL);
    for (guint i = 0; i < S.wine_envs->len; i++) {
        char **env = S.wine_envs->pdata[i];
        char **kill_command = strv_new(server, "-k", NULL), **wait_command = strv_new(server, "-w", NULL);
        run_command(kill_command, env, NULL, false, 10);
        run_command(wait_command, env, NULL, false, 10);
        g_strfreev(kill_command);
        g_strfreev(wait_command);
    }
    g_free(server);
    g_free(directory);
}

/* The blue screen of this Windows (../yesterdesk-shared/screen/stop-screen.cpp) until a key:
 * STOP is its code and parameters, LOG (may be NULL) where the messages are. It
 * needs no Wine and no WM. Whether the user asks for the repair terminal (F8),
 * which REPAIR offers. */
static bool stop_screen(const char *stop, const char *reason, const char *log, bool repair)
{
    hide_welcome();
    char *locked = S.ipc ? path(S.ipc, "lock", NULL) : NULL;
    if (locked && is_file(locked)) {
        /* The lock screen holds the keyboard. Only the end of the session is behind a key now. */
        close_guard();
        repair = false;
    } else if (S.guard)
        screen_stop_saving(S.guard);
    g_free(locked);
    const char *version = json_str(S.config, "shell", NULL);
    char *name = g_path_get_basename(S.config_path);
    for (size_t i = 0; !version && i < SHELL_COUNT; i++)
        if (!strcmp(SHELLS[i].config, name))
            version = SHELLS[i].key;
    if (!shell_find(version))
        version = "xp";
    char *assets = strcmp(version, "xp") ? g_strconcat("assets-", version, NULL) : g_strdup("assets");
    char *program = path(checkout_root(), ".local/bridge/stop-screen", NULL);
    char *text = path(checkout_root(), ".local", assets, "stop.txt", NULL);
    char **command = strv_new(program, version, stop, reason, log ? log : "", "--text", text, NULL);
    if (repair)
        strv_append(&command, "--repair");
    SpawnOptions o = { 0 };
    Proc *p = proc_spawn(command, &o);
    if (!p)
        say("cannot start %s: %s", program, strerror(errno));
    while (p && !proc_wait(p, 0.5))
        if (S.stopping)
            kill(p->pid, SIGTERM);
    bool wanted = p && p->status == 8 && !S.stopping;
    proc_free(p);
    g_strfreev(command);
    g_free(text);
    g_free(program);
    g_free(assets);
    g_free(name);
    return wanted;
}

/* One session at a time runs in the prefix that all shells share: it holds a
 * lock for its life. Wine programs that are there without a session are an
 * earlier one's, and would keep the shell's part from being changed. */
static void claim_prefix(void)
{
    char *directory = path(S.prefix, ".yesterdesk-nt", NULL), *file = path(directory, "session.lock", NULL);
    g_mkdir_with_parents(directory, 0755);
    int fd = open(file, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (fd >= 0) {
        double end = monotonic() + 10; /* for one that is ending */
        int busy;
        while ((busy = flock(fd, LOCK_EX | LOCK_NB)) && errno == EWOULDBLOCK && monotonic() < end)
            sleep_seconds(0.2);
        if (busy && errno == EWOULDBLOCK) {
            S.stop = "6F,C0000043";
            fatal("Another session of this user is running (in %s). Log off from it first.", S.prefix);
        }
    }
    g_free(file);
    g_free(directory);
    char *bin = g_path_get_dirname(S.wine), *server = path(bin, "wineserver", NULL);
    char **env = env_set(g_get_environ(), "WINEPREFIX", S.prefix);
    char **kill_command = strv_new(server, "-k", NULL), **wait_command = strv_new(server, "-w", NULL);
    run_command(kill_command, env, NULL, false, 10);
    run_command(wait_command, env, NULL, false, 10);
    g_strfreev(kill_command);
    g_strfreev(wait_command);
    g_strfreev(env);
    g_free(server);
    g_free(bin);
}

/* The shell's part of the prefix that all shells share, from its template
 * (w4w shared): the shell of the last login gives way to this one's. HOW:
 * "use", or "prepare", which also imports the shells' earlier prefixes where
 * scripts/setup.sh could not, under a running session. */
static void use_template(const char *how)
{
    if (!S.template)
        return;
    if (!strcmp(how, "use"))
        claim_prefix();
    char *w4w = path(S.root, W4W, NULL);
    char **command = strv_new(w4w, "shared", how, S.prefix, S.shell->key, S.template, NULL);
    double started = monotonic();
    char *log = path(g_get_user_runtime_dir(), "yesterdesk-nt-shared.log", NULL), *text = NULL;
    unlink(log);
    int result = run_command(command, NULL, log, false, -1);
    if (g_file_get_contents(log, &text, NULL, NULL))
        say("%s", g_strstrip(text));
    if (result)
        fatal("The files of this Windows could not be put into %s. %s", S.prefix, text ? text : "");
    g_free(text);
    g_free(log);
    say("%s is ready for %s (%.1f s)", S.prefix, S.shell->key, monotonic() - started);
    g_strfreev(command);
    g_free(w4w);
}

/* The programs' prefix must not be outdated when the session's first Wine
 * program starts there (the proxy, the shell): Wine would update it by
 * itself, with its offer to install Wine Mono (which XP's own Add or Remove
 * Programs answers) and with its registrations over the shell's, after which
 * the shell is a folder window and no desktop. The update is the stage's,
 * which registers the shell again; the prefix of all shells has the record
 * with the template's part (w4w shared). Where they leave it outdated all
 * the same, w4w wine-hold has Wine leave the prefix alone: the session runs
 * as before the update, and the next login's stage or w4w shared brings it. */
static void hold_update(void)
{
    if (prefix_update(S.wine, S.prefix) != PREFIX_OUTDATED)
        return;
    char *w4w = path(S.root, W4W, NULL);
    char **command = strv_new(w4w, "wine-hold", S.prefix, "--wine", S.wine, NULL);
    int result = run_command(command, NULL, NULL, false, 60);
    if (result)
        say("%s is not up to date with this Wine, and w4w wine-hold failed (%d): Wine updates it by itself", S.prefix,
            result);
    else
        say("%s is not up to date with this Wine: its update waits for the next login", S.prefix);
    g_strfreev(command);
    g_free(w4w);
}

/* XP Explorer's additions that an update during a session could not make
 * (scripts/setup.sh leaves the file); the Welcome screen covers it. Once: a
 * failure must not slow down every login. */
static void add_additions(void)
{
    char *prefix = S.template ? S.template : S.prefix;
    char *pending = path(prefix, ".additions-pending", NULL);
    if (S.xp && !S.wine_waits && is_file(pending)) {
        char *script = path(S.root, "scripts/xp-additions.sh", NULL);
        char *log = path(S.state, "additions.log", NULL);
        /* Its whole process group, if it hangs: the login must go on. */
        char **command = strv_new("timeout", "-k", "10", "1200", script, prefix, S.wine, NULL);
        double started = monotonic();
        int result = run_command(command, NULL, log, false, -1);
        if (result)
            say("The XP Explorer additions failed (%d): see %s and run scripts/setup.sh again", result, log);
        else
            say("Added the XP Explorer additions in %.0f s", monotonic() - started);
        unlink(pending);
        g_strfreev(command);
        g_free(log);
        g_free(script);
    }
    g_free(pending);
}

/* At a log off, end what else runs in the login session (session/logoff.c), while the X server is still there. */
static void end_programs(void)
{
    char *scope = logoff_login_scope(g_getenv("DISPLAY"), NULL, NULL);
    if (!scope)
        return; /* not the session's own supervisor */
    GArray *members = logoff_members(scope);
    g_free(scope);
    if (!members) {
        printf("Could not end the login session's other programs: %s\n", strerror(errno));
        fflush(stdout);
        return;
    }
    pid_t keep = S.welcome ? S.welcome->pid : 0;
    GPtrArray *ended = g_ptr_array_new_with_free_func(g_free), *left = g_ptr_array_new_with_free_func(g_free);
    logoff_end((pid_t *)members->data, members->len, &keep, keep ? 1 : 0, LOGOFF_WAIT, ended, left);
    const char *headings[] = { "Ended at log off", "Still running after SIGTERM" };
    GPtrArray *lists[] = { ended, left };
    for (int k = 0; k < 2; k++)
        if (lists[k]->len) {
            g_ptr_array_add(lists[k], NULL);
            char *joined = g_strjoinv(", ", (char **)lists[k]->pdata);
            printf("%s: %s\n", headings[k], joined);
            fflush(stdout);
            g_free(joined);
        }
    g_ptr_array_free(ended, TRUE);
    g_ptr_array_free(left, TRUE);
    g_array_free(members, TRUE);
}

/* The session ----------------------------------------------------------------------- */

static bool end_requested(Proc *shell)
{
    /* Finish the session after an XP log off, shut down or restart. */
    char *text = read_text(S.request);
    if (!text)
        return false;
    char *request = g_strstrip(text);
    if (strcmp(request, "logoff") && strcmp(request, "shutdown") && strcmp(request, "reboot")) {
        g_free(text);
        return false;
    }
    /* The icon's "Restart": Windows alone starts again. One that a program
     * held up is forgotten after two minutes. */
    char *again = path(S.ipc, "restart-windows", NULL);
    struct stat asked;
    bool only_windows = !strcmp(request, "reboot") && !stat(again, &asked) && time(NULL) - asked.st_mtime < 120;
    unlink(again);
    g_free(again);
    if (only_windows) {
        proc_wait(shell, 30); /* wineboot ends the applications first */
        S.windows_again = true;
        g_free(text);
        return false;
    }
    close_guard();
    show_welcome("logoff");
    wait_welcome(5);
    /* Exit Windows' sound when shutting down or restarting, as XP and Windows 7
     * play them; Windows 2000 plays it at a log off too. */
    Proc *sound = play_sound(!strcmp(request, "logoff") && !S.win2k ? "WindowsLogoff" : "SystemExit");
    proc_wait(shell, 30); /* let wineboot end the applications first */
    if (sound)
        proc_wait(sound, 10); /* the log off sound ends before the session */
    char *extra = g_strdup_printf(",\n  \"request\": \"%s\"", request);
    status_write("ending", extra);
    g_free(extra);
    tell_welcome("saving");
    {
        /* A rotation made from Linux, for the next logon (session/settings.c). */
        char *helper = bridge("settings");
        char **record = strv_new(helper, "display-logoff", NULL);
        run_command(record, S.env, NULL, false, 10);
        g_strfreev(record);
        g_free(helper);
    }
    S.stopping = true;
    char **command = !strcmp(request, "shutdown") ? S.shutdown_command
                   : !strcmp(request, "reboot")   ? S.reboot_command : NULL;
    if (command) {
        tell_welcome("shutdown");
        sleep_seconds(0.5); /* for the screen to show the line */
        S.powering_off = true;
        /* Not one of the session's processes, which close_session ends. */
        SpawnOptions o = { .devnull_out = true, .new_session = true };
        proc_free(proc_spawn(command, &o));
    }
    g_free(text);
    return true;
}

/* Windows 7's files have their texts in MUI files, of which the prefix holds
 * the installation medium's language only (C:\w7\ja-JP), and Wine looks for
 * the session's language and for en-US (patch ntdll-mui-files). Without either the shell
 * has no menus or strings and ends at once: say so in the log, and on the
 * stop screen when it comes to that. LOCALE is the session's. */
static void check_language(const char *locale)
{
    if (!S.win7)
        return;
    /* ja_JP.UTF-8@x is ja-JP; C and POSIX are en-US */
    char *wanted = g_strdup(locale ? locale : "");
    wanted[strcspn(wanted, ".@")] = 0;
    g_strdelimit(wanted, "_", '-');
    if (!*wanted || !g_ascii_strcasecmp(wanted, "C") || !g_ascii_strcasecmp(wanted, "POSIX")) {
        g_free(wanted);
        wanted = g_strdup("en-US");
    }
    char *folder = path(S.prefix, "drive_c/w7", NULL), *held = NULL;
    if (S.template && !g_file_test(folder, G_FILE_TEST_IS_DIR)) {
        g_free(folder);
        folder = path(S.template, "drive_c/w7", NULL);
    }
    bool found = false;
    GDir *dir = g_dir_open(folder, 0, NULL);
    const char *name;
    while (dir && (name = g_dir_read_name(dir))) {
        char *mui = path(folder, name, "w7-explorer.exe.mui", NULL);
        if (is_file(mui)) {
            /* A locale without a country ("ja") is its language's default one. */
            size_t n = strlen(wanted);
            if (!g_ascii_strcasecmp(name, "en-US") || !g_ascii_strcasecmp(name, wanted) ||
                (!strchr(wanted, '-') && !g_ascii_strncasecmp(name, wanted, n) && name[n] == '-'))
                found = true;
            else if (!held)
                held = g_strdup(name);
        }
        g_free(mui);
    }
    if (dir)
        g_dir_close(dir);
    if (!found && held) {
        char *works = g_strdup(held);
        g_strdelimit(works, "-", '_');
        say("The session's locale is %s, but the prefix holds Windows 7's texts in %s only (the installation "
            "medium's language): the shell is not expected to start. Set \"locale\" in %s to %s.UTF-8",
            locale && *locale ? locale : "unset", held, S.config_path, works);
        S.language_notice = g_strdup_printf(
            "The shell of Windows 7 could not be started. The session's locale is %s, but only the display "
            "language %s is here (the installation medium's). Set \"locale\" in %s to %s.UTF-8 and log in again.",
            locale && *locale ? locale : "-", held, S.config_path, works);
        g_free(works);
    }
    g_free(held);
    g_free(folder);
    g_free(wanted);
}

/* The shell does not stay: the stop screen, and after F8 an escape route. */
static void fallback(const char *stop, const char *reason, const char *log)
{
    status("fallback");
    if (!stop_screen(stop, S.language_notice ? S.language_notice : reason, log, true))
        return;
    char **env = g_strdupv(S.env);
    env = g_environ_unsetenv(env, "YESTERDESK_NT_EXTERNAL_SHELL");
    env = g_environ_unsetenv(env, "YESTERDESK_NT_SHELL");
    /* Native shell COM registrations can also affect builtin explorer. Keep
     * recovery independent of both the XP files and their registry entries. */
    char *recovery = path(S.prefix, "recovery", NULL);
    env = env_set(env, "WINEPREFIX", recovery);
    g_free(recovery);
    env = env_set(env, "WINEDLLOVERRIDES",
                  "explorer,shell32,shdocvw,browseui,shlwapi,comctl32,uxtheme=b;mscoree,mshtml=;winemenubuilder.exe=d");
    g_ptr_array_add(S.wine_envs, env);
    /* A Wine desktop plus file browser and a native terminal gives an escape route. */
    char *home = windows_path(g_get_home_dir());
    char **explorer = strv_new(S.wine, "explorer", home, NULL);
    char **xterm = strv_new("xterm", "-title", "yesterdesk-nt shell recovery", NULL);
    Proc *browser = spawn_env(explorer, "fallback", env);
    Proc *terminal = spawn_env(xterm, "recovery-terminal", env);
    g_strfreev(explorer);
    g_strfreev(xterm);
    g_free(home);
    while (!S.stopping) {
        check_wm("during the fallback");
        if (proc_poll(browser) && proc_poll(terminal))
            break;
        Proc *procs[] = { S.wm, browser, terminal };
        wait_for(procs, 3, -1);
    }
}

static void run(void)
{
    {
        /* The screen resolution that Display Properties kept (session/settings.c). */
        char *helper = bridge("settings");
        char **command = strv_new(helper, "display-restore", NULL);
        if (run_command(command, S.env, NULL, false, 30) == -1001)
            say("display-restore did not finish");
        g_strfreev(command);
        g_free(helper);
        watch_monitors();
    }
    Proc *frames = start_frames();
    show_welcome("logon");
    start_wm();
    wait_wm(3);
    check_wm("at its start");
    GArray *frames_restarts = g_array_new(FALSE, FALSE, sizeof(double));
    if (S.cursor_theme) {
        char *xsetroot = which("xsetroot");
        if (xsetroot) {
            /* The WM's root cursor comes from the core cursor font; xsetroot takes the theme's. */
            char **command = strv_new(xsetroot, "-cursor_name", "left_ptr", NULL);
            run_command(command, S.env, NULL, false, -1);
            g_strfreev(command);
            g_free(xsetroot);
        }
    }
    /* Linux tray icons (StatusNotifierItem) reach the XP notification area
     * through the proxy; the input method shows its mode there. */
    char *tray_bridge = bridge("tray");
    if (is_executable(tray_bridge)) {
        char **command = strv_new(tray_bridge, "--ipc", S.ipc, NULL);
        spawn(command, "tray");
        g_strfreev(command);
    } else
        say("No tray bridge at %s: run bridge-wm/build.sh (scripts/setup.sh does)", tray_bridge);
    g_free(tray_bridge);
    /* Linux applications' notifications (libnotify) show as the shell's own
     * balloons, through the proxy. */
    char *notify_bridge = bridge("notify");
    if (is_executable(notify_bridge)) {
        char **command = strv_new(notify_bridge, "--ipc", S.ipc, NULL);
        spawn(command, "notify");
        g_strfreev(command);
    } else
        say("No notification bridge at %s: run bridge-wm/build.sh (scripts/setup.sh does)", notify_bridge);
    g_free(notify_bridge);
    Proc *im = start_input_method();
    GArray *im_restarts = g_array_new(FALSE, FALSE, sizeof(double));
    /* The keyboard layout is set meanwhile; Wine reads it when it starts. */
    Proc *layout = keyboard();
    /* The mouse and keyboard settings of Mouse and Keyboard Properties, which
     * Wine passes on as they change (session/settings.c). */
    char *settings = bridge("settings");
    char **input = strv_new(settings, "input-prefix", S.prefix, NULL);
    spawn(input, "input");
    g_strfreev(input);
    g_free(settings);
    /* Install only the shell family in this dedicated prefix. Runtime overrides select them. */
    char *w4w = path(S.root, W4W, NULL);
    char **command = strv_new(w4w, S.shell->stage[0], NULL);
    if (S.shell->stage[1])
        strv_append(&command, S.shell->stage[1]);
    strv_append(&command, S.template ? S.template : S.prefix);
    strv_append(&command, "--wine");
    strv_append(&command, S.wine);
    add_additions();
    /* The locale the shell will run in, which need not be the prefix's. */
    const char *locale = json_str(S.config, "locale", NULL);
    if (!locale || !*locale)
        locale = getenv("LC_ALL");
    if (!locale || !*locale)
        locale = getenv("LANG");
    char **stage_env = g_environ_setenv(g_get_environ(), "YESTERDESK_NT_LOCALE", locale ? locale : "", TRUE);
    int staged = run_command(command, stage_env, NULL, false, -1);
    g_strfreev(stage_env);
    g_strfreev(command);
    g_free(w4w);
    if (staged != 0)
        fatal("w4w %s failed (%d)", S.shell->stage[0], staged);
    use_template("prepare"); /* with what the stage brought, after an update */
    hold_update(); /* before the session's first Wine program there */
    check_language(locale);
    if (layout && !proc_wait(layout, 30))
        halt1(layout);
    /* Wine's desktop process keeps the environment of the program that started
     * it. The stage stops any Wine it started; this is for one left from an
     * earlier session, so that the shell starts the desktop. */
    stop_wine();
    GArray *crashes = g_array_new(FALSE, FALSE, sizeof(double));
    int attempt = 0;
    const bool first = first_logon();
    /* Windows 7's explorer plays the startup sound itself, at every start here: not at this one. */
    Proc *silent = S.win7 && !first ? play_sound("--no-startup") : NULL;
    if (silent && !proc_wait(silent, 10))
        halt1(silent);
    while (!S.stopping) {
        check_wm("during the session");
        attempt++;
        unlink(S.request);
        char *ipc_win = windows_path(S.ipc);
        char **proxy_command = strv_new(S.wine, S.proxy, ipc_win, NULL);
        /* The XP, Windows 7 and Windows 2000 sessions' proxy also follows their
         * input languages (session/keyboard.c). */
        if (S.xp || S.win7 || S.win2k) {
            char *follow = bridge("keyboard");
            strv_append(&proxy_command, follow);
            g_free(follow);
        }
        Proc *proxy = spawn(proxy_command, "proxy");
        g_strfreev(proxy_command);
        g_free(ipc_win);
        char **shell_command = strv_new(S.wine, S.shell->command, NULL);
        Proc *shell = spawn(shell_command, "xp-shell");
        g_strfreev(shell_command);
        double started = monotonic();
        Progress progress = { started, session_cpu(), false };
        bool ready = false;
        double missing = -1; /* since when the started shell's taskbar is away */
        while (!S.stopping) {
            check_wm("during the session");
            if (im && proc_poll(im))
                im = restart_input_method(im_restarts);
            if (frames && proc_poll(frames))
                frames = restart_frames(frames, frames_restarts);
            bool has_tray = tray();
            if (has_tray && !ready) {
                ready = true;
                char *extra = g_strdup_printf(",\n  \"attempt\": %d", attempt);
                status_write("xp-shell", extra);
                g_free(extra);
                hide_welcome();
                /* Windows 2000 has no logon sound: it plays Start Windows at each logon. */
                if (attempt == 1 && !(S.win7 && first))
                    play_sound(S.win2k || first ? "SystemStart" : "WindowsLogon");
                start_guard();
                start_removable();
                /* One at a time, while the desktop is already usable */
                Due tasks[] = { { 1, start_look }, { 2, start_tray_icon }, { 3, start_automation }, { 4, start_linux_desktop }, { 5, start_linux_menu }, { 8, start_shell_verbs }, { 9, reconnect_drives },
                                { 10, start_drive_watch }, { 11, start_autorun },
                                { 12, start_shares }, { 13, start_windows_update }, { 15, start_network_places } };
                later(tasks, G_N_ELEMENTS(tasks));
            }
            if (ready && has_tray)
                missing = -1;
            else if (ready && (proc_poll(shell) || is_file(S.request)))
                break; /* The shell exited, or logs off: no waiting for the taskbar. */
            else if (ready && missing < 0)
                missing = monotonic();
            else if (ready && monotonic() - missing > TASKBAR_GRACE)
                break;
            if (!ready) {
                double waited = monotonic() - started;
                bool going_on = still_starting(&progress);
                if (proc_poll(shell) || (waited > S.readiness_timeout && !going_on) ||
                    waited > MAX(S.readiness_timeout, READINESS_LIMIT))
                    break;
            }
            if (proc_poll(proxy))
                break;
            /* While the shell starts, its taskbar may get its class or size
             * without an event this client sees; check every second. */
            double next_due = run_due();
            Proc *procs[] = { S.wm, im, frames, proxy, shell };
            wait_for(procs, 5, ready && missing < 0 ? next_due : 1);
        }
        if (S.stopping)
            break;
        g_array_set_size(S.due, 0); /* the next shell's start plans them again */
        if (end_requested(shell))
            break;
        bool shell_ended = proc_poll(shell), proxy_ended = proc_poll(proxy);
        halt1(shell);
        halt1(proxy);
        /* Release the prior desktop manager too; environment is inherited at its creation. */
        stop_wine();
        if (S.windows_again) {
            S.windows_again = false;
            continue;
        }
        double now = monotonic();
        g_array_append_val(crashes, now);
        while (crashes->len && now - g_array_index(crashes, double, 0) > 120)
            g_array_remove_index(crashes, 0);
        char *extra = g_strdup_printf(",\n  \"attempt\": %d,\n  \"failures\": %u", attempt, crashes->len);
        status_write("retry", extra);
        g_free(extra);
        if ((int)crashes->len >= S.failures) {
            char *stop = g_strdup_printf("C000021A,%X,%u", shell_ended ? (unsigned)shell->status : 0, crashes->len);
            char *reason = g_strdup_printf(
                shell_ended ? "The shell of Windows (%s) ended by itself %u times within two minutes."
                : proxy_ended ? "The program that joins the shell (%s) with the windows of Linux ended %u times within two minutes."
                              : "The shell of Windows (%s) was started %u times, and its taskbar did not come or did not stay.",
                S.shell->module, crashes->len);
            char *log = path(S.state, shell_ended || !proxy_ended ? "xp-shell.log" : "proxy.log", NULL);
            fallback(stop, reason, log);
            g_free(log);
            g_free(reason);
            g_free(stop);
            break;
        }
        sleep_seconds(1);
    }
    g_array_free(crashes, TRUE);
    g_array_free(im_restarts, TRUE);
    g_array_free(frames_restarts, TRUE);
}

static void close_session(void)
{
    S.stopping = true;
    close_guard();
    /* Reversed, as they were started; the mounter after Wine. */
    GPtrArray *ending = g_ptr_array_new();
    for (int i = S.processes->len - 1; i >= 0; i--)
        if (S.processes->pdata[i] != S.mounter)
            g_ptr_array_add(ending, S.processes->pdata[i]);
    halt((Proc **)ending->pdata, ending->len);
    g_ptr_array_free(ending, TRUE);
    stop_wine();
    /* After Wine, which may hold files open: it locks the encrypted drives it unlocked. */
    if (S.mounter)
        halt1(S.mounter);
    /* Linux programs that left their process groups. The system ends them
     * itself when it shuts down. */
    if (!S.powering_off)
        end_programs();
    /* The log-off screen leaves its last image as the root window's background. */
    hide_welcome();
    reap();
    if (S.x)
        xcb_disconnect(S.x);
    S.x = NULL;
    char **rm = strv_new("rm", "-rf", "--", S.ipc, NULL);
    run_command(rm, NULL, NULL, true, 30);
    g_strfreev(rm);
    status("stopped");
}

static void on_signal(int signal_number)
{
    (void)signal_number;
    int e = errno;
    S.stopping = true;
    (void)!write(S.wakeup[1], "x", 1);
    errno = e;
}

/* With "huge_pages": false, no transparent huge pages for this process and
 * what it starts, which all inherit it. They cost memory: khugepaged turns
 * areas with one used page into whole 2 MB pages. */
static void huge_pages(void)
{
    Json *v = json_get(S.config, "huge_pages");
    if (!v || v->type != J_BOOL || v->boolean)
        return;
    if (prctl(PR_SET_THP_DISABLE, 1, 0, 0, 0))
        printf("Could not switch huge pages off: %s\n", strerror(errno)), fflush(stdout);
}

static char *resolve(const char *name, const char *value)
{
    if (!value)
        fatal("session.json has no \"%s\"", name);
    char *expanded = g_str_has_prefix(value, "~/") ? path(g_get_home_dir(), value + 2, NULL) : g_strdup(value);
    char *real = realpath(expanded, NULL);
    if (!real)
        fatal("%s: %s", expanded, strerror(errno));
    g_free(expanded);
    char *result = g_strdup(real);
    free(real);
    return result;
}

/* An update made during a session leaves its Wine beside the one in use
 * (scripts/setup.sh); it takes its place now, unless another session still
 * runs from that one. */
static void take_wine(void)
{
    char *w4w = path(S.root, W4W, NULL), *install = path(S.root, ".local/wine-install", NULL);
    char *next = g_strconcat(install, ".next", NULL);
    if (g_file_test(next, G_FILE_TEST_IS_DIR)) {
        char **command = strv_new(w4w, "wine-install", "--take", install, NULL);
        S.wine_waits = run_command(command, NULL, NULL, false, -1) != 0;
        say(S.wine_waits ? "the new Wine waits: programs still run from the present one" : "took the new Wine");
        g_strfreev(command);
    }
    g_free(next);
    g_free(install);
    g_free(w4w);
}

static void setup(const char *config_path)
{
    char *error = NULL;
    S.config = json_read_file(config_path, &error);
    if (!S.config || S.config->type != J_OBJECT)
        fatal("%s: %s", config_path, error ? error : "not an object");
    huge_pages();
    S.root = g_strdup(checkout_root());
    /* The disc's language, where setup made it as this computer has not got it (scripts/setup.sh, make_locale). */
    char *spoken = g_strndup(json_str(S.config, "locale", ""), strcspn(json_str(S.config, "locale", ""), "."));
    char *locales = path(S.root, ".local/locale", NULL), *one = g_strdup_printf("%s/%s.utf8", locales, spoken);
    if (*spoken && g_file_test(one, G_FILE_TEST_IS_DIR))
        g_setenv("LOCPATH", locales, TRUE);
    g_free(one);
    g_free(locales);
    g_free(spoken);
    take_wine();
    S.wine = resolve("wine", json_str(S.config, "wine", NULL));
    if (json_str(S.config, "template", NULL)) {
        S.template = resolve("template", json_str(S.config, "template", NULL));
        /* The first login of all makes the shared prefix. */
        if (json_str(S.config, "prefix", NULL))
            g_mkdir_with_parents(json_str(S.config, "prefix", NULL), 0755);
    }
    S.prefix = resolve("prefix", json_str(S.config, "prefix", NULL));
    /* The shell: XP's explorer from the user's media, or ReactOS's or Windows 7's explorer in a prefix made for it. */
    const char *key = json_str(S.config, "shell", "xp");
    S.shell = shell_find(key);
    if (!S.shell)
        fatal("Unsupported shell");
    use_template("use");
    char *marker_path = path(S.prefix, S.shell->marker, NULL);
    if (!is_file(marker_path))
        fatal("Expected a dedicated prefix with %s", S.shell->marker);
    g_free(marker_path);
    S.xp = !strcmp(S.shell->marker, "xp-shell.json");
    S.proxy = bridge("proxy.exe");
    if (!is_file(S.proxy))
        fatal("Build bridge-wm first");
    const char *state = json_str(S.config, "state", NULL);
    S.state = state ? g_strdup(state) : path(g_get_home_dir(), ".local/state/yesterdesk-nt", NULL);
    g_mkdir_with_parents(S.state, 0700);
    /* The logs only grow while a session runs (Wine's debug channels and
     * restarts append). Each session starts them anew and keeps the previous
     * session's as NAME.log.1. */
    DIR *d = opendir(S.state);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)))
            if (g_str_has_suffix(e->d_name, ".log")) {
                char *from = path(S.state, e->d_name, NULL);
                char *to = g_strconcat(from, ".1", NULL);
                rename(from, to);
                g_free(from);
                g_free(to);
            }
        closedir(d);
    }
    const char *runtime = g_getenv("XDG_RUNTIME_DIR");
    {
        char *template = g_strdup_printf("%s/yesterdesk-nt-%d-XXXXXX", runtime ? runtime : "/tmp", getuid());
        if (!mkdtemp(template))
            fatal("%s: %s", template, strerror(errno));
        S.ipc = template;
    }
    /* The tray bridge tells its own stale host (a session that ended without
     * taking it down) from a live one: this process is still here. */
    {
        char *pid = path(S.ipc, "supervisor.pid", NULL);
        char *text = g_strdup_printf("%d\n", (int)getpid());
        g_file_set_contents(pid, text, -1, NULL);
        g_free(text);
        g_free(pid);
    }
    /* Wine's errors, with the time, but not its fixmes: every program of the
     * session inherits this and writes to the shell's or the proxy's log.
     * (+seh logged each window message call of a 32-bit process, several MB
     * within minutes.) session.json's "debug" sets other channels. */
    S.env = g_get_environ();
    S.env = env_set(S.env, "WINEDEBUG", json_str(S.config, "debug", "+timestamp,fixme-all"));
    S.env = environment(S.env);
    S.env = terminal_defaults(S.env);
    S.tear_free = tear_free(S.config);
    Json *im = json_get(S.config, "input_method");
    if (im && im->type != J_NULL && !(im->type == J_STRING && !strcmp(im->string, "fcitx5")))
        fatal("Unsupported input_method");
    S.input_method = im && im->type == J_STRING ? im->string : NULL;
    if (S.input_method) {
        char *program = g_find_program_in_path(S.input_method);
        if (!program) {
            say("%s is not installed: no input method", S.input_method);
            S.input_method = NULL;
        }
        g_free(program);
    }
    if (S.input_method) {
        /* An input method framework already chosen for this login (for
         * example by im-config from Xsession) keeps its variables. */
        const char *names[] = { "XMODIFIERS", "GTK_IM_MODULE", "QT_IM_MODULE", "SDL_IM_MODULE", "CLUTTER_IM_MODULE" };
        bool chosen = false;
        for (int i = 0; i < 5; i++)
            chosen = chosen || (g_getenv(names[i]) && *g_getenv(names[i]));
        if (!chosen) {
            S.env = env_set(S.env, "XMODIFIERS", "@im=fcitx");
            S.env = env_set(S.env, "QT_IM_MODULE", "fcitx");
            S.env = env_set(S.env, "SDL_IM_MODULE", "fcitx");
            S.env = env_set(S.env, "GTK_IM_MODULE", "fcitx");
        }
    }
    /* Linux applications take the XP shell's DPI (LogPixels) and ClearType too. */
    S.dpi = dpi_prefix(S.prefix, !strcmp(S.shell->key, "xp") || !strcmp(S.shell->key, "win2k"));
    S.smoothing = dpi_prefix_smoothing(S.prefix);
    /* For the lock screen and the permission prompt (greeter/). */
    if (S.smoothing != SMOOTHING_CLEARTYPE)
        S.env = env_set(S.env, "YESTERDESK_NT_SMOOTHING", "0");
    S.env = dpi_environment(S.env, S.dpi);
    /* XP's cursors (greeter/install.sh installs them as an X cursor theme): winex11
     * shows Windows' standard cursors through the theme, Linux applications use it too. */
    Json *theme = json_get(S.config, "cursor_theme");
    const char *theme_name = !theme ? "yesterdesk-nt-xp" : theme->type == J_STRING ? theme->string : NULL;
    if (theme_name && *theme_name && find_cursor_theme(theme_name)) {
        S.cursor_theme = g_strdup(theme_name);
        S.env = env_set(S.env, "XCURSOR_THEME", theme_name);
        /* Debian's libXcursor does not look where a user's themes go. */
        if (!g_environ_getenv(S.env, "XCURSOR_PATH")) {
            const char *data = g_environ_getenv(S.env, "XDG_DATA_HOME");
            char *folders = g_strdup_printf("%s/icons:%s/.icons:/usr/share/icons:/usr/share/pixmaps",
                                            data && *data ? data : "~/.local/share", "~");
            S.env = env_set(S.env, "XCURSOR_PATH", folders);
            g_free(folders);
        }
    }
    /* Linux applications take the shell's UI font: that of its message boxes,
     * and MS UI Gothic in Japanese (the prefix's "language"). */
    char *lang = language();
    Json *font = json_get(S.config, "linux_font");
    int pixels = 11 * S.dpi / DPI_DEFAULT;
    char *face = dpi_message_font(S.prefix, &pixels);
    if (!font)
        S.linux_font = g_strdup(!strcmp(lang, "ja") ? "MS UI Gothic" : face ? face : "Tahoma");
    else if (font->type == J_STRING && *font->string)
        S.linux_font = g_strdup(font->string);
    if (S.linux_font)
        S.gtk_font = g_strdup_printf("%s, %g", S.linux_font, pixels * 72.0 / S.dpi);
    if (g_strcmp0(S.linux_font, face))
        S.env = env_set(S.env, "YESTERDESK_NT_LINUX_FONT", S.linux_font ? S.linux_font : "");
    g_free(face);
    g_free(lang);
    S.linux_menu = json_truthy(S.config, "linux_menu", true);
    /* Computers on the local network in My Network Places (session/network-places.c):
     * true, false, or its options ("limit", "grace"). */
    static Json yes = { .type = J_BOOL, .boolean = true };
    S.network_places = json_get(S.config, "network_places");
    if (!S.network_places)
        S.network_places = &yes;
    if (S.network_places->type != J_BOOL && S.network_places->type != J_OBJECT)
        fatal("Invalid network_places");
    /* USB sticks and memory cards mounted as they come (session/removable.c):
     * true, false, or {"forget_autoplay": true} to drop at each logon what
     * AutoPlay's "Always do the selected action" kept (for a demonstration). */
    S.removable = json_get(S.config, "removable");
    if (!S.removable)
        S.removable = &yes;
    if (S.removable->type != J_BOOL && S.removable->type != J_OBJECT)
        fatal("Invalid removable");
    if (S.removable->type == J_OBJECT && json_truthy(S.removable, "forget_autoplay", false))
        S.env = env_set(S.env, "YESTERDESK_NT_AUTOPLAY_FORGET", "1");
    S.composite = json_truthy(S.config, "composite", true);
    S.wm_starts = g_array_new(FALSE, FALSE, sizeof(double));
    S.due = g_array_new(FALSE, FALSE, sizeof(Due));
    /* Wine's ExitWindowsEx records log off / shut down / restart here, so that
     * the shell's exit ends the session instead of restarting it. */
    S.request = path(S.state, "session-request", NULL);
    char *state_real = realpath(S.state, NULL);
    char *request_real = path(state_real ? state_real : S.state, "session-request", NULL);
    free(state_real);
    char *request_win = windows_path(request_real);
    S.env = env_set(S.env, "YESTERDESK_NT_SESSION_REQUEST", request_win);
    g_free(request_win);
    g_free(request_real);
    /* Without questions: nobody is left to answer one while the session ends. */
    S.shutdown_command = json_command(S.config, "shutdown_command",
                                      strv_new("systemctl", "--no-ask-password", "poweroff", NULL));
    S.reboot_command = json_command(S.config, "reboot_command",
                                    strv_new("systemctl", "--no-ask-password", "reboot", NULL));
    /* Screen savers, Power Options' monitor and standby timers, the lock
     * screen and the permission prompt (session/screen.c), in the XP and
     * ReactOS sessions on X; in the Windows 7 session on X the power plan's
     * timers, the lock screen and the permission prompt. Wine's
     * LockWorkStation asks for the lock in a file. Each shell has its own
     * lock screen: XP's greeter/xp-lock.c, Windows 7's and ReactOS's
     * greeter/shell-lock.c. */
    S.win7 = S.shell->name && !strcmp(S.shell->name, "win7");
    S.win2k = S.shell->name && !strcmp(S.shell->name, "win2k");
    /* The proxy snaps windows to half of the screen (Win+arrows, dragging to an
     * edge), as only Windows 7 does; "window_snap": false turns it off. */
    if (S.win7 && json_truthy(S.config, "window_snap", true))
        S.env = env_set(S.env, "YESTERDESK_NT_WINDOW_SNAP", "1");
    S.guarded = true;
    S.screen_saver = json_truthy(S.config, "screen_saver", true);
    S.lock_screen = json_truthy(S.config, "lock_screen", true) && is_file(LOCK_PAM);
    S.lock_on_suspend = json_truthy(S.config, "lock_on_suspend", true);
    /* A password prompt when Linux wants an administrator's (session/polkit-agent.c). */
    S.permission_prompt = json_truthy(S.config, "permission_prompt", true);
    bool valid;
    double dpms = json_number(S.config, "dpms", 0, &valid);
    Json *dpms_value = json_get(S.config, "dpms");
    if ((dpms_value && dpms_value->type != J_NUMBER && dpms_value->type != J_BOOL) || dpms < 0 || dpms != floor(dpms))
        fatal("Invalid dpms: the seconds until the monitor goes off, 0 for never");
    S.dpms = (int)dpms;
    if (S.lock_screen) {
        char *request = path(S.ipc, "lock-request", NULL);
        char *request_windows = windows_path(request);
        S.env = env_set(S.env, "YESTERDESK_NT_LOCK_REQUEST", request_windows);
        g_free(request_windows);
        g_free(request);
    }
    S.processes = g_ptr_array_new();
    /* XP's Welcome screen covers the shell's start and the session's end (greeter/xp-splash.c). */
    S.welcome_screen = json_truthy(S.config, "welcome_screen", true) ? S.shell->welcome : NULL;
    S.wine_envs = g_ptr_array_new();
    g_ptr_array_add(S.wine_envs, S.env);
    S.readiness_timeout = json_number(S.config, "readiness_timeout", 30, &valid);
    if (!valid)
        fatal("Invalid readiness_timeout");
    S.failures = (int)json_number(S.config, "failures", 3, &valid);
    if (!valid || S.failures < 1 || S.readiness_timeout <= 0)
        fatal("Invalid recovery limits");
    S.x = xcb_connect(NULL, &S.screen_number);
    if (xcb_connection_has_error(S.x))
        fatal("cannot open the display %s", g_getenv("DISPLAY") ? g_getenv("DISPLAY") : "");
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(S.x));
    for (int i = 0; i < S.screen_number; i++)
        xcb_screen_next(&it);
    S.root_window = it.data->root;
    dpi_set_resources(S.x, S.root_window, S.dpi, S.smoothing == SMOOTHING_CLEARTYPE,
                      S.linux_font && strcmp(S.linux_font, "MS UI Gothic") ? "Lucida Console" : NULL);
    /* GTK would take a cursor theme of the user's settings.ini over XCURSOR_THEME. */
    if (S.cursor_theme || S.gtk_font) {
        const char *size_text = g_environ_getenv(S.env, "XCURSOR_SIZE");
        bool digits = S.cursor_theme && size_text && *size_text;
        for (const char *p = size_text; digits && *p; p++)
            digits = g_ascii_isdigit(*p);
        S.xsettings = xsettings_serve(S.x, S.screen_number, S.cursor_theme, digits ? atoi(size_text) : -1, S.gtk_font);
    }
    linux_look();
    S.class_atom = atom("_YESTERDESK_NT_CLASS");
    /* The supervisor sleeps until a top-level window changes, a child exits
     * or a signal comes; signal handlers write to this pipe. */
    event_mask(S.root_window, XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY);
    xcb_flush(S.x);
    if (pipe2(S.wakeup, O_NONBLOCK | O_CLOEXEC))
        fatal("pipe: %s", strerror(errno));
    S.tray_window = XCB_NONE;
    if (S.linux_font) {
        char *fonts = font_config();
        S.env = env_set(S.env, "FONTCONFIG_FILE", fonts);
        g_free(fonts);
    }
    S.env = session_variables(S.env);
    S.wine_envs->pdata[0] = S.env;
    status("starting");
}

int main(int argc, char **argv)
{
    char *volatile config_path = NULL;
    const char *value = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--config") && i + 1 < argc)
            config_path = g_strdup(argv[++i]);
        else if (!strcmp(argv[i], "--value") && i + 1 < argc)
            value = argv[++i];
        else if (g_str_has_prefix(argv[i], "--config="))
            config_path = g_strdup(argv[i] + 9);
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            printf("usage: supervisor [--config CONFIG] [--value KEY]\n\nSession supervisor with shell readiness "
                   "checks and bounded recovery.\nWith --value, print KEY of CONFIG (a string, or true for a true\n"
                   "value) and end.\n");
            return 0;
        } else {
            fprintf(stderr, "usage: supervisor [--config CONFIG]\nsupervisor: unrecognized argument %s\n", argv[i]);
            return 2;
        }
    }
    if (!config_path)
        config_path = path(g_get_home_dir(), ".config/yesterdesk-nt/session.json", NULL);
    if (value) {
        Json *config = json_read_file(config_path, NULL);
        Json *v = config && config->type == J_OBJECT ? json_get(config, value) : NULL;
        if (v && v->type == J_STRING)
            printf("%s\n", v->string);
        else if (json_truthy(config, value, false))
            printf("true\n");
        else
            return 1;
        return 0;
    }
    /* What it writes into a broken pipe (a closed log screen's stdin) only fails. */
    signal(SIGPIPE, SIG_IGN);
    S.config_path = config_path;
    S.stop = "74";
    if (setjmp(S.fatal)) { /* before the session was set up */
        stop_screen(S.stop, S.reason, NULL, false);
        return 1;
    }
    setup(config_path);
    struct sigaction action = { 0 };
    action.sa_handler = on_signal;
    sigemptyset(&action.sa_mask);
    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGHUP, &action, NULL);
    volatile int result = 0;
    S.stop = "C000021A";
    if (setjmp(S.fatal)) {
        result = 1;
        if (!S.stopping)
            stop_screen(S.stop, S.reason, S.state, false);
    } else
        run();
    if (setjmp(S.fatal))
        return 1;
    close_session();
    return result;
}
