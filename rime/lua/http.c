// http.c — Lua 5.4 C 扩展，用 WinHTTP 发 HTTP 请求
// 不链接 rime.dll，运行时通过 GetProcAddress 获取 lua 函数指针
//
// 编译 (mingw-w64):
//   x86_64-w64-mingw32-gcc -shared -O2 -o http.dll http.c -lwinhttp

#include <windows.h>
#include <winhttp.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#pragma comment(lib, "winhttp.lib")

typedef struct lua_State lua_State;
typedef int (*lua_CFunction)(lua_State *L);
typedef long long lua_Integer;

#define LUA_TTABLE 5
#define LUA_TSTRING 4

// Lua API 函数指针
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

    pL_tolstring    = (const char*(*)(lua_State*,int,size_t*))  GetProcAddress(hMod, "lua_tolstring");
    pL_pushstring   = (void(*)(lua_State*,const char*))         GetProcAddress(hMod, "lua_pushstring");
    pL_pushlstring  = (void(*)(lua_State*,const char*,size_t))  GetProcAddress(hMod, "lua_pushlstring");
    pL_pushinteger  = (void(*)(lua_State*,lua_Integer))         GetProcAddress(hMod, "lua_pushinteger");
    pL_pushnil      = (void(*)(lua_State*))                     GetProcAddress(hMod, "lua_pushnil");
    pL_pushboolean  = (void(*)(lua_State*,int))                 GetProcAddress(hMod, "lua_pushboolean");
    pL_gettop       = (int(*)(lua_State*))                      GetProcAddress(hMod, "lua_gettop");
    pL_type         = (int(*)(lua_State*,int))                  GetProcAddress(hMod, "lua_type");
    pL_next         = (int(*)(lua_State*,int))                  GetProcAddress(hMod, "lua_next");
    pL_settop       = (void(*)(lua_State*,int))                 GetProcAddress(hMod, "lua_settop");
    pL_createtable  = (void(*)(lua_State*,int,int))             GetProcAddress(hMod, "lua_createtable");
    pL_pushcclosure = (void(*)(lua_State*,lua_CFunction,int))   GetProcAddress(hMod, "lua_pushcclosure");
    pL_setfield     = (void(*)(lua_State*,int,const char*))     GetProcAddress(hMod, "lua_setfield");

    // 检查所有必需的函数指针
    if (!pL_tolstring || !pL_pushstring || !pL_pushlstring || !pL_pushinteger ||
        !pL_pushnil || !pL_pushboolean || !pL_gettop || !pL_type || !pL_next ||
        !pL_settop || !pL_createtable || !pL_pushcclosure || !pL_setfield) {
        return 0;
    }

    api_resolved = 1;
    return 1;
}

static wchar_t *to_wide(const char *s) {
    int len = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = (wchar_t *)malloc(len * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, len);
    return w;
}

// HTTP 请求核心
typedef struct {
    int status_code;
    char *body;
    size_t body_len;
} HttpResult;

