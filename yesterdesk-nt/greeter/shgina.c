/* Our shgina.dll, for Windows XP's own LogonUI.exe on the login screen
 * (yesterdesk-shared/login/LOGIN-SCREEN.md). LogonUI draws and runs the whole
 * screen, and asks these objects who the users are and whether a password is
 * right. Here the users are those of Linux, and the answer is yesterdesk-dm's (logonui.h).
 *
 * The interfaces are laid out as the type library of Microsoft's file
 * describes them. */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ole2.h>
#include <gdiplus.h>
#include <stdio.h>

#include "logonui.h"

#define SHELL_GUID(name, kind) static const GUID name = \
    {0x60664caf, 0xaf0d, kind, {0xa3, 0x00, 0x5c, 0x7d, 0x25, 0xff, 0x22, 0xa0}}
SHELL_GUID(class_user, 0x0003);
SHELL_GUID(class_users, 0x0004);
SHELL_GUID(class_machine, 0x0005);
SHELL_GUID(class_status, 0x0007);
SHELL_GUID(interface_user, 0x1003);
SHELL_GUID(interface_users, 0x1004);
SHELL_GUID(interface_machine, 0x1005);
SHELL_GUID(interface_status, 0x1007);

#ifdef TRACE_CALLS
#define CALLED(...) (fprintf(stderr, "shgina: " __VA_ARGS__), fputc('\n', stderr), fflush(stderr))
#else
#define CALLED(...) ((void)0)
#endif

static LONG objects;

/* An object is its methods, IDispatch's first. LogonUI calls them directly. */
struct object
{
    const void *const *methods;
    const GUID *interface_id;
    LONG references;
    UINT person;
};

static HRESULT create(const void *const *methods, const GUID *id, UINT person, void **out);

static HRESULT WINAPI query(struct object *self, REFIID iid, void **out)
{
    if (!out) return E_POINTER;
    *out = NULL;
    if (!IsEqualGUID(iid, &IID_IUnknown) && !IsEqualGUID(iid, &IID_IDispatch) && !IsEqualGUID(iid, self->interface_id))
        return E_NOINTERFACE;
    InterlockedIncrement(&self->references);
    *out = self;
    return S_OK;
}

static ULONG WINAPI add_reference(struct object *self)
{
    return InterlockedIncrement(&self->references);
}

static ULONG WINAPI release(struct object *self)
{
    LONG left = InterlockedDecrement(&self->references);

    if (!left)
    {
        HeapFree(GetProcessHeap(), 0, self);
        InterlockedDecrement(&objects);
    }
    return left;
}

static HRESULT WINAPI type_count(struct object *self, UINT *count)
{
    (void)self;
    *count = 0;
    return S_OK;
}

static HRESULT WINAPI type_info(struct object *self, UINT index, LCID locale, void **info)
{
    (void)self; (void)index; (void)locale; (void)info;
    return E_NOTIMPL;
}

static HRESULT WINAPI ids(struct object *self, REFIID iid, LPOLESTR *names, UINT count, LCID locale, DISPID *out)
{
    (void)self; (void)iid; (void)names; (void)count; (void)locale; (void)out;
    return E_NOTIMPL;
}

static HRESULT WINAPI invoke(struct object *self, DISPID id, REFIID iid, LCID locale, WORD flags, DISPPARAMS *parameters,
                             VARIANT *result, EXCEPINFO *exception, UINT *argument)
{
    (void)self; (void)id; (void)iid; (void)locale; (void)flags; (void)parameters; (void)result; (void)exception; (void)argument;
    CALLED("invoke %ld", id);
    return E_NOTIMPL;
}

#define DISPATCH query, add_reference, release, type_count, type_info, ids, invoke

static HRESULT text(VARIANT *out, const WCHAR *value)
{
    VariantInit(out);
    if (!(out->bstrVal = SysAllocString(value))) return E_OUTOFMEMORY;
    out->vt = VT_BSTR;
    return S_OK;
}

static HRESULT WINAPI yes(struct object *self, VARIANT_BOOL *out)
{
    (void)self;
    *out = VARIANT_TRUE;
    return S_OK;
}

