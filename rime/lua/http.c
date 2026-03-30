// http.c — Lua 5.4 C 扩展，用 Windows Named Pipe 与 LIME 服务器通信
// 不走网络栈，不受代理/VPN/TUN 影响
//
// 协议：写入 JSON 请求 → 读取 JSON 响应（以 \n 分隔）
// 管道名：\\.\pipe\lime_ime
//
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

    if (!pL_tolstring || !pL_pushstring || !pL_pushlstring || !pL_pushinteger ||
        !pL_pushnil || !pL_pushboolean || !pL_gettop || !pL_type || !pL_next ||
        !pL_settop || !pL_createtable || !pL_pushcclosure || !pL_setfield) {
        return 0;
    }
    api_resolved = 1;
    return 1;
}

#define PIPE_NAME "\\\\.\\pipe\\lime_ime"

// 通过命名管道发送请求并接收响应
static char *pipe_request(const char *data, size_t data_len, size_t *out_len) {
    HANDLE hPipe = CreateFileA(PIPE_NAME, GENERIC_READ | GENERIC_WRITE,
        0, NULL, OPEN_EXISTING, 0, NULL);
    if (hPipe == INVALID_HANDLE_VALUE) return NULL;

    // 设置管道为消息模式读取
    DWORD mode = PIPE_READMODE_BYTE;
    SetNamedPipeHandleState(hPipe, &mode, NULL, NULL);

    // 写入请求
    DWORD written;
    if (!WriteFile(hPipe, data, (DWORD)data_len, &written, NULL)) {
        CloseHandle(hPipe);
        return NULL;
    }

    // 读取响应
    char *buf = NULL;
    DWORD total = 0, chunk = 0;
    char tmp[8192];
    while (ReadFile(hPipe, tmp, sizeof(tmp), &chunk, NULL) && chunk > 0) {
        buf = (char *)realloc(buf, total + chunk + 1);
        memcpy(buf + total, tmp, chunk);
        total += chunk;
    }
    CloseHandle(hPipe);

    if (buf) {
        buf[total] = '\0';
        if (out_len) *out_len = total;
    }
    return buf;
}

// http.request(method, url, body, headers) -> code, body
// 通过命名管道发送，格式：JSON {"path":"/candidates","method":"POST","body":"...","headers":{}}
static int l_request(lua_State *L) {
    if (!resolve_lua_api()) { pL_pushnil(L); pL_pushstring(L, "api not resolved"); return 2; }

    const char *method = lua_tostring(L, 1);
    const char *url = lua_tostring(L, 2);
    if (!method || !url) { pL_pushnil(L); pL_pushstring(L, "args required"); return 2; }

    // 从 URL 提取 path
    const char *path = url;
    const char *p = strstr(url, "://");
    if (p) {
        p = strchr(p + 3, '/');
        if (p) path = p;
    }

    const char *body = NULL;
    size_t body_len = 0;
    if (pL_gettop(L) >= 3 && lua_isstring(L, 3)) {
        body = pL_tolstring(L, 3, &body_len);
    }

    // 构建请求 JSON（简单拼接，避免依赖 JSON 库）
    // 格式：METHOD PATH\nBODY
    size_t req_len = strlen(method) + 1 + strlen(path) + 1 + body_len;
    char *req = (char *)malloc(req_len + 1);
    int hdr_len = sprintf(req, "%s %s\n", method, path);
    if (body && body_len > 0) {
        memcpy(req + hdr_len, body, body_len);
    }
    req_len = hdr_len + (body ? body_len : 0);

    size_t resp_len = 0;
    char *resp = pipe_request(req, req_len, &resp_len);
    free(req);

    if (!resp) {
        pL_pushnil(L);
        pL_pushstring(L, "pipe connect failed");
        return 2;
    }

    // 响应格式：STATUS_CODE\nBODY
    char *nl = strchr(resp, '\n');
    if (nl) {
        *nl = '\0';
        int code = atoi(resp);
        char *rbody = nl + 1;
        size_t rbody_len = resp_len - (rbody - resp);
        pL_pushinteger(L, code);
        pL_pushlstring(L, rbody, rbody_len);
    } else {
        pL_pushnil(L);
        pL_pushlstring(L, resp, resp_len);
    }
    free(resp);
    return 2;
}

// http.async_request — fire and forget via pipe
static int l_async_request(lua_State *L) {
    if (!resolve_lua_api()) { pL_pushboolean(L, 0); return 1; }

    const char *method = lua_tostring(L, 1);
    const char *url = lua_tostring(L, 2);
    if (!method || !url) { pL_pushboolean(L, 0); return 1; }

    const char *path = url;
    const char *p = strstr(url, "://");
    if (p) { p = strchr(p + 3, '/'); if (p) path = p; }

    const char *body = NULL;
    size_t body_len = 0;
    if (pL_gettop(L) >= 3 && lua_isstring(L, 3)) {
        body = pL_tolstring(L, 3, &body_len);
    }

    size_t req_len = strlen(method) + 1 + strlen(path) + 1 + body_len;
    char *req = (char *)malloc(req_len + 1);
    int hdr_len = sprintf(req, "%s %s\n", method, path);
    if (body && body_len > 0) memcpy(req + hdr_len, body, body_len);
    req_len = hdr_len + (body ? body_len : 0);

    // 尝试连接管道，写入后立即关闭（不等响应）
    HANDLE hPipe = CreateFileA(PIPE_NAME, GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (hPipe != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(hPipe, req, (DWORD)req_len, &written, NULL);
        CloseHandle(hPipe);
    }
    free(req);

    pL_pushboolean(L, 1);
    return 1;
}

__declspec(dllexport) int luaopen_http(lua_State *L) {
    if (!resolve_lua_api()) return 0;
    lua_newtable(L);
    lua_pushcfunction(L, l_request);
    pL_setfield(L, -2, "request");
    lua_pushcfunction(L, l_async_request);
    pL_setfield(L, -2, "async_request");
    return 1;
}