static HttpResult do_http(const char *method, const char *url,
                          const char *body, size_t body_len,
                          const char *headers_raw) {
    HttpResult r = {0, NULL, 0};

    wchar_t *wurl = to_wide(url);
    URL_COMPONENTS uc;
    wchar_t host[256] = {0}, path[2048] = {0};
    ZeroMemory(&uc, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;

    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) { free(wurl); return r; }
    free(wurl);

    BOOL useSSL = (uc.nScheme == INTERNET_SCHEME_HTTPS);
    wchar_t *wmethod = to_wide(method);

    HINTERNET hSession = WinHttpOpen(L"LIME/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0);
    if (!hSession) { free(wmethod); return r; }
    WinHttpSetTimeouts(hSession, 3000, 3000, 10000, 10000);

    HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0);
    if (!hConnect) { WinHttpCloseHandle(hSession); free(wmethod); return r; }

    DWORD flags = useSSL ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = WinHttpOpenRequest(hConnect, wmethod, path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    free(wmethod);
    if (!hRequest) { WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession); return r; }

    if (headers_raw && *headers_raw) {
        wchar_t *whdrs = to_wide(headers_raw);
        WinHttpAddRequestHeaders(hRequest, whdrs, -1, WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
        free(whdrs);
    }

    BOOL ok = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        body ? (LPVOID)body : WINHTTP_NO_REQUEST_DATA,
        body ? (DWORD)body_len : 0, body ? (DWORD)body_len : 0, 0);

    if (!ok || !WinHttpReceiveResponse(hRequest, NULL)) {
        WinHttpCloseHandle(hRequest); WinHttpCloseHandle(hConnect); WinHttpCloseHandle(hSession);
        return r;
    }

    DWORD statusCode = 0, sz = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &statusCode, &sz, NULL);
    r.status_code = (int)statusCode;

    char *result = NULL;
    DWORD totalSize = 0, avail = 0, downloaded = 0;
    do {
        if (!WinHttpQueryDataAvailable(hRequest, &avail)) break;
        if (avail == 0) break;
        char *buf = (char *)malloc(avail);
        if (!WinHttpReadData(hRequest, buf, avail, &downloaded)) { free(buf); break; }
        result = (char *)realloc(result, totalSize + downloaded + 1);
        memcpy(result + totalSize, buf, downloaded);
        totalSize += downloaded;
        free(buf);
    } while (avail > 0);

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (result) { result[totalSize] = '\0'; r.body = result; r.body_len = totalSize; }
    return r;
}

// 异步请求参数（独立分配，线程拥有所有权）
typedef struct {
    char *method;
    char *url;
    char *body;
    size_t body_len;
    char *headers;
} AsyncParams;

static DWORD WINAPI async_thread(LPVOID param) {
    AsyncParams *p = (AsyncParams *)param;
    HttpResult res = do_http(p->method, p->url, p->body, p->body_len, p->headers);
    // fire-and-forget：丢弃结果
    free(res.body);
    free(p->method); free(p->url); free(p->body); free(p->headers);
    free(p);
    return 0;
}

// 构建 headers 字符串
static char *build_headers(lua_State *L, int idx) {
    if (pL_type(L, idx) != LUA_TTABLE) return NULL;
    char buf[4096] = {0};
    int pos = 0;
    pL_pushnil(L);
    while (pL_next(L, idx) != 0) {
        const char *k = lua_tostring(L, -2);
        const char *v = lua_tostring(L, -1);
        if (k && v) pos += snprintf(buf + pos, sizeof(buf) - pos, "%s: %s\r\n", k, v);
        lua_pop(L, 1);
    }
    return pos > 0 ? _strdup(buf) : NULL;
}

// http.request(method, url, body, headers_table) -> code, body
static int l_request(lua_State *L) {
    if (!resolve_lua_api()) { pL_pushnil(L); pL_pushstring(L, "api not resolved"); return 2; }
    const char *method = lua_tostring(L, 1);
    const char *url = lua_tostring(L, 2);
    if (!method || !url) { pL_pushnil(L); pL_pushstring(L, "method and url required"); return 2; }

    const char *body = NULL; size_t body_len = 0;
    if (pL_gettop(L) >= 3 && lua_isstring(L, 3)) body = pL_tolstring(L, 3, &body_len);
    char *hdrs = (pL_gettop(L) >= 4) ? build_headers(L, 4) : NULL;

    HttpResult res = do_http(method, url, body, body_len, hdrs);
    free(hdrs);

    if (res.status_code == 0) { pL_pushnil(L); pL_pushstring(L, "request failed"); free(res.body); return 2; }
    pL_pushinteger(L, res.status_code);
    if (res.body) { pL_pushlstring(L, res.body, res.body_len); free(res.body); }
    else pL_pushstring(L, "");
    return 2;
}

