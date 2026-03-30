// http.c — Lua C 扩展，通过 Named Pipe 与 LIME 服务器通信
// 编译: x86_64-w64-mingw32-gcc -shared -O2 -o http.dll http.c

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef struct lua_State lua_State;
typedef int (*lua_CFunction)(lua_State *L);
typedef long long lua_Integer;
#define LUA_TTABLE 5
#define LUA_TSTRING 4

static const char *(*pL_tolstring)(lua_State*, int, size_t*);
static void (*pL_pushstring)(lua_State*, const char*);
static void (*pL_pushlstring)(lua_State*, const char*, size_t);
static void (*pL_pushinteger)(lua_State*, lua_Integer);
static void (*pL_pushnil)(lua_State*);
static void (*pL_pushboolean)(lua_State*, int);
static int  (*pL_gettop)(lua_State*);
static int  (*pL_type)(lua_State*, int);
static int  (*pL_next)(lua_State*, int);
static void (*pL_settop)(lua_State*, int);
static void (*pL_createtable)(lua_State*, int, int);
static void (*pL_pushcclosure)(lua_State*, lua_CFunction, int);
static void (*pL_setfield)(lua_State*, int, const char*);

#define lua_tostring(L,i)       pL_tolstring(L,(i),NULL)
#define lua_pop(L,n)            pL_settop(L,-(n)-1)
#define lua_newtable(L)         pL_createtable(L,0,0)
#define lua_pushcfunction(L,f)  pL_pushcclosure(L,(f),0)
#define lua_isstring(L,i)       (pL_type(L,(i))==LUA_TSTRING)

static int api_resolved = 0;
static int resolve_lua_api(void) {
    if (api_resolved) return 1;
    HMODULE hMod = GetModuleHandleA("rime.dll");
    if (!hMod) hMod = GetModuleHandleA(NULL);
    if (!hMod) return 0;
    pL_tolstring=(const char*(*)(lua_State*,int,size_t*))GetProcAddress(hMod,"lua_tolstring");
    pL_pushstring=(void(*)(lua_State*,const char*))GetProcAddress(hMod,"lua_pushstring");
    pL_pushlstring=(void(*)(lua_State*,const char*,size_t))GetProcAddress(hMod,"lua_pushlstring");
    pL_pushinteger=(void(*)(lua_State*,lua_Integer))GetProcAddress(hMod,"lua_pushinteger");
    pL_pushnil=(void(*)(lua_State*))GetProcAddress(hMod,"lua_pushnil");
    pL_pushboolean=(void(*)(lua_State*,int))GetProcAddress(hMod,"lua_pushboolean");
    pL_gettop=(int(*)(lua_State*))GetProcAddress(hMod,"lua_gettop");
    pL_type=(int(*)(lua_State*,int))GetProcAddress(hMod,"lua_type");
    pL_next=(int(*)(lua_State*,int))GetProcAddress(hMod,"lua_next");
    pL_settop=(void(*)(lua_State*,int))GetProcAddress(hMod,"lua_settop");
    pL_createtable=(void(*)(lua_State*,int,int))GetProcAddress(hMod,"lua_createtable");
    pL_pushcclosure=(void(*)(lua_State*,lua_CFunction,int))GetProcAddress(hMod,"lua_pushcclosure");
    pL_setfield=(void(*)(lua_State*,int,const char*))GetProcAddress(hMod,"lua_setfield");
    if(!pL_tolstring||!pL_pushstring||!pL_pushlstring||!pL_pushinteger||
       !pL_pushnil||!pL_pushboolean||!pL_gettop||!pL_type||!pL_next||
       !pL_settop||!pL_createtable||!pL_pushcclosure||!pL_setfield) return 0;
    api_resolved=1;
    return 1;
}

#define PIPE_NAME "\\\\.\\pipe\\lime_ime"

