/* What Windows 7's own LogonUI.exe needs on the login screen
 * (yesterdesk-shared/login/LOGIN-SCREEN.md), two things in one library:
 *
 * - Run, for rundll32.exe, is in the place of winlogon.exe: it starts LogonUI.exe, asks it
 *   over RPC for a user name and password, tells it the answer of yesterdesk-dm (logonui.h),
 *   and starts Ease of Access.
 * - The AccountProvider functions are this computer's accounts, which LogonUI.exe shows.
 *   Wine's netapi32, advapi32 and samlib ask this library (the value AccountProvider of
 *   HKLM\Software\yesterdesk-nt). In a session linuxaccounts.dll is there instead.
 *
 * LogonUI.exe is the RPC server. What its procedures take and give was measured by calling
 * them: LOGIN-SCREEN.md has the list. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <lm.h>
#include <ntsecapi.h>
#include <ole2.h>
#include <rpc.h>
#include <rpcdcep.h>
#include <sddl.h>
#include <stdio.h>

#include "logonui.h"

#define STATUS_LOGON_FAILED 0xC000006D

/* ---- this computer's accounts -------------------------------------------- */

/* S-1-5-21-0-0-0-RID, as Wine's accounts have. 1000 is the one that runs this. */
#define FIRST_RID 1001

static const struct person *person_named(const WCHAR *name)
{
    const WCHAR *bare = wcsrchr(name, '\\');

    for (UINT i = 0; i < person_count; i++)
        if (!lstrcmpiW(people[i].name, bare ? bare + 1 : name)) return &people[i];
    return NULL;
}

static WCHAR *put_text(WCHAR **end, const WCHAR *value)
{
    WCHAR *copy = *end;

    *end += lstrlenW(lstrcpyW(copy, value)) + 1;
    return copy;
}

NET_API_STATUS WINAPI AccountProviderUserEnum(DWORD level, DWORD filter, BYTE **buffer, DWORD preferred,
                                              DWORD *entries, DWORD *total, DWORD *resume)
{
    SIZE_T size = 1;
    USER_INFO_0 *info;
    NET_API_STATUS status;
    WCHAR *end;

    (void)filter; (void)preferred;
    if (level) return ERROR_INVALID_LEVEL;
    for (UINT i = 0; i < person_count; i++) size += sizeof(*info) + (lstrlenW(people[i].name) + 1) * sizeof(WCHAR);
    if ((status = NetApiBufferAllocate(size, (void **)&info))) return status;
    end = (WCHAR *)(info + person_count);
    for (UINT i = 0; i < person_count; i++) info[i].usri0_name = put_text(&end, people[i].name);
    *buffer = (BYTE *)info;
    *entries = *total = person_count;
    if (resume) *resume = 0;
    return NERR_Success;
}

NET_API_STATUS WINAPI AccountProviderUserGetInfo(const WCHAR *name, DWORD level, BYTE **buffer)
{
    const struct person *p = person_named(name);
    USER_INFO_2 *info;
    NET_API_STATUS status;
    WCHAR *end;
    SIZE_T size;

    if (level != 2 && level != 10) return ERROR_INVALID_LEVEL;
    if (!p) return NERR_UserNotFound;
    size = sizeof(*info) + (lstrlenW(p->name) + lstrlenW(p->full) + 3) * sizeof(WCHAR);
    if ((status = NetApiBufferAllocate(size, (void **)&info))) return status;
    ZeroMemory(info, size);
    end = (WCHAR *)(info + 1);
    *buffer = (BYTE *)info;
    if (level == 10)
    {
        USER_INFO_10 *names = (USER_INFO_10 *)info;
        names->usri10_name = put_text(&end, p->name);
        names->usri10_full_name = put_text(&end, p->full);
        names->usri10_comment = names->usri10_usr_comment = end;
        return NERR_Success;
    }
    info->usri2_name = put_text(&end, p->name);
    info->usri2_full_name = put_text(&end, p->full);
    info->usri2_home_dir = info->usri2_comment = info->usri2_script_path = info->usri2_usr_comment = info->usri2_parms =
        info->usri2_workstations = info->usri2_logon_server = end;
    info->usri2_priv = USER_PRIV_USER;
    info->usri2_flags = UF_SCRIPT | UF_NORMAL_ACCOUNT | UF_DONT_EXPIRE_PASSWD;
    info->usri2_acct_expires = TIMEQ_FOREVER;
    info->usri2_max_storage = USER_MAXSTORAGE_UNLIMITED;
    return NERR_Success;
}