static HRESULT WINAPI no(struct object *self, VARIANT_BOOL *out)
{
    (void)self;
    *out = VARIANT_FALSE;
    return S_OK;
}

static HRESULT WINAPI nothing(struct object *self)
{
    (void)self;
    CALLED("nothing");
    return S_OK;
}

static HRESULT WINAPI put(struct object *self, VARIANT_BOOL value)
{
    (void)self; (void)value;
    return E_NOTIMPL;
}

static DWORD WINAPI leave_after_welcome(void *unused)
{
    (void)unused;
    Sleep(700);   /* LogonUI slides to "welcome" */
    leave(0);
    return 0;
}

/* ---- a user -------------------------------------------------------------- */

/* LogonUI shows a .bmp of 48 x 48, and the picture may be of any kind and size.
 * It wants file:// before the path. Empty, which is LogonUI's own picture, when
 * it cannot be read. */
static HRESULT picture(const struct person *p, VARIANT *out)
{
    static const CLSID bmp = {0x557cf400, 0x1a04, 0x11d3, {0x9a, 0x73, 0x00, 0x00, 0xf8, 0x1e, 0xf3, 0x2e}};
    GdiplusStartupInput input = {.GdiplusVersion = 1};
    WCHAR address[MAX_PATH + 32] = L"file://", *file = address + 7, folder[MAX_PATH] = L"";
    GpImage *image = NULL, *small = NULL;
    ULONG_PTR token;
    BOOL made = FALSE;

    if (!*p->picture || GdiplusStartup(&token, &input, NULL)) return text(out, L"");
    GetTempPathW(ARRAYSIZE(folder), folder);
    swprintf(file, ARRAYSIZE(address) - 7, L"%lsuser%u.bmp", folder, (UINT)(p - people));
    if (!GdipLoadImageFromFile(p->picture, &image))
    {
        if (!GdipGetImageThumbnail(image, 48, 48, &small, NULL, NULL))
        {
            made = !GdipSaveImageToFile(small, file, &bmp, NULL);
            GdipDisposeImage(small);
        }
        GdipDisposeImage(image);
    }
    GdiplusShutdown(token);
    return text(out, made ? address : L"");
}

static HRESULT WINAPI user_setting(struct object *self, BSTR name, VARIANT *out)
{
    const struct person *p = &people[self->person];

    CALLED("setting %ls of %ls", name, p->name);
    if (!lstrcmpiW(name, L"LoginName")) return text(out, p->name);
    if (!lstrcmpiW(name, L"DisplayName")) return text(out, p->full);
    if (!lstrcmpiW(name, L"Picture")) return picture(p, out);
    return text(out, L"");
}

static HRESULT WINAPI user_put_setting(struct object *self, BSTR name, VARIANT value)
{
    (void)self; (void)name; (void)value;
    CALLED("put setting %ls", name);
    return E_NOTIMPL;
}

static HRESULT WINAPI user_logon(struct object *self, BSTR password, VARIANT_BOOL *out)
{
    WCHAR reason[1024];

    CALLED("logon %ls", people[self->person].name);
    *out = log_on(people[self->person].name, password ? password : L"", reason) ? VARIANT_TRUE : VARIANT_FALSE;
    if (*reason) MessageBoxW(GetActiveWindow(), reason, L"Windows", MB_ICONSTOP);
    if (*out) CloseHandle(CreateThread(NULL, 0, leave_after_welcome, NULL, 0, NULL));
    return S_OK;
}

static HRESULT WINAPI user_change_password(struct object *self, VARIANT new, VARIANT old, VARIANT_BOOL *out)
{
    (void)self; (void)new; (void)old; (void)out;
    return E_NOTIMPL;
}

/* No mail is counted: who is not logged in does not show it to others. */
static HRESULT WINAPI user_mail(struct object *self, UINT index, VARIANT *name, UINT *unread)
{
    (void)self; (void)index; (void)name;
    CALLED("mail %u", index);
    if (unread) *unread = 0;
    return E_FAIL;
}

