/* crash-report.exe PID EVENT: Windows 7's "has stopped working" window for a program that crashed
 * (AeDebug's Debugger, which Wine's UnhandledExceptionFilter starts and waits for). wer.dll and
 * werui.dll are Microsoft's; with "Windows Error Reporting\Disabled" the window only closes the
 * program, and nothing is collected or sent. Wine ends the program when this one exits. */
#include <windows.h>
/* Missing in MinGW's werapi.h: */
typedef HANDLE HREPORT;
#define WER_MAX_PREFERRED_MODULES_BUFFER 256
#define PWER_SUBMIT_RESULT WER_SUBMIT_RESULT *
#include <werapi.h>
#include <wchar.h>
#include <stdlib.h>

static void describe( const WCHAR *path, WCHAR *name, size_t count )
{
    DWORD ignored, size = GetFileVersionInfoSizeW( path, &ignored );
    void *data = size ? malloc( size ) : NULL;
    struct { WORD language, codepage; } *translation;
    WCHAR key[64], *text;
    UINT length;

    wcsncpy( name, wcsrchr( path, '\\' ) ? wcsrchr( path, '\\' ) + 1 : path, count - 1 );
    if (data && GetFileVersionInfoW( path, 0, size, data )
        && VerQueryValueW( data, L"\\VarFileInfo\\Translation", (void **)&translation, &length ) && length >= sizeof(*translation))
    {
        swprintf( key, ARRAYSIZE(key), L"\\StringFileInfo\\%04x%04x\\FileDescription", translation->language, translation->codepage );
        if (VerQueryValueW( data, key, (void **)&text, &length ) && length > 1) wcsncpy( name, text, count - 1 );
    }
    free( data );
}

int wmain( int argc, WCHAR **argv )
{
    WER_REPORT_INFORMATION info = { .dwSize = sizeof(info) };
    DWORD size = ARRAYSIZE(info.wzApplicationPath);
    WER_SUBMIT_RESULT result;
    HREPORT report;

    if (argc < 2) return 2;
    info.hProcess = OpenProcess( PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, wcstoul( argv[1], NULL, 10 ) );
    if (!info.hProcess || !QueryFullProcessImageNameW( info.hProcess, 0, info.wzApplicationPath, &size )) return 1;
    describe( info.wzApplicationPath, info.wzApplicationName, ARRAYSIZE(info.wzApplicationName) );
    if (FAILED(WerReportCreate( L"APPCRASH", WerReportApplicationCrash, &info, &report ))) return 1;
    WerReportSubmit( report, WerConsentDenied, 0, &result );
    WerReportCloseHandle( report );
    return 0;
}