BOOL WINAPI AccountProviderLookupSid(PSID sid, WCHAR *name, DWORD *name_chars, WCHAR *domain, DWORD *domain_chars,
                                     SID_NAME_USE *use)
{
    SID_IDENTIFIER_AUTHORITY nt = {SECURITY_NT_AUTHORITY};
    PSID ours;
    BOOL local;
    DWORD rid;

    if (!AllocateAndInitializeSid(&nt, 5, 21, 0, 0, 0, 0, 0, 0, 0, &ours)) return FALSE;
    local = EqualPrefixSid(sid, ours);
    FreeSid(ours);
    if (!local) return FALSE;
    rid = *GetSidSubAuthority(sid, 4);
    if (rid < FIRST_RID || rid - FIRST_RID >= person_count) return FALSE;
    if (*name_chars <= (DWORD)lstrlenW(people[rid - FIRST_RID].name)) return FALSE;
    lstrcpyW(name, people[rid - FIRST_RID].name);
    *use = SidTypeUser;
    return GetComputerNameW(domain, domain_chars);
}

BOOL WINAPI AccountProviderLookupName(const WCHAR *name, PSID sid, DWORD *sid_bytes, WCHAR *domain,
                                      DWORD *domain_chars, SID_NAME_USE *use)
{
    const struct person *p = person_named(name);
    SID_IDENTIFIER_AUTHORITY nt = {SECURITY_NT_AUTHORITY};
    PSID ours;
    BOOL done;

    if (!p || !AllocateAndInitializeSid(&nt, 5, 21, 0, 0, 0, FIRST_RID + (DWORD)(p - people), 0, 0, 0, &ours)) return FALSE;
    done = CopySid(*sid_bytes, sid, ours);
    if (done) *sid_bytes = GetLengthSid(ours);
    FreeSid(ours);
    *use = SidTypeUser;
    return done && GetComputerNameW(domain, domain_chars);
}

/* LogonUI asks with a blank password, to log on a user without one at a click. */
DWORD WINAPI AccountProviderLogonUser(const WCHAR *name, const WCHAR *password)
{
    (void)name; (void)password;
    return ERROR_LOGON_FAILURE;
}

/* ---- LogonUI.exe --------------------------------------------------------- */

enum { SHOW_MESSAGE = 2, SHOW_STATUS = 5, TELL_RESULT = 11, ASK_LOGON = 12 };
#define ASK_WITHOUT_CANCEL 1
enum { ANSWER_SHUT_DOWN = 0x10, ANSWER_RESTART = 0x20, ANSWER_SLEEP = 0x40, ANSWER_HIBERNATE = 0x100 };

/* {24019106-a203-4642-b88d-82dae9158929} 1.0, in NDR */
static RPC_CLIENT_INTERFACE logonui = {sizeof(logonui),
    {{0x24019106, 0xa203, 0x4642, {0xb8, 0x8d, 0x82, 0xda, 0xe9, 0x15, 0x89, 0x29}}, {1, 0}},
    {{0x8a885d04, 0x1ceb, 0x11c9, {0x9f, 0xe8, 0x08, 0x00, 0x2b, 0x10, 0x48, 0x60}}, {2, 0}},
    NULL, 0, NULL, 0, NULL, 0};
static RPC_BINDING_HANDLE binding;
static HANDLE process;

/* A call's parameters in NDR, or its answer. What is past the end reads as zero. */
struct packet
{
    DWORD at, size;
    DECLSPEC_ALIGN(8) BYTE data[8192];
};

static void align(struct packet *p, DWORD size)
{
    p->at = (p->at + size - 1) & ~(size - 1);
}

static void put(struct packet *p, const void *data, DWORD size)
{
    if (p->at + size > sizeof(p->data)) return;
    memcpy(p->data + p->at, data, size);
    p->at += size;
}

static void put_number(struct packet *p, DWORD value)
{
    align(p, 4);
    put(p, &value, 4);
}

static void put_string(struct packet *p, const WCHAR *value)
{
    DWORD length = lstrlenW(value) + 1;

    put_number(p, length);
    put_number(p, 0);
    put_number(p, length);
    put(p, value, length * sizeof(WCHAR));
}

/* A pointer, which is not NULL. */
#define HERE 0x20000

static DWORD number(struct packet *p)
{
    DWORD value = 0;

    align(p, 4);
    if (p->at + 4 <= p->size) memcpy(&value, p->data + p->at, 4);
    p->at += 4;
    return value;
}

/* A string of the answer, in its place there; NULL if there is none. */
static const WCHAR *string(struct packet *p)
{
    DWORD length;
    const WCHAR *value;

    number(p);
    number(p);
    length = number(p);
    value = (const WCHAR *)(p->data + p->at);
    if (!length || p->at > p->size || length > (p->size - p->at) / sizeof(WCHAR) || value[length - 1]) return NULL;
    p->at += length * sizeof(WCHAR);
    return value;
}