static const void *const user_methods[] = {DISPATCH, user_setting, user_put_setting,
    no /* logged on */, yes /* password */, yes /* may log on */, no /* private */, no /* reset disk */,
    user_logon, no /* log off */, user_change_password, put, user_mail};

/* ---- the users ----------------------------------------------------------- */

static HRESULT WINAPI users_domain(struct object *self, BSTR *out)
{
    (void)self;
    *out = SysAllocString(L"");
    return S_OK;
}

static HRESULT WINAPI users_put_domain(struct object *self, BSTR value)
{
    (void)self; (void)value;
    return S_OK;
}

static HRESULT WINAPI users_order(struct object *self, int *order)
{
    (void)self;
    *order = 1;
    return S_OK;
}

static HRESULT WINAPI users_put_order(struct object *self, int order)
{
    (void)self; (void)order;
    CALLED("order %d", order);
    return S_OK;
}

static HRESULT WINAPI users_length(struct object *self, UINT *count)
{
    (void)self;
    CALLED("length");
    *count = person_count;
    return S_OK;
}

static HRESULT WINAPI users_current(struct object *self, void **out)
{
    (void)self;
    CALLED("current");
    *out = NULL;
    return E_FAIL;
}

static HRESULT WINAPI users_item(struct object *self, VARIANT which, void **out)
{
    (void)self;
    CALLED("item vt %d %ld", which.vt, which.vt == VT_BSTR ? -1 : which.lVal);
    *out = NULL;
    for (UINT i = 0; i < person_count; i++)
        if (which.vt == VT_BSTR ? !lstrcmpiW(which.bstrVal, people[i].name) : (UINT)which.lVal == i)
            return create(user_methods, &interface_user, i, out);
    return E_INVALIDARG;
}

static HRESULT WINAPI users_enumerate(struct object *self, IUnknown **out)
{
    (void)self;
    CALLED("enumerate");
    *out = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI users_create(struct object *self, BSTR name, void **out)
{
    (void)self; (void)name;
    *out = NULL;
    return E_NOTIMPL;
}

static HRESULT WINAPI users_remove(struct object *self, VARIANT which, VARIANT backup, VARIANT_BOOL *out)
{
    (void)self; (void)which; (void)backup; (void)out;
    return E_NOTIMPL;
}

static const void *const users_methods[] = {DISPATCH, users_domain, users_put_domain, users_order, users_put_order,
    users_length, users_current, users_item, users_enumerate, users_create, users_remove};

/* ---- the computer -------------------------------------------------------- */

static HRESULT WINAPI machine_name(struct object *self, VARIANT *out)
{
    WCHAR name[MAX_COMPUTERNAME_LENGTH + 1];
    DWORD size = ARRAYSIZE(name);

    (void)self;
    return GetComputerNameW(name, &size) ? text(out, name) : E_FAIL;
}

static HRESULT WINAPI machine_guest(struct object *self, int kind, VARIANT_BOOL *out)
{
    (void)kind;
    return no(self, out);
}

static HRESULT WINAPI machine_account(struct object *self, VARIANT account, VARIANT *out)
{
    (void)self; (void)account; (void)out;
    return E_NOTIMPL;
}

/* Number 9 of XP's msgina.dll is its "Turn off computer". What it takes and
 * gives was measured: the window in front of which it is; 16 stand by,
 * 2 turn off, 4 restart, 0 cancel. */
static HRESULT WINAPI machine_turn_off(struct object *self)
{
    HMODULE msgina = LoadLibraryW(L"msgina.dll");
    DWORD (WINAPI *ask)(HWND) = msgina ? (void *)GetProcAddress(msgina, MAKEINTRESOURCEA(9)) : NULL;

    (void)self;
    switch (ask ? ask(GetActiveWindow()) : 0)
    {
    case 16: tell("suspend", 7); break;
    case 2: leave(10); break;
    case 4: leave(11); break;
    }
    return S_OK;
}

static HRESULT WINAPI machine_external(struct object *self, BSTR user, BSTR domain, BSTR password, VARIANT_BOOL *out)
{
    (void)self; (void)user; (void)domain; (void)password; (void)out;
    CALLED("external");
    return E_NOTIMPL;
}

static HRESULT WINAPI machine_logon(struct object *self, BSTR user, BSTR domain, BSTR password, DWORD timeout, VARIANT_BOOL *out)
{
    (void)self; (void)user; (void)domain; (void)password; (void)timeout; (void)out;
    CALLED("interactive logon");
    return E_NOTIMPL;
}

static HRESULT WINAPI machine_set_guest(struct object *self, int kind)
{
    (void)self; (void)kind;
    return E_NOTIMPL;
}

static const void *const machine_methods[] = {DISPATCH, machine_name, machine_guest, yes /* Welcome screen */, put,
    no /* several users at once */, put, no /* remote desktop */, put, machine_account, no /* undock */, yes /* shut down */,
    no /* guests only */, no /* offline files */, machine_turn_off, nothing, nothing, nothing, machine_external,
    machine_logon, nothing, machine_set_guest, machine_set_guest};

/* ---- what Windows tells LogonUI ------------------------------------------ */

static HRESULT WINAPI status_start(struct object *self, HINSTANCE *instance, HWND window)
{
    (void)self; (void)instance; (void)window;
    CALLED("status host %p", window);
    return S_OK;
}

static HRESULT WINAPI status_message(struct object *self, HWND window, UINT message, VARIANT w, VARIANT l)
{
    (void)self; (void)window; (void)message; (void)w; (void)l;
    return S_OK;
}

static const void *const status_methods[] = {DISPATCH, status_start, status_message, nothing};

/* ---- the library --------------------------------------------------------- */

static HRESULT create(const void *const *methods, const GUID *id, UINT person, void **out)
{
    struct object *object = HeapAlloc(GetProcessHeap(), 0, sizeof(*object));

    if (!object) return E_OUTOFMEMORY;
    *object = (struct object){methods, id, 1, person};
    InterlockedIncrement(&objects);
    *out = object;
    return S_OK;
}

static const struct kind
{
    IClassFactory factory;
    const GUID *class_id, *interface_id;
    const void *const *methods;
} kinds[];

static HRESULT WINAPI factory_query(IClassFactory *self, REFIID iid, void **out)
{
    *out = IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IClassFactory) ? self : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}