// http.async_request(method, url, body, headers_table) -> true
static int l_async_request(lua_State *L) {
    if (!resolve_lua_api()) { pL_pushboolean(L, 0); return 1; }
    const char *method = lua_tostring(L, 1);
    const char *url = lua_tostring(L, 2);
    if (!method || !url) { pL_pushboolean(L, 0); return 1; }

    const char *body = NULL; size_t body_len = 0;
    if (pL_gettop(L) >= 3 && lua_isstring(L, 3)) body = pL_tolstring(L, 3, &body_len);
    char *hdrs = (pL_gettop(L) >= 4) ? build_headers(L, 4) : NULL;

    AsyncParams *p = (AsyncParams *)calloc(1, sizeof(AsyncParams));
    p->method = _strdup(method);
    p->url = _strdup(url);
    if (body && body_len > 0) {
        p->body = (char *)malloc(body_len + 1);
        memcpy(p->body, body, body_len);
        p->body[body_len] = '\0';
        p->body_len = body_len;
    }
    p->headers = hdrs;

    HANDLE hThread = CreateThread(NULL, 0, async_thread, p, 0, NULL);
    if (hThread) CloseHandle(hThread);
    else { free(p->method); free(p->url); free(p->body); free(p->headers); free(p); }

    pL_pushboolean(L, hThread ? 1 : 0);
    return 1;
}

// === 获取当前输入框光标前后文字（UI Automation） ===
#include <initguid.h>
#include <oleauto.h>

// UI Automation GUIDs 和接口（手动定义，避免依赖 C++ 头文件）
DEFINE_GUID(CLSID_CUIAutomation, 0xff48dba4, 0x60ef, 0x4201, 0xaa,0x87,0x54,0x10,0x3e,0xef,0x59,0x4e);
DEFINE_GUID(IID_IUIAutomation, 0x30cbe57d, 0xd9d0, 0x452a, 0xab,0x13,0x7a,0xc5,0xac,0x48,0x25,0xee);
DEFINE_GUID(IID_IUIAutomationTextPattern, 0x32eba289, 0x3583, 0x42c9, 0x9c,0x59,0x3b,0x6d,0x9a,0x1e,0x9b,0x6a);
DEFINE_GUID(IID_IUIAutomationTextRange, 0xa543cc6a, 0xf4ae, 0x494b, 0x82,0x39,0xc8,0x14,0x48,0x11,0x87,0xa8);

// 最小 COM vtable 定义
typedef struct IUIAutomationElement IUIAutomationElement;
typedef struct IUIAutomationTextPattern IUIAutomationTextPattern;
typedef struct IUIAutomationTextRange IUIAutomationTextRange;
typedef struct IUIAutomation IUIAutomation;

// IUIAutomation vtable
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IUIAutomation*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE *AddRef)(IUIAutomation*);
    ULONG (STDMETHODCALLTYPE *Release)(IUIAutomation*);
    // 0-4: IUnknown + padding
    void *pad[5];
    // index 8: GetFocusedElement
    HRESULT (STDMETHODCALLTYPE *GetFocusedElement)(IUIAutomation*, IUIAutomationElement**);
} IUIAutomationVtbl;
struct IUIAutomation { IUIAutomationVtbl *lpVtbl; };

// IUIAutomationElement vtable (partial)
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IUIAutomationElement*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE *AddRef)(IUIAutomationElement*);
    ULONG (STDMETHODCALLTYPE *Release)(IUIAutomationElement*);
    // We need GetCurrentPattern at index 10
    void *pad[7];
    HRESULT (STDMETHODCALLTYPE *GetCurrentPattern)(IUIAutomationElement*, int, IUnknown**);
} IUIAutomationElementVtbl;
struct IUIAutomationElement { IUIAutomationElementVtbl *lpVtbl; };

// IUIAutomationTextPattern vtable (partial)
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IUIAutomationTextPattern*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE *AddRef)(IUIAutomationTextPattern*);
    ULONG (STDMETHODCALLTYPE *Release)(IUIAutomationTextPattern*);
    // index 3: RangeFromPoint
    void *pad1[1];
    // index 4: RangeFromChild
    void *pad2[1];
    // index 5: GetSelection
    HRESULT (STDMETHODCALLTYPE *GetSelection)(IUIAutomationTextPattern*, void**);
    // index 6: GetVisibleRanges
    void *pad3[1];
    // index 7: get_DocumentRange
    HRESULT (STDMETHODCALLTYPE *get_DocumentRange)(IUIAutomationTextPattern*, IUIAutomationTextRange**);
} IUIAutomationTextPatternVtbl;
struct IUIAutomationTextPattern { IUIAutomationTextPatternVtbl *lpVtbl; };

