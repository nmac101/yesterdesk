/* "Mount" on images of CDs and floppies and "Open" on .desktop files for the ReactOS, Windows 7 and Windows 2000 shells.
 *
 *   shell-verbs PREFIX [--wine WINE] [--remove]
 *
 * The XP shell has them from w4w extras, with C:\xp\bin's helpers. The other
 * shells' prefixes have no C:\xp\bin; session/linux-apps.c puts
 * linux-launch.exe into C:\xp\linux-apps for every shell. This puts iso-mount
 * (session/iso-mount.c) and the disc image's icon beside it and registers the
 * same commands as static verbs, which any shell's context menu shows:
 *
 * - "Mount" on .iso, .cue, .nrg, .img, .ima, .flp and .vfd files: linux-launch.exe --mount-iso, which runs iso-mount
 *   beside it. Wine's mountmgr.sys (patches mountmgr-udisks2-signals-only, mountmgr-drive-change-notifications,
 *   mountmgr-eject-disc-images) makes the mounted image a CD drive, whatever the shell.
 * - "Open" on .desktop files: linux-launch.exe --desktop, which starts what the
 *   file names (session/linux-apps.c --open).
 *
 * And the hook through which the Run dialog starts Linux commands
 * (xp-explorer/helpers/linuxrun.c), in the registry view of the shell's explorer:
 * the 64-bit one for Windows 7's, the 32-bit one for the others.
 *
 * The session (session/supervisor.c) runs it once the shell is up. VERSION in
 * C:\xp\linux-apps\shell-verbs.json says what was registered; nothing is done
 * while it is current; `w4w shared` removes the file when the shell changes.
 * A class that a program gave such files stays theirs.
 * The files come from .local/bridge ($YESTERDESK_NT_BRIDGE for tests).
 *
 * bridge-wm/build.sh builds it into .local/bridge/shell-verbs. */
#define _GNU_SOURCE
#include "w4w.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define VERSION 9
#define STATE "drive_c/xp/linux-apps"
#define WINDOWS_STATE "C:\\xp\\linux-apps"
#define ISO_CLASS "YesterdeskNt.DiscImage"
#define DESKTOP_CLASS "YesterdeskNt.DesktopEntry"
#define LINUX_TERMINAL "{8524E83F-A4B4-4B25-8120-520029CC6172}"
#define LINUX_RUN "{3BD1F6A4-52C7-4E0B-8D5E-961A7C40E2B8}"
#define EXPLORER "HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\"
#define APPROVED "HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion\\Shell Extensions\\Approved"

static const char *const MARKERS[] = { "reactos-shell.json", "win7-shell.json", "win2k-shell.json" };
/* What goes into a drive, as on Windows 98 (yesterdesk-shared/disc/disc_image.h). */
static const char *const DISC_TYPES[] = { ".iso", ".cue", ".nrg", ".img", ".ima", ".flp", ".vfd" };
/* From the bridge: the helpers of "Mount" and the icon of disc images. */
static const char *const FILES[] = { "iso-mount", "disc-data", "iso-disc.ico" };
/* The Run dialog's hook, for the 32-bit shells and for Windows 7's. */
static const char *const RUN_FILES[] = { "linuxrun.dll", "linuxrun64.dll" };
/* What earlier versions put there, and the keys of their item "Open in Linux Terminal". */
static const char *const OLD_FILES[] = { "iso_mount.py", "linuxcols.dll" };
static const char *const OLD_KEYS[] = {
    "Directory\\Background\\shell\\LinuxTerminal",
    "Directory\\shellex\\ContextMenuHandlers\\LinuxTerminal",
    "Drive\\shellex\\ContextMenuHandlers\\LinuxTerminal",
    "Directory\\Background\\shellex\\ContextMenuHandlers\\LinuxTerminal",
    "CLSID\\" LINUX_TERMINAL,
};

/* The verbs are yesterdesk-nt's own words, in the shell's language (its marker's
 * "lang"); English for a language without them. */
typedef struct {
    const char *lang, *image, *mount, *application;
} Words;

static const Words WORDS[] = {
    { "en", "Disc Image File", "&Mount", "Linux Application" },
    { "ja", "ディスク イメージ ファイル", "マウント(&M)", "Linux アプリケーション" },
};

