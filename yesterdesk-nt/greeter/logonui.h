/* What our counterparts of Microsoft's LogonUI.exe share on the login screen: shgina.c for
 * Windows XP's and logon7.c for Windows 7's (yesterdesk-shared/login/LOGIN-SCREEN.md).
 *
 * YESTERDESK_LOGON has a line per user: the name, a tab, the full name, a tab, the picture
 * (or nothing). The socket of yesterdesk-dm is the standard input and output, with packets
 * of fields with a zero between them (greeter/ldm.c). */
#ifndef YESTERDESK_NT_LOGONUI_H
#define YESTERDESK_NT_LOGONUI_H
#include <windows.h>

struct person
{
    WCHAR *name, *full, *picture;
};
static struct person people[256];
static UINT person_count;

static void read_people(void)
{
    static WCHAR lines[32768];
    WCHAR *at = lines;

    if (!GetEnvironmentVariableW(L"YESTERDESK_LOGON", lines, ARRAYSIZE(lines))) return;
    while (*at && person_count < ARRAYSIZE(people))
    {
        struct person *p = &people[person_count++];
        WCHAR *end = wcschr(at, '\n');

        if (end) *end = 0;
        p->name = at;
        p->full = p->picture = (WCHAR *)L"";
        if ((at = wcschr(at, '\t')))
        {
            *at++ = 0;
            p->full = at;
            if ((at = wcschr(at, '\t')))
            {
                *at++ = 0;
                p->picture = at;
            }
        }
        if (!*p->full) p->full = p->name;
        if (!end) break;
        at = end + 1;
    }
}

static BOOL tell(const char *packet, DWORD length)
{
    return WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), packet, length, &length, NULL);
}

static DECLSPEC_NORETURN void leave(UINT code)
{
    tell("end", 3);   /* other processes of Wine may still have the socket */
    ExitProcess(code);
}

/* Asks for the session of USER. It starts when this program has ended. REASON gets
 * what the user must be told: nothing when the password is wrong, which LogonUI says itself. */
static BOOL log_on(const WCHAR *user, const WCHAR *password, WCHAR reason[1024])
{
    char packet[2048] = "login", reply[1024] = {0};
    DWORD length = 6, size;
    int a, b;
    BOOL in = FALSE;

    *reason = 0;
    a = WideCharToMultiByte(CP_UTF8, 0, user, -1, packet + length, 512, NULL, NULL);
    b = a ? WideCharToMultiByte(CP_UTF8, 0, password, -1, packet + length + a, 1024, NULL, NULL) : 0;
    if (a && b && tell(packet, length + a + b - 1) &&
        ReadFile(GetStdHandle(STD_INPUT_HANDLE), reply, sizeof(reply) - 2, &size, NULL) && size)
    {
        in = !strcmp(reply, "done");
        if (!in) MultiByteToWideChar(CP_UTF8, 0, reply + strlen(reply) + 1, -1, reason, 1024);
    }
    SecureZeroMemory(packet, sizeof(packet));
    return in;
}

#endif