// 通过管道发请求
static int l_request(lua_State *L) {
    if (!resolve_lua_api()) { pL_pushnil(L); pL_pushstring(L, "api"); return 2; }
    const char *method = lua_tostring(L, 1);
    const char *url = lua_tostring(L, 2);
    if (!method || !url) { pL_pushnil(L); pL_pushstring(L, "args"); return 2; }

    const char *path = url;
    const char *p = strstr(url, "://");
    if (p) { p = strchr(p + 3, '/'); if (p) path = p; }

    const char *body = NULL; size_t body_len = 0;
    if (pL_gettop(L) >= 3 && lua_isstring(L, 3))
        body = pL_tolstring(L, 3, &body_len);

    // 构建请求: "METHOD PATH\nBODY\0"
    size_t hdr_len = strlen(method) + 1 + strlen(path) + 1;
    size_t req_len = hdr_len + body_len + 1; // +1 for \0
    char *req = (char*)malloc(req_len);
    int written = sprintf(req, "%s %s\n", method, path);
    if (body && body_len > 0) memcpy(req + written, body, body_len);
    req[written + body_len] = '\0'; // 结束标记
    req_len = written + body_len + 1;

    // 连接管道（重试 3 次）
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    for (int retry = 0; retry < 3; retry++) {
        if (WaitNamedPipeA(PIPE_NAME, 500)) {
            hPipe = CreateFileA(PIPE_NAME, GENERIC_READ | GENERIC_WRITE,
                0, NULL, OPEN_EXISTING, 0, NULL);
            if (hPipe != INVALID_HANDLE_VALUE) break;
        }
        Sleep(10);
    }
    if (hPipe == INVALID_HANDLE_VALUE) {
        free(req);
        pL_pushnil(L); pL_pushstring(L, "pipe connect failed"); return 2;
    }

    DWORD mode = PIPE_READMODE_BYTE;
    SetNamedPipeHandleState(hPipe, &mode, NULL, NULL);

    // 写入请求（含 \0 结束标记）
    DWORD bw;
    WriteFile(hPipe, req, (DWORD)req_len, &bw, NULL);
    FlushFileBuffers(hPipe);
    free(req);

    // 读取响应（服务器写完后会关闭连接）
    char *resp = NULL;
    DWORD total = 0, chunk = 0;
    char tmp[8192];
    while (ReadFile(hPipe, tmp, sizeof(tmp), &chunk, NULL) && chunk > 0) {
        char *new_resp = (char*)realloc(resp, total + chunk + 1);
        if (!new_resp) { free(resp); pL_pushnil(L); pL_pushstring(L, "out of memory"); CloseHandle(hPipe); return 2; }
        resp = new_resp;
        memcpy(resp + total, tmp, chunk);
        total += chunk;
    }
    CloseHandle(hPipe);

    if (!resp || total == 0) {
        free(resp);
        pL_pushnil(L); pL_pushstring(L, "no response"); return 2;
    }
    resp[total] = '\0';

    // 响应格式: "STATUS\nBODY"
    char *nl = strchr(resp, '\n');
    if (nl) {
        *nl = '\0';
        int code = atoi(resp);
        char *rbody = nl + 1;
        DWORD rbody_len = total - (DWORD)(rbody - resp);
        pL_pushinteger(L, code);
        pL_pushlstring(L, rbody, rbody_len);
    } else {
        pL_pushnil(L);
        pL_pushlstring(L, resp, total);
    }
    free(resp);
    return 2;
}

// async: fire and forget
typedef struct { char *data; DWORD len; } AsyncData;
static DWORD WINAPI async_thread(LPVOID param) {
    AsyncData *d = (AsyncData*)param;
    if (WaitNamedPipeA(PIPE_NAME, 2000)) {
        HANDLE h = CreateFileA(PIPE_NAME, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            DWORD bw;
            WriteFile(h, d->data, d->len, &bw, NULL);
            FlushFileBuffers(h);
            CloseHandle(h);
        }
    }
    free(d->data); free(d);
    return 0;
}

static int l_async_request(lua_State *L) {
    if (!resolve_lua_api()) { pL_pushboolean(L, 0); return 1; }
    const char *method = lua_tostring(L, 1);
    const char *url = lua_tostring(L, 2);
    if (!method || !url) { pL_pushboolean(L, 0); return 1; }

    const char *path = url;
    const char *p = strstr(url, "://");
    if (p) { p = strchr(p + 3, '/'); if (p) path = p; }

    const char *body = NULL; size_t body_len = 0;
    if (pL_gettop(L) >= 3 && lua_isstring(L, 3))
        body = pL_tolstring(L, 3, &body_len);

    size_t hdr_len = strlen(method) + 1 + strlen(path) + 1;
    char *req = (char*)malloc(hdr_len + body_len + 1);
    int written = sprintf(req, "%s %s\n", method, path);
    if (body && body_len > 0) memcpy(req + written, body, body_len);
    req[written + body_len] = '\0';

    AsyncData *d = (AsyncData*)malloc(sizeof(AsyncData));
    d->data = req;
    d->len = (DWORD)(written + body_len + 1);

    HANDLE h = CreateThread(NULL, 0, async_thread, d, 0, NULL);
    if (h) CloseHandle(h); else { free(req); free(d); }
    pL_pushboolean(L, h ? 1 : 0);
    return 1;
}

// === UI Automation: 后台线程读取输入框文字 ===
#include <initguid.h>
#include <oleauto.h>

DEFINE_GUID(CLSID_CUIAutomation, 0xff48dba4,0x60ef,0x4201,0xaa,0x87,0x54,0x10,0x3e,0xef,0x59,0x4e);
DEFINE_GUID(IID_IUIAutomation, 0x30cbe57d,0xd9d0,0x452a,0xab,0x13,0x7a,0xc5,0xac,0x48,0x25,0xee);
DEFINE_GUID(IID_IUIAutomationTextPattern, 0x32eba289,0x3583,0x42c9,0x9c,0x59,0x3b,0x6d,0x9a,0x1e,0x9b,0x6a);