static char *reg_string(const char *value)
{
    GString *out = g_string_new("\"");
    for (const char *p = value; *p; p++) {
        if (*p == '\\' || *p == '"')
            g_string_append_c(out, '\\');
        g_string_append_c(out, *p);
    }
    g_string_append_c(out, '"');
    return g_string_free(out, FALSE);
}

/* TEXT and a Windows line end. */
static void line(GString *out, const char *text)
{
    g_string_append(out, text);
    g_string_append(out, "\r\n");
}

/* NAME=VALUE, VALUE as a .reg string. */
static void value_line(GString *out, const char *name, const char *value)
{
    char *quoted = reg_string(value);
    g_string_append_printf(out, "%s=%s\r\n", name, quoted);
    g_free(quoted);
}

/* The shell's language, from its marker. */
static char *language(const char *prefix)
{
    for (size_t i = 0; i < G_N_ELEMENTS(MARKERS); i++) {
        char *path = g_build_filename(prefix, MARKERS[i], NULL);
        Json *marker = json_read_file(path, NULL);
        g_free(path);
        if (!marker)
            continue;
        if (marker->type != J_OBJECT) {
            json_free(marker);
            continue;
        }
        char *lang = g_strdup(json_str(marker, "lang", "en"));
        json_free(marker);
        return lang;
    }
    return g_strdup("en");
}

static bool win7_shell(const char *prefix)
{
    char *path = g_build_filename(prefix, "win7-shell.json", NULL);
    bool found = is_file(path);
    g_free(path);
    return found;
}

static const Words *words_for(const char *lang)
{
    for (size_t i = 0; i < G_N_ELEMENTS(WORDS); i++)
        if (!strcmp(WORDS[i].lang, lang))
            return &WORDS[i];
    return &WORDS[0];
}

/* The .reg lines that take the earlier versions' terminal item away. */
static void terminal_removal(GString *out)
{
    for (size_t i = 0; i < G_N_ELEMENTS(OLD_KEYS); i++)
        g_string_append_printf(out, "[-HKEY_CLASSES_ROOT\\%s]\r\n", OLD_KEYS[i]);
    line(out, "");
    line(out, "[" APPROVED "]");
    line(out, "\"" LINUX_TERMINAL "\"=-");
    line(out, "");
}

/* The .reg text of the verbs. */
static char *registry(const bool *disc_class_free, bool desktop_class_free, const char *lang)
{
    const char *launcher = WINDOWS_STATE "\\linux-launch.exe";
    const Words *words = words_for(lang);
    GString *out = g_string_new(NULL);
    line(out, "Windows Registry Editor Version 5.00");
    line(out, "");
    terminal_removal(out);
    const char *iso = "HKEY_CLASSES_ROOT\\" ISO_CLASS;
    g_string_append_printf(out, "[%s]\r\n", iso);
    value_line(out, "@", words->image);
    line(out, "");
    g_string_append_printf(out, "[%s\\DefaultIcon]\r\n", iso);
    value_line(out, "@", WINDOWS_STATE "\\iso-disc.ico");
    line(out, "");
    g_string_append_printf(out, "[%s\\shell]\r\n", iso);
    line(out, "@=\"mount\"");
    line(out, "");
    g_string_append_printf(out, "[%s\\shell\\mount]\r\n", iso);
    value_line(out, "@", words->mount);
    line(out, "");
    g_string_append_printf(out, "[%s\\shell\\mount\\command]\r\n", iso);
    char *command = g_strdup_printf("\"%s\" --mount-iso \"%%1\"", launcher);
    value_line(out, "@", command);
    g_free(command);
    line(out, "");
    for (size_t i = 0; i < G_N_ELEMENTS(DISC_TYPES); i++) {
        if (!disc_class_free[i])
            continue;
        g_string_append_printf(out, "[HKEY_CLASSES_ROOT\\%s]\r\n", DISC_TYPES[i]);
        value_line(out, "@", ISO_CLASS);
        line(out, "");
    }
    /* .desktop files: linux-launch.exe --desktop, through linux-apps --open. */
    const char *desktop = "HKEY_CLASSES_ROOT\\" DESKTOP_CLASS;
    g_string_append_printf(out, "[%s]\r\n", desktop);
    value_line(out, "@", words->application);
    line(out, "");
    g_string_append_printf(out, "[%s\\DefaultIcon]\r\n", desktop);
    value_line(out, "@", "shell32.dll,2");
    line(out, "");
    g_string_append_printf(out, "[%s\\shell\\open\\command]\r\n", desktop);
    command = g_strdup_printf("\"%s\" --desktop \"%%1\"", launcher);
    value_line(out, "@", command);
    g_free(command);
    line(out, "");
    if (desktop_class_free) {
        line(out, "[HKEY_CLASSES_ROOT\\.desktop]");
        value_line(out, "@", DESKTOP_CLASS);
        line(out, "");
    }
    return g_string_free(out, FALSE);
}