static ULONG WINAPI factory_count(IClassFactory *self)
{
    (void)self;
    return 1;   /* static */
}

static HRESULT WINAPI factory_create(IClassFactory *self, IUnknown *outer, REFIID iid, void **out)
{
    const struct kind *kind = CONTAINING_RECORD(self, struct kind, factory);
    struct object *object;
    HRESULT hr;

    *out = NULL;
    if (outer) return CLASS_E_NOAGGREGATION;
    if (FAILED(hr = create(kind->methods, kind->interface_id, 0, (void **)&object))) return hr;
    hr = query(object, iid, out);
    release(object);
    return hr;
}

static HRESULT WINAPI factory_lock(IClassFactory *self, BOOL lock)
{
    (void)self;
    lock ? InterlockedIncrement(&objects) : InterlockedDecrement(&objects);
    return S_OK;
}

static IClassFactoryVtbl factory_methods = {factory_query, factory_count, factory_count, factory_create, factory_lock};
static const struct kind kinds[] = {
    {{&factory_methods}, &class_user, &interface_user, user_methods},
    {{&factory_methods}, &class_users, &interface_users, users_methods},
    {{&factory_methods}, &class_machine, &interface_machine, machine_methods},
    {{&factory_methods}, &class_status, &interface_status, status_methods},
};

HRESULT WINAPI DllGetClassObject(REFCLSID id, REFIID iid, void **out)
{
    for (UINT i = 0; i < ARRAYSIZE(kinds); i++)
        if (IsEqualGUID(id, kinds[i].class_id)) return factory_query((IClassFactory *)&kinds[i].factory, iid, out);
    *out = NULL;
    return CLASS_E_CLASSNOTAVAILABLE;
}

HRESULT WINAPI DllCanUnloadNow(void)
{
    return objects ? S_FALSE : S_OK;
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