/* Calls a procedure. The answer comes in the place of the parameters. */
static BOOL call(UINT procedure, struct packet *p)
{
    RPC_MESSAGE message = {0};

    put_number(p, 0);   /* Wine wants four bytes for a number of two at the end */
    message.Handle = binding;
    message.RpcInterfaceInformation = &logonui;
    message.ProcNum = procedure;
    message.BufferLength = p->at;
    message.DataRepresentation = NDR_LOCAL_DATA_REPRESENTATION;
    if (I_RpcGetBuffer(&message)) return FALSE;
    memcpy(message.Buffer, p->data, p->at);
    if (I_RpcSendReceive(&message)) return FALSE;
    p->at = 0;
    p->size = min(message.BufferLength, sizeof(p->data));
    memcpy(p->data, message.Buffer, p->size);
    SecureZeroMemory(message.Buffer, message.BufferLength);   /* a password may be in it */
    I_RpcFreeBuffer(&message);
    return TRUE;
}

/* A line with the wait animation, from the strings of a program of Windows 7. */
static void show_status(const WCHAR *strings, UINT id)
{
    HMODULE module = LoadLibraryExW(strings, NULL, LOAD_LIBRARY_AS_DATAFILE);
    struct packet p = {0};
    WCHAR line[256] = L"";

    if (module) LoadStringW(module, id, line, ARRAYSIZE(line));
    put_string(&p, line);
    align(&p, 2);
    put(&p, &(WORD){0}, 2);
    call(SHOW_STATUS, &p);
}

static void show_error(const WCHAR *text)
{
    struct packet p = {0};

    put_number(&p, 0);   /* no title */
    put_string(&p, text);
    put_number(&p, MB_OK | MB_ICONERROR);
    call(SHOW_MESSAGE, &p);   /* until OK */
}

/* A string of the credentials, which has its place in them for an address. */
static WCHAR *credential(const BYTE *credentials, DWORD size, UNICODE_STRING string)
{
    ULONG_PTR place = (ULONG_PTR)string.Buffer;
    WCHAR *copy = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, string.Length + sizeof(WCHAR));

    if (copy && place <= size && string.Length <= size - place) memcpy(copy, credentials + place, string.Length);
    return copy;
}

static void forget(WCHAR *text)
{
    if (!text) return;
    SecureZeroMemory(text, lstrlenW(text) * sizeof(WCHAR));
    HeapFree(GetProcessHeap(), 0, text);
}

/* Somebody has typed a password. Ends this program when it was right. */
static void try_logon(const BYTE *credentials, DWORD size, DWORD tile)
{
    KERB_INTERACTIVE_LOGON logon;
    WCHAR *user, *password, reason[1024] = L"";
    struct packet p = {0};
    const WCHAR *said;
    BOOL in;

    if (size < sizeof(logon)) return;
    memcpy(&logon, credentials, sizeof(logon));
    user = credential(credentials, size, logon.UserName);
    password = credential(credentials, size, logon.Password);
    in = user && password && log_on(user, password, reason);
    forget(user);
    forget(password);
    if (in)
    {
        show_status(L"winlogon.exe.mui", 1002);   /* Welcome */
        Sleep(700);   /* leaving takes the screen away at once; this lets the line be seen */
        leave(0);
    }
    if (*reason)
    {
        show_error(reason);
        return;
    }
    /* LogonUI says it in the language of Windows. */
    put_number(&p, tile ? HERE : 0);
    if (tile) put_number(&p, tile);
    put(&p, &(WORD){0}, 2);   /* to log on */
    put_number(&p, STATUS_LOGON_FAILED);
    put_number(&p, 0);
    put_string(&p, L"");
    if (!call(TELL_RESULT, &p)) return;
    if (number(&p)) number(&p);   /* the tile */
    if (number(&p) && (said = string(&p))) show_error(said);
}

static DWORD WINAPI be_winlogon(void *unused)
{
    DWORD tile = 0;   /* that LogonUI gave with the last answer, to begin with the next time */

    (void)unused;
    for (;;)
    {
        struct packet p = {0};
        DWORD size, credentials, answer = 0;

        put_number(&p, tile ? HERE : 0);
        if (tile) put_number(&p, tile);
        put(&p, &(WORD){0}, 2);   /* to log on */
        put_number(&p, ASK_WITHOUT_CANCEL);
        put_number(&p, 0);
        put_number(&p, HERE);
        put_number(&p, 0);
        if (!call(ASK_LOGON, &p)) leave(1);
        tile = number(&p) ? number(&p) : 0;
        number(&p);
        number(&p);   /* the package that checks it */
        size = number(&p);
        if (number(&p))
        {
            number(&p);
            credentials = p.at;
            if (size <= p.size && credentials <= p.size - size)
            {
                try_logon(p.data + credentials, size, tile);
                SecureZeroMemory(&p, sizeof(p));
                continue;
            }
            leave(1);
        }
        if (number(&p)) answer = number(&p);
        switch (answer)
        {
        case ANSWER_SHUT_DOWN:
        case ANSWER_RESTART:
            show_status(L"wininit.exe.mui", 1002);   /* Shutting down... */
            Sleep(700);   /* as above */
            leave(answer == ANSWER_SHUT_DOWN ? 10 : 11);
        case ANSWER_SLEEP: tell("suspend", 7); break;
        case ANSWER_HIBERNATE: tell("hibernate", 9); break;
        default: leave(1);
        }
    }
}