/* The .reg text of the Run dialog's hook. Windows calls such hooks from Vista on
 * only with the policy EnableShellExecuteHooks. */
static char *run_registry(bool win7)
{
    GString *out = g_string_new(NULL);
    line(out, "Windows Registry Editor Version 5.00");
    line(out, "");
    line(out, "[HKEY_CLASSES_ROOT\\CLSID\\" LINUX_RUN "]");
    line(out, "@=\"Linux commands\"");
    line(out, "");
    line(out, "[HKEY_CLASSES_ROOT\\CLSID\\" LINUX_RUN "\\InprocServer32]");
    value_line(out, "@", win7 ? WINDOWS_STATE "\\linuxrun64.dll" : WINDOWS_STATE "\\linuxrun.dll");
    line(out, "\"ThreadingModel\"=\"Apartment\"");
    line(out, "");
    line(out, "[" EXPLORER "Explorer\\ShellExecuteHooks]");
    line(out, "\"" LINUX_RUN "\"=\"Linux commands\"");
    line(out, "");
    if (win7) {
        line(out, "[" EXPLORER "Policies\\Explorer]");
        line(out, "\"EnableShellExecuteHooks\"=dword:00000001");
        line(out, "");
    }
    return g_string_free(out, FALSE);
}

static char *removal(void)
{
    GString *out = g_string_new(NULL);
    line(out, "Windows Registry Editor Version 5.00");
    line(out, "");
    terminal_removal(out);
    line(out, "[-HKEY_CLASSES_ROOT\\" ISO_CLASS "]");
    line(out, "[-HKEY_CLASSES_ROOT\\" DESKTOP_CLASS "]");
    line(out, "[-HKEY_CLASSES_ROOT\\CLSID\\" LINUX_RUN "]");
    line(out, "");
    line(out, "[" EXPLORER "Explorer\\ShellExecuteHooks]");
    line(out, "\"" LINUX_RUN "\"=-");
    line(out, "");
    return g_string_free(out, FALSE);
}

/* Wine ---------------------------------------------------------------------- */

static char **wine_env(const char *prefix)
{
    char **env = g_get_environ();
    env = g_environ_setenv(env, "WINEPREFIX", prefix, TRUE);
    env = g_environ_setenv(env, "WINEDEBUG", "-all", TRUE);
    env = g_environ_setenv(env, "WINEDLLOVERRIDES", "mscoree,mshtml=;winemenubuilder.exe=d", TRUE);
    return g_environ_unsetenv(env, "WINEARCH");
}

/* The class files with EXTENSION have now, "" for none. */
static char *class_of(const char *prefix, const char *wine, const char *extension)
{
    char **env = wine_env(prefix);
    char *key = g_strdup_printf("HKCR\\%s", extension);
    char *argv[] = { (char *)wine, "reg", "query", key, "/ve", NULL };
    char *out = NULL, *result = g_strdup("");
    int status = 0;
    if (g_spawn_sync(NULL, argv, env, G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL, &out, NULL,
                     &status, NULL) &&
        g_spawn_check_wait_status(status, NULL)) {
        char *text = g_utf8_make_valid(out, -1);
        GRegex *value = g_regex_new("REG_(?:EXPAND_)?SZ[ \\t]+(.*)", 0, 0, NULL);
        GMatchInfo *match;
        if (g_regex_match(value, text, 0, &match)) {
            char *found = g_strstrip(g_match_info_fetch(match, 1));
            /* "(value not set)": a key without a default value. The text is in
             * the user's language, in parentheses in all. */
            if (!(g_str_has_prefix(found, "(") && g_str_has_suffix(found, ")"))) {
                g_free(result);
                result = g_strdup(found);
            }
            g_free(found);
        }
        g_match_info_free(match);
        g_regex_unref(value);
        g_free(text);
    }
    g_free(out);
    g_free(key);
    g_strfreev(env);
    return result;
}

