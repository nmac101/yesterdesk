/* Two calls that Internet Explorer needs (Wine patches shell32-assoc-getkey and shlwapi-inverse-cmap).
 *
 * ieframe.dll opens an Internet shortcut with the class key that AssocQueryKey
 * gives it, and mshtml.dll draws on screens of 256 colours with the table of
 * SHGetInverseCMAP. Prints PASS or FAIL per check; exit code 0 when all pass.
 *
 *   x86_64-w64-mingw32-gcc ie-calls.c -o ie-calls.exe -lshlwapi
 */
#include <windows.h>
#include <shlwapi.h>
#include <stdio.h>

static int failures;

static void check(BOOL ok, const char *what)
{
    if (!ok) failures++;
    printf("%s: %s\n", ok ? "PASS" : "FAIL", what);
}

int main(void)
{
    static const ASSOCKEY keys[] = {ASSOCKEY_SHELLEXECCLASS, ASSOCKEY_CLASS};
    HRESULT (WINAPI *inverse_cmap)(void *, DWORD) =
        (void *)GetProcAddress(LoadLibraryW(L"shlwapi.dll"), "SHGetInverseCMAP");
    static BYTE copy[32768], *table;
    HKEY key, command;
    unsigned int i;

    for (i = 0; i < ARRAYSIZE(keys); i++)
    {
        key = NULL;
        check(AssocQueryKeyW(0, keys[i], L"txtfile", NULL, &key) == S_OK && key, "the class has a key");
        check(!RegOpenKeyExW(key, L"shell\\open\\command", 0, KEY_READ, &command), "it is the class's own key");
    }
    key = (HKEY)1;
    check(FAILED(AssocQueryKeyW(0, ASSOCKEY_CLASS, L".no-such-type", NULL, &key)) && !key, "an unknown type has none");

    check(inverse_cmap(&table, sizeof(table)) == S_OK && table, "the size of a pointer gives the table itself");
    check(inverse_cmap(copy, sizeof(copy)) == S_OK && table && !memcmp(copy, table, sizeof(copy)), "its own size a copy");
    check(copy[0] == 0 && copy[32767] == 255, "black is the first colour and white the last");
    printf("%d failure(s)\n", failures);
    return failures != 0;
}