typedef struct IUIAutomation { struct { void *pad[8]; HRESULT (STDMETHODCALLTYPE *GetFocusedElement)(void*,void**); } *lpVtbl; } IUIAutomation;
typedef struct IUIAutomationElement { struct { void *pad[10]; HRESULT (STDMETHODCALLTYPE *GetCurrentPattern)(void*,int,void**); } *lpVtbl; } IUIAutomationElement;
typedef struct IUIAutomationTextPattern { struct { void *pad[7]; HRESULT (STDMETHODCALLTYPE *get_DocumentRange)(void*,void**); } *lpVtbl; } IUIAutomationTextPattern;
typedef struct IUIAutomationTextRange { struct { void *pad[7]; HRESULT (STDMETHODCALLTYPE *GetText)(void*,int,BSTR*); } *lpVtbl; } IUIAutomationTextRange;
typedef struct IUnknownVtbl2 { HRESULT (STDMETHODCALLTYPE *QI)(void*,REFIID,void**); ULONG (STDMETHODCALLTYPE *AddRef)(void*); ULONG (STDMETHODCALLTYPE *Release)(void*); } IUnknownVtbl2;

static CRITICAL_SECTION ctx_lock;
static int ctx_lock_init = 0;
static char *ctx_cached = NULL;
static volatile int ctx_fetching = 0;

static DWORD WINAPI ctx_thread(LPVOID param) {
    int max_len = (int)(intptr_t)param;
    char *result = NULL;

    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int need_uninit = SUCCEEDED(hr);

    IUIAutomation *uia = NULL;
    hr = CoCreateInstance(&CLSID_CUIAutomation, NULL, CLSCTX_INPROC_SERVER, &IID_IUIAutomation, (void**)&uia);
    if (SUCCEEDED(hr) && uia) {
        IUIAutomationElement *el = NULL;
        hr = uia->lpVtbl->GetFocusedElement(uia, (void**)&el);
        if (SUCCEEDED(hr) && el) {
            IUnknownVtbl2 *patUnk = NULL;
            hr = el->lpVtbl->GetCurrentPattern(el, 10014, (void**)&patUnk);
            IUIAutomationTextPattern *tp = NULL;
            if (SUCCEEDED(hr) && patUnk) {
                patUnk->QI(patUnk, &IID_IUIAutomationTextPattern, (void**)&tp);
                patUnk->Release(patUnk);
            }
            if (tp) {
                IUIAutomationTextRange *dr = NULL;
                hr = tp->lpVtbl->get_DocumentRange(tp, (void**)&dr);
                if (SUCCEEDED(hr) && dr) {
                    BSTR text = NULL;
                    hr = dr->lpVtbl->GetText(dr, max_len, &text);
                    if (SUCCEEDED(hr) && text) {
                        int len = WideCharToMultiByte(CP_UTF8,0,text,-1,NULL,0,NULL,NULL);
                        result = (char*)malloc(len);
                        WideCharToMultiByte(CP_UTF8,0,text,-1,result,len,NULL,NULL);
                        SysFreeString(text);
                    }
                    ((IUnknownVtbl2*)dr->lpVtbl)->Release(dr);
                }
                ((IUnknownVtbl2*)tp->lpVtbl)->Release(tp);
            }
            ((IUnknownVtbl2*)el->lpVtbl)->Release(el);
        }
        ((IUnknownVtbl2*)uia->lpVtbl)->Release(uia);
    }
    if (need_uninit) CoUninitialize();

    EnterCriticalSection(&ctx_lock);
    free(ctx_cached);
    ctx_cached = result;
    ctx_fetching = 0;
    LeaveCriticalSection(&ctx_lock);
    return 0;
}

static int l_get_context(lua_State *L) {
    if (!resolve_lua_api()) { pL_pushnil(L); return 1; }
    if (!ctx_lock_init) { InitializeCriticalSection(&ctx_lock); ctx_lock_init = 1; }

    int max_len = 200;
    if (pL_gettop(L) >= 1 && lua_isstring(L, 1)) {
        const char *s = lua_tostring(L, 1);
        if (s) max_len = atoi(s);
    }

    EnterCriticalSection(&ctx_lock);
    if (!ctx_fetching) {
        ctx_fetching = 1;
        HANDLE h = CreateThread(NULL, 0, ctx_thread, (LPVOID)(intptr_t)max_len, 0, NULL);
        if (h) CloseHandle(h); else ctx_fetching = 0;
    }
    if (ctx_cached) pL_pushstring(L, ctx_cached);
    else pL_pushnil(L);
    LeaveCriticalSection(&ctx_lock);
    return 1;
}

__declspec(dllexport) int luaopen_http(lua_State *L) {
    if (!resolve_lua_api()) return 0;
    lua_newtable(L);
    lua_pushcfunction(L, l_request);
    pL_setfield(L, -2, "request");
    lua_pushcfunction(L, l_async_request);
    pL_setfield(L, -2, "async_request");
    lua_pushcfunction(L, l_get_context);
    pL_setfield(L, -2, "get_context");
    return 1;
}