typedef enum { BOTH_VIEWS, NATIVE_VIEW, VIEW_32 } View;

/* Import TEXT into both registry views: the 64-bit one (Windows 7's explorer)
 * and, where there is one, the 32-bit one (ReactOS's); or into one of them. */
static bool regedit(const char *prefix, const char *wine, const char *text, View view)
{
    glong length;
    gunichar2 *utf16 = g_utf8_to_utf16(text, -1, NULL, &length, NULL);
    char *path = NULL;
    int fd = g_file_open_tmp("shell-verbs-XXXXXX.reg", &path, NULL);
    bool ok = fd >= 0 && utf16;
    if (ok) {
        static const unsigned char bom[] = { 0xff, 0xfe };
        ok = write(fd, bom, 2) == 2 &&
             write(fd, utf16, length * sizeof(gunichar2)) == (ssize_t)(length * sizeof(gunichar2));
    }
    if (fd >= 0)
        close(fd);
    g_free(utf16);
    if (!ok) {
        fprintf(stderr, "shell-verbs: cannot write a temporary .reg file\n");
        if (path)
            unlink(path);
        g_free(path);
        return false;
    }
    char *windows = windows_path(path);
    char *wow = g_build_filename(prefix, "drive_c/windows/syswow64/regedit.exe", NULL);
    const char *programs[] = { "regedit", is_file(wow) ? "C:\\windows\\syswow64\\regedit.exe" : NULL };
    char **env = wine_env(prefix);
    /* Wine's own regedit.exe from Wine's folder, as w4w's setup: Windows' folder has Microsoft's. */
    char *command = g_find_program_in_path(wine), *real = command ? realpath(command, NULL) : NULL;
    char *bin = g_path_get_dirname(real ? real : "");
    char *own[] = { g_build_filename(bin, "../lib/wine/x86_64-windows/regedit.exe", NULL),
                    g_build_filename(bin, "../lib/wine/i386-windows/regedit.exe", NULL) };
    if (is_file(own[0]) && is_file(own[1])) {
        programs[0] = own[0];
        programs[1] = programs[1] ? own[1] : NULL;
        env = g_environ_setenv(env, "WINEDLLOVERRIDES", "mscoree,mshtml=;winemenubuilder.exe=d;regedit.exe=b", TRUE);
    }
    for (int i = 0; i < 2 && ok && programs[i]; i++) {
        if (i == 0 ? view == VIEW_32 && programs[1] : view == NATIVE_VIEW)
            continue;
        char *argv[] = { (char *)wine, (char *)programs[i], "/S", windows, NULL };
        int status = run_command(argv, env, NULL, true, -1);
        if (status) {
            fprintf(stderr, "shell-verbs: %s %s failed (%d)\n", wine, programs[i], status);
            ok = false;
        }
    }
    g_strfreev(env);
    unlink(path);
    free(real);
    g_free(command);
    g_free(bin);
    g_free(own[0]);
    g_free(own[1]);
    g_free(wow);
    g_free(windows);
    g_free(path);
    return ok;
}

/* Files --------------------------------------------------------------------- */

static char *bridge_dir(void)
{
    const char *dir = g_getenv("YESTERDESK_NT_BRIDGE");
    return dir && *dir ? g_strdup(dir) : g_build_filename(checkout_root(), ".local/bridge", NULL);
}

/* The names of the files that go beside linux-launch.exe. */
static GPtrArray *files(const char *prefix)
{
    GPtrArray *names = g_ptr_array_new();
    for (size_t i = 0; i < G_N_ELEMENTS(FILES); i++)
        g_ptr_array_add(names, (char *)FILES[i]);
    g_ptr_array_add(names, (char *)RUN_FILES[win7_shell(prefix)]);
    return names;
}