// IUIAutomationTextRange vtable (partial)
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IUIAutomationTextRange*, REFIID, void**);
    ULONG (STDMETHODCALLTYPE *AddRef)(IUIAutomationTextRange*);
    ULONG (STDMETHODCALLTYPE *Release)(IUIAutomationTextRange*);
    void *pad[4]; // Clone, Compare, CompareEndpoints, ExpandToEnclosingUnit
    // index 7: GetText
    HRESULT (STDMETHODCALLTYPE *GetText)(IUIAutomationTextRange*, int, BSTR*);
} IUIAutomationTextRangeVtbl;
struct IUIAutomationTextRange { IUIAutomationTextRangeVtbl *lpVtbl; };

#define UIA_TextPatternId 10014

// === 后台线程获取输入框上下文 ===
static CRITICAL_SECTION ctx_lock;
static int ctx_lock_init = 0;
static char *ctx_cached = NULL;
static volatile int ctx_fetching = 0;

static DWORD WINAPI ctx_thread(LPVOID param) {
    int max_len = (int)(intptr_t)param;

    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int need_uninit = SUCCEEDED(hr);

    char *result = NULL;

    IUIAutomation *uia = NULL;
    hr = CoCreateInstance(&CLSID_CUIAutomation, NULL, CLSCTX_INPROC_SERVER, &IID_IUIAutomation, (void**)&uia);
    if (SUCCEEDED(hr) && uia) {
        IUIAutomationElement *focused = NULL;
        hr = uia->lpVtbl->GetFocusedElement(uia, &focused);
        if (SUCCEEDED(hr) && focused) {
            IUnknown *patUnk = NULL;
            hr = focused->lpVtbl->GetCurrentPattern(focused, UIA_TextPatternId, &patUnk);
            IUIAutomationTextPattern *textPat = NULL;
            if (SUCCEEDED(hr) && patUnk) {
                patUnk->lpVtbl->QueryInterface(patUnk, &IID_IUIAutomationTextPattern, (void**)&textPat);
                patUnk->lpVtbl->Release(patUnk);
            }
            if (textPat) {
                IUIAutomationTextRange *docRange = NULL;
                hr = textPat->lpVtbl->get_DocumentRange(textPat, &docRange);
                if (SUCCEEDED(hr) && docRange) {
                    BSTR text = NULL;
                    hr = docRange->lpVtbl->GetText(docRange, max_len, &text);
                    if (SUCCEEDED(hr) && text) {
                        int len = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
                        result = (char*)malloc(len);
                        WideCharToMultiByte(CP_UTF8, 0, text, -1, result, len, NULL, NULL);
                        SysFreeString(text);
                    }
                    docRange->lpVtbl->Release(docRange);
                }
                textPat->lpVtbl->Release(textPat);
            }
            focused->lpVtbl->Release(focused);
        }
        uia->lpVtbl->Release(uia);
    }

    if (need_uninit) CoUninitialize();

    EnterCriticalSection(&ctx_lock);
    free(ctx_cached);
    ctx_cached = result; // NULL if failed
    ctx_fetching = 0;
    LeaveCriticalSection(&ctx_lock);

    return 0;
}

// http.get_context() -> string or nil (非阻塞，返回缓存结果，同时启动后台刷新)
static int l_get_context(lua_State *L) {
    if (!resolve_lua_api()) { pL_pushnil(L); return 1; }

    if (!ctx_lock_init) {
        InitializeCriticalSection(&ctx_lock);
        ctx_lock_init = 1;
    }

    int max_len = 200;
    if (pL_gettop(L) >= 1 && pL_type(L, 1) != 0) {
        const char *s = lua_tostring(L, 1);
        if (s) max_len = atoi(s);
        if (max_len <= 0) max_len = 200;
    }

    // 启动后台刷新（如果没在跑）
    EnterCriticalSection(&ctx_lock);
    if (!ctx_fetching) {
        ctx_fetching = 1;
        HANDLE h = CreateThread(NULL, 0, ctx_thread, (LPVOID)(intptr_t)max_len, 0, NULL);
        if (h) CloseHandle(h);
        else ctx_fetching = 0;
    }

    // 返回缓存结果
    if (ctx_cached) {
        pL_pushstring(L, ctx_cached);
    } else {
        pL_pushnil(L);
    }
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
