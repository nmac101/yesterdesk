/* RichEdit's measures: text, indents and tabs in whole pixels, and where
 * lines break with and without a target device (EM_SETTARGETDEVICE).
 *
 *   i686-w64-mingw32-gcc -municode richedit-target.c -o richedit-target.exe -lgdi32 -lwinspool
 *
 * richedit-target.exe [OUTPUT]: prints PASS or FAIL for each check. The rules
 * were measured on Windows 7 SP1 (msftedit.dll, 96 DPI, with the 600 dpi XPS
 * printer); the widths come from GDI, so any font will do. */
#include <windows.h>
#include <richedit.h>
#include <winspool.h>
#include <stdio.h>

static const WCHAR text[] = L"The quick brown fox jumps over the lazy dog";
static FILE *report;
static HWND edit;
static HDC screen;
static int failures;

static void check(int got, int expected, const char *what, int a, int b)
{
    if (got != expected) failures++;
    fprintf(report, "%s: %s %d %d: %d", got == expected ? "PASS" : "FAIL", what, a, b, got);
    if (got != expected) fprintf(report, ", expected %d", expected);
    fprintf(report, "\n");
}

/* Twips in pixels: the zoomed resolution is rounded first */
static int pixels(int twips, int dpi, int zoom)
{
    return MulDiv(twips, MulDiv(dpi, zoom, 100), 1440);
}

static int width(HDC hdc, int height, int count)
{
    HFONT font = CreateFontW(-height, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Arial");
    HGDIOBJ old = SelectObject(hdc, font);
    SIZE size;

    GetTextExtentPoint32W(hdc, text, count, &size);
    DeleteObject(SelectObject(hdc, old));
    return size.cx;
}

static int left(int index)
{
    POINTL point;
    SendMessageW(edit, EM_POSFROMCHAR, (WPARAM)&point, index);
    return point.x;
}

static void load(const WCHAR *string, int size, int zoom)
{
    CHARFORMATW format = {.cbSize = sizeof(format), .dwMask = CFM_FACE | CFM_SIZE | CFM_BOLD, .yHeight = size};

    if (edit) DestroyWindow(edit);
    edit = CreateWindowW(L"RICHEDIT50W", L"", WS_POPUP | WS_VISIBLE | ES_MULTILINE,
                         0, 0, 700, 300, NULL, NULL, NULL, NULL);
    lstrcpyW(format.szFaceName, L"Arial");
    SendMessageW(edit, WM_SETTEXT, 0, (LPARAM)string);
    SendMessageW(edit, EM_SETCHARFORMAT, SCF_ALL, (LPARAM)&format);
    SendMessageW(edit, EM_SETZOOM, zoom, 100);
}

static void indent(int start, int offset, int numbering, int tab)
{
    PARAFORMAT2 format = {.cbSize = sizeof(format)};

    format.dwMask = PFM_STARTINDENT | PFM_OFFSET | PFM_NUMBERING | PFM_TABSTOPS;
    format.dxStartIndent = start;
    format.dxOffset = offset;
    format.wNumbering = numbering;
    format.cTabCount = 1;
    format.rgxTabs[0] = tab;
    SendMessageW(edit, EM_SETSEL, 0, -1);
    SendMessageW(edit, EM_SETPARAFORMAT, 0, (LPARAM)&format);
}

static int first_line(HDC target, int twips)
{
    SendMessageW(edit, EM_SETTARGETDEVICE, (WPARAM)target, twips);
    return SendMessageW(edit, EM_GETLINECOUNT, 0, 0) > 1 ? SendMessageW(edit, EM_LINEINDEX, 1, 0) : lstrlenW(text);
}

/* The narrowest line that still takes each word: the space after it hangs */
static void breaks(HDC target, int zoom)
{
    int dpi = GetDeviceCaps(target, LOGPIXELSX), own = dpi != GetDeviceCaps(screen, LOGPIXELSX);
    int measured = own ? 100 : zoom, i, low, high, middle;

    load(text, 220, zoom);
    for (i = 9; text[i]; i++)
    {
        if (text[i] != ' ') continue;
        for (low = 100, high = 20000; high - low > 1;)
        {
            middle = (low + high) / 2;
            if (first_line(target, middle) > i) high = middle;
            else low = middle;
        }
        check(pixels(high, dpi, measured), width(target, pixels(220, dpi, measured), i), "break at dpi, character", dpi, i);
        check(pixels(low, dpi, measured) < width(target, pixels(220, dpi, measured), i), 1, "and not before", dpi, i);
    }
    check(left(8) - left(0), width(screen, pixels(220, GetDeviceCaps(screen, LOGPIXELSX), zoom), 8),
          "text as on the screen, dpi, zoom", dpi, zoom);
}

int wmain(int argc, WCHAR **argv)
{
    static const int sizes[] = {160, 180, 200, 210, 220, 240, 280, 360}, zooms[] = {100, 110, 133, 150};
    int dpi, i, j, twips;
    WCHAR name[256];
    DWORD length = ARRAYSIZE(name);
    HDC printer = NULL;

    report = argc > 1 ? _wfopen(argv[1], L"w") : stdout;
    if (!report || !LoadLibraryW(L"msftedit.dll")) return 2;
    screen = CreateICW(L"DISPLAY", NULL, NULL, NULL);
    dpi = GetDeviceCaps(screen, LOGPIXELSX);
    if (GetDefaultPrinterW(name, &length)) printer = CreateICW(L"WINSPOOL", name, NULL, NULL);

    for (i = 0; i < (int)ARRAYSIZE(sizes); i++) for (j = 0; j < (int)ARRAYSIZE(zooms); j++)
    {
        load(text, sizes[i], zooms[j]);
        check(left(25) - left(0), width(screen, pixels(sizes[i], dpi, zooms[j]), 25), "font size, zoom", sizes[i], zooms[j]);
    }
    for (twips = 295; twips <= 325; twips += 5) for (j = 0; j < 2; j++)
    {
        int margin;

        load(L"a\tb", 220, zooms[j]);
        margin = left(0);
        indent(0, 0, 0, twips);
        check(left(2) - margin, pixels(twips, dpi, zooms[j]), "tab, zoom", twips, zooms[j]);
        indent(twips, 0, 0, 0);
        check(left(0) - margin, pixels(twips, dpi, zooms[j]), "indent, zoom", twips, zooms[j]);
        indent(0, twips, PFN_BULLET, 0);
        check(left(0) - margin, pixels(twips, dpi, zooms[j]), "bullet, zoom", twips, zooms[j]);
    }
    breaks(screen, 100);
    breaks(screen, 150);
    if (printer)
    {
        breaks(printer, 100);
        breaks(printer, 150);
    }
    else fprintf(report, "SKIP: no printer, so no target of another resolution\n");

    fprintf(report, "%d failures\n", failures);
    return failures != 0;
}