static bool same_contents(const char *a, const char *b)
{
    char *x = NULL, *y = NULL;
    gsize nx, ny;
    bool same = g_file_get_contents(a, &x, &nx, NULL) && g_file_get_contents(b, &y, &ny, NULL) && nx == ny &&
                !memcmp(x, y, nx);
    g_free(x);
    g_free(y);
    return same;
}

/* SOURCE to TARGET through TARGET's ".tmp" name, with SOURCE's mode. */
static bool copy_file(const char *source, const char *target)
{
    char *data;
    gsize length;
    GError *error = NULL;
    struct stat st;
    if (!g_file_get_contents(source, &data, &length, &error) || stat(source, &st)) {
        fprintf(stderr, "shell-verbs: %s\n", error ? error->message : g_strerror(errno));
        g_clear_error(&error);
        return false;
    }
    const char *dot = strrchr(target, '.'), *slash = strrchr(target, '/');
    char *temporary = dot && dot > slash ? g_strdup_printf("%.*s.tmp", (int)(dot - target), target)
                                         : g_strconcat(target, ".tmp", NULL);
    bool ok = g_file_set_contents_full(temporary, data, length, G_FILE_SET_CONTENTS_NONE, st.st_mode & 0777, &error) &&
              rename(temporary, target) == 0;
    if (!ok)
        fprintf(stderr, "shell-verbs: %s: %s\n", target, error ? error->message : g_strerror(errno));
    g_clear_error(&error);
    g_free(temporary);
    g_free(data);
    return ok;
}

static char *marker_text(const char *lang)
{
    GString *out = g_string_new(NULL);
    g_string_append_printf(out, "{\"version\": %d, \"lang\": ", VERSION);
    json_quote(out, lang);
    g_string_append(out, "}\n");
    return g_string_free(out, FALSE);
}

/* Whether the marker says what is there now. */
static bool current(const char *state, const char *lang, GPtrArray *names, const char *bridge)
{
    char *path = g_build_filename(state, "shell-verbs.json", NULL);
    Json *marker = json_read_file(path, NULL);
    g_free(path);
    Json *version = marker ? json_get(marker, "version") : NULL;
    bool ok = marker && marker->type == J_OBJECT && marker->keys->len == 2 && version &&
              version->type == J_NUMBER && version->number == VERSION && !g_strcmp0(json_str(marker, "lang", NULL), lang);
    json_free(marker);
    for (guint i = 0; ok && i < names->len; i++) {
        char *source = g_build_filename(bridge, names->pdata[i], NULL);
        char *target = g_build_filename(state, names->pdata[i], NULL);
        ok = is_file(target) && same_contents(source, target);
        g_free(source);
        g_free(target);
    }
    return ok;
}

/* Register the verbs; 1 when it did, 0 when they were current, -1 on failure. */
static int install(const char *prefix, const char *wine)
{
    char *state = g_build_filename(prefix, STATE, NULL), *bridge = bridge_dir(), *lang = language(prefix);
    GPtrArray *names = files(prefix);
    int result = 0;
    if (!current(state, lang, names, bridge)) {
        result = 1;
        g_mkdir_with_parents(state, 0777);
        for (guint i = 0; i < names->len && result > 0; i++) {
            char *source = g_build_filename(bridge, names->pdata[i], NULL);
            char *target = g_build_filename(state, names->pdata[i], NULL);
            if ((!is_file(target) || !same_contents(source, target)) && !copy_file(source, target))
                result = -1;
            g_free(source);
            g_free(target);
        }
        for (size_t i = 0; i < G_N_ELEMENTS(OLD_FILES); i++) {
            char *old = g_build_filename(state, OLD_FILES[i], NULL);
            unlink(old);
            g_free(old);
        }
        if (result > 0) {
            bool disc[G_N_ELEMENTS(DISC_TYPES)];
            for (size_t i = 0; i < G_N_ELEMENTS(DISC_TYPES); i++) {
                char *class = class_of(prefix, wine, DISC_TYPES[i]);
                disc[i] = !*class || !g_ascii_strcasecmp(class, ISO_CLASS);
                g_free(class);
            }
            char *desktop = class_of(prefix, wine, ".desktop");
            char *text = registry(disc,
                                  !*desktop || !g_ascii_strcasecmp(desktop, DESKTOP_CLASS), lang);
            char *run = run_registry(win7_shell(prefix));
            if (!regedit(prefix, wine, text, BOTH_VIEWS) ||
                !regedit(prefix, wine, run, win7_shell(prefix) ? NATIVE_VIEW : VIEW_32))
                result = -1;
            g_free(run);
            g_free(text);
            g_free(desktop);
        }
        if (result > 0) {
            char *marker = g_build_filename(state, "shell-verbs.json", NULL);
            char *temporary = g_build_filename(state, "shell-verbs.tmp", NULL);
            char *text = marker_text(lang);
            if (!write_atomic(marker, text, temporary))
                result = -1;
            g_free(text);
            g_free(temporary);
            g_free(marker);
        }
    }
    g_ptr_array_free(names, TRUE);
    g_free(lang);
    g_free(bridge);
    g_free(state);
    return result;
}