/* Utilman.exe shows the window of the logon screen when it is in a job, as winlogon.exe
 * starts it, and is not a user's (INTERACTIVE). LogonUI.exe presses Windows+U for it. */
static void ease_of_access(void)
{
    static HANDLE shown;
    STARTUPINFOW startup = {.cb = sizeof(startup)};
    PROCESS_INFORMATION started;
    BYTE interactive[SECURITY_MAX_SID_SIZE];
    DWORD size = sizeof(interactive);
    SID_AND_ATTRIBUTES without = {interactive, 0};
    HANDLE token, restricted, job;
    WCHAR command[] = L"utilman.exe";

    if (shown && WaitForSingleObject(shown, 0) == WAIT_TIMEOUT) return;
    if (shown) CloseHandle(shown);
    shown = NULL;
    if (!CreateWellKnownSid(WinInteractiveSid, NULL, interactive, &size) ||
        !OpenProcessToken(GetCurrentProcess(), TOKEN_ALL_ACCESS, &token)) return;
    if (CreateRestrictedToken(token, 0, 1, &without, 0, NULL, 0, NULL, &restricted))
    {
        if (CreateProcessAsUserW(restricted, NULL, command, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, NULL, &startup, &started))
        {
            if ((job = CreateJobObjectW(NULL, NULL))) AssignProcessToJobObject(job, started.hProcess);
            ResumeThread(started.hThread);
            CloseHandle(started.hThread);
            shown = started.hProcess;
        }
        CloseHandle(restricted);
    }
    CloseHandle(token);
}

/* Windows keeps the pictures with the accounts, and its shell32.dll makes them of any file. */
static void set_pictures(void)
{
    HMODULE shell32 = LoadLibraryW(L"shell32.dll");
    HRESULT (WINAPI *set_user_picture)(LPCWSTR, DWORD, LPCWSTR) = shell32 ? (void *)GetProcAddress(shell32, MAKEINTRESOURCEA(262)) : NULL;

    /* They are under the account's number, which may have been another user's the last time. */
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, L"Software\\yesterdesk-nt\\SAM");
    for (UINT i = 0; set_user_picture && i < person_count; i++)
        if (*people[i].picture) set_user_picture(people[i].name, 0, people[i].picture);
}

/* LogonUI.exe takes the process that may call it, and has its place under a name with that number. */
static BOOL start_logonui(void)
{
    STARTUPINFOW startup = {.cb = sizeof(startup)};
    PROCESS_INFORMATION started;
    WCHAR command[80], name[40], *text;
    UUID object;

    swprintf(command, ARRAYSIZE(command), L"LogonUI.exe /testclientprocessid:%lx /flags:0x0", GetCurrentProcessId());
    swprintf(name, ARRAYSIZE(name), L"3BDB59A0-D736-4D44-9074-C1EE%08lX", GetCurrentProcessId());
    if (UuidFromStringW(name, &object) || RpcStringBindingComposeW(NULL, (WCHAR *)L"ncalrpc", NULL, NULL, NULL, &text) ||
        RpcBindingFromStringBindingW(text, &binding) || RpcBindingSetObject(binding, &object) ||
        !CreateProcessW(NULL, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &started)) return FALSE;
    process = started.hProcess;
    for (UINT i = 0; i < 600; i++)
    {
        if (!RpcEpResolveBinding(binding, &logonui)) return TRUE;
        if (WaitForSingleObject(process, 50) != WAIT_TIMEOUT) break;
    }
    return FALSE;
}

void CALLBACK Run(HWND window, HINSTANCE instance, LPSTR arguments, int show)
{
    (void)window; (void)instance; (void)arguments; (void)show;
    CoInitialize(NULL);
    set_pictures();
    RegisterHotKey(NULL, 1, MOD_WIN, 'U');
    if (!start_logonui()) leave(1);
    CloseHandle(CreateThread(NULL, 0, be_winlogon, NULL, 0, NULL));
    while (MsgWaitForMultipleObjects(1, &process, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0)
    {
        MSG message;
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_HOTKEY) ease_of_access();
            else DispatchMessageW(&message);
        }
    }
    leave(1);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, void *reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(instance);
        read_people();
    }
    return TRUE;
}