static bool remove_verbs(const char *prefix, const char *wine)
{
    char *text = removal();
    bool ok = regedit(prefix, wine, text, BOTH_VIEWS);
    g_free(text);
    if (!ok)
        return false;
    char *state = g_build_filename(prefix, STATE, NULL);
    GPtrArray *names = g_ptr_array_new();
    g_ptr_array_add(names, "shell-verbs.json");
    for (size_t i = 0; i < G_N_ELEMENTS(FILES); i++)
        g_ptr_array_add(names, (char *)FILES[i]);
    for (size_t i = 0; i < G_N_ELEMENTS(RUN_FILES); i++)
        g_ptr_array_add(names, (char *)RUN_FILES[i]);
    for (size_t i = 0; i < G_N_ELEMENTS(OLD_FILES); i++)
        g_ptr_array_add(names, (char *)OLD_FILES[i]);
    for (guint i = 0; i < names->len; i++) {
        char *path = g_build_filename(state, names->pdata[i], NULL);
        unlink(path);
        g_free(path);
    }
    g_ptr_array_free(names, TRUE);
    g_free(state);
    return true;
}

static int usage(void)
{
    fputs("usage: shell-verbs PREFIX [--wine WINE] [--remove]\n", stderr);
    return 2;
}

int main(int argc, char **argv)
{
    const char *prefix_arg = NULL, *wine = g_getenv("WINE") ? g_getenv("WINE") : "wine";
    bool remove = false;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--remove"))
            remove = true;
        else if (!strcmp(argv[i], "--wine") && i + 1 < argc)
            wine = argv[++i];
        else if (g_str_has_prefix(argv[i], "--wine="))
            wine = argv[i] + 7;
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            fputs("usage: shell-verbs PREFIX [--wine WINE] [--remove]\n\n"
                  "\"Mount\" on disc images and \"Open\" on .desktop files for the ReactOS,\n"
                  "Windows 7 and Windows 2000 shells; --remove takes the verbs and files back.\n", stdout);
            return 0;
        } else if (argv[i][0] == '-' || prefix_arg)
            return usage();
        else
            prefix_arg = argv[i];
    }
    if (!prefix_arg)
        return usage();
    char *prefix = realpath(prefix_arg, NULL);
    if (!prefix) {
        fprintf(stderr, "shell-verbs: %s: %s\n", prefix_arg, g_strerror(errno));
        return 1;
    }
    bool marked = false;
    for (size_t i = 0; i < G_N_ELEMENTS(MARKERS); i++) {
        char *path = g_build_filename(prefix, MARKERS[i], NULL);
        marked |= is_file(path);
        g_free(path);
    }
    if (!marked) {
        fputs("Expected the prefix of the ReactOS, Windows 7 or Windows 2000 shell (the XP shell has these already)\n", stderr);
        return 1;
    }
    if (remove) {
        if (!remove_verbs(prefix, wine))
            return 1;
        puts("shell-verbs: removed");
        return 0;
    }
    int done = install(prefix, wine);
    if (done > 0)
        puts("shell-verbs: registered");
    fflush(stdout);
    return done < 0 ? 1 : 0;
}
