// http.c — Lua 5.4 C 扩展，用 raw Winsock 发 HTTP 请求
// 不用 WinHTTP（会被 TUN 代理拦截），直接 TCP socket
// 编译: x86_64-w64-mingw32-gcc -shared -O2 -o http.dll http.c -lws2_32

#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#pragma comment(lib, "ws2_32.lib")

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
static int wsa_init = 0;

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

static void ensure_wsa(void) {
    if (!wsa_init) {
        WSADATA wsa;
        WSAStartup(MAKEWORD(2,2), &wsa);
        wsa_init = 1;
    }
}

// Raw TCP HTTP request to 127.0.0.1:port
static int raw_http(int port, const char *method, const char *path,
                    const char *body, size_t body_len,
                    const char *headers_str,
                    int *out_status, char **out_body, size_t *out_body_len) {
    ensure_wsa();

    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) return 0;

    // 设置超时 10 秒
    DWORD timeout = 10000;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (char*)&timeout, sizeof(timeout));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, (char*)&timeout, sizeof(timeout));

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_port = htons((u_short)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // 127.0.0.1

    if (connect(sock, (struct sockaddr*)&addr, sizeof(addr)) != 0) {
        closesocket(sock);
        return 0;
    }

    // 构建 HTTP 请求
    char req_header[4096];
    int hlen = snprintf(req_header, sizeof(req_header),
        "%s %s HTTP/1.1\r\n"
        "Host: 127.0.0.1:%d\r\n"
        "Content-Length: %d\r\n"
        "%s"
        "Connection: close\r\n"
        "\r\n",
        method, path, port, (int)body_len,
        headers_str ? headers_str : "");

    send(sock, req_header, hlen, 0);
    if (body && body_len > 0) {
        send(sock, body, (int)body_len, 0);
    }

    // 读取响应
    char *resp = NULL;
    size_t resp_len = 0;
    char buf[8192];
    int n;
    while ((n = recv(sock, buf, sizeof(buf), 0)) > 0) {
        resp = (char*)realloc(resp, resp_len + n + 1);
        memcpy(resp + resp_len, buf, n);
        resp_len += n;
    }
    closesocket(sock);

    if (!resp) return 0;
    resp[resp_len] = '\0';

    // 解析 HTTP 响应
    char *hdr_end = strstr(resp, "\r\n\r\n");
    if (!hdr_end) { free(resp); return 0; }

    // 状态码
    if (resp_len > 12 && resp[0]=='H') {
        *out_status = atoi(resp + 9);
    }

    char *body_start = hdr_end + 4;
    size_t blen = resp_len - (body_start - resp);
    *out_body = (char*)malloc(blen + 1);
    memcpy(*out_body, body_start, blen);
    (*out_body)[blen] = '\0';
    *out_body_len = blen;
    free(resp);
    return 1;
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
        if (k && v) pos += snprintf(buf+pos, sizeof(buf)-pos, "%s: %s\r\n", k, v);
        lua_pop(L, 1);
    }
    return pos > 0 ? _strdup(buf) : NULL;
}

// http.request(method, url, body, headers) -> code, body
static int l_request(lua_State *L) {
    if (!resolve_lua_api()) { pL_pushnil(L); pL_pushstring(L, "api fail"); return 2; }
    const char *method = lua_tostring(L, 1);
    const char *url = lua_tostring(L, 2);
    if (!method || !url) { pL_pushnil(L); pL_pushstring(L, "args"); return 2; }

    // 解析 port 和 path
    int port = 5000;
    const char *path = "/";
    const char *p = strstr(url, "://");
    if (p) {
        p += 3;
        const char *colon = strchr(p, ':');
        const char *slash = strchr(p, '/');
        if (colon && (!slash || colon < slash)) {
            port = atoi(colon + 1);
        }
        if (slash) path = slash;
    }

    const char *body = NULL; size_t body_len = 0;
    if (pL_gettop(L) >= 3 && lua_isstring(L, 3))
        body = pL_tolstring(L, 3, &body_len);
    char *hdrs = (pL_gettop(L) >= 4) ? build_headers(L, 4) : NULL;

    int status = 0;
    char *resp_body = NULL;
    size_t resp_len = 0;

    int ok = raw_http(port, method, path, body, body_len, hdrs, &status, &resp_body, &resp_len);
    free(hdrs);

    if (!ok || status == 0) {
        pL_pushnil(L);
        pL_pushstring(L, "connect failed");
        free(resp_body);
        return 2;
    }

    pL_pushinteger(L, status);
    if (resp_body) {
        pL_pushlstring(L, resp_body, resp_len);
        free(resp_body);
    } else {
        pL_pushstring(L, "");
    }
    return 2;
}

// http.async_request — fire and forget
typedef struct { int port; char *method; char *path; char *body; size_t body_len; char *hdrs; } AsyncReq;
static DWORD WINAPI async_thread(LPVOID param) {
    AsyncReq *r = (AsyncReq*)param;
    int status; char *resp; size_t rlen;
    raw_http(r->port, r->method, r->path, r->body, r->body_len, r->hdrs, &status, &resp, &rlen);
    free(resp); free(r->method); free(r->path); free(r->body); free(r->hdrs); free(r);
    return 0;
}

static int l_async_request(lua_State *L) {
    if (!resolve_lua_api()) { pL_pushboolean(L, 0); return 1; }
    const char *method = lua_tostring(L, 1);
    const char *url = lua_tostring(L, 2);
    if (!method || !url) { pL_pushboolean(L, 0); return 1; }

    int port = 5000;
    const char *path = "/";
    const char *p = strstr(url, "://");
    if (p) { p+=3; const char *c=strchr(p,':'); const char *s=strchr(p,'/');
        if(c&&(!s||c<s)) port=atoi(c+1); if(s) path=s; }

    const char *body = NULL; size_t body_len = 0;
    if (pL_gettop(L) >= 3 && lua_isstring(L, 3))
        body = pL_tolstring(L, 3, &body_len);
    char *hdrs = (pL_gettop(L) >= 4) ? build_headers(L, 4) : NULL;

    AsyncReq *r = (AsyncReq*)calloc(1, sizeof(AsyncReq));
    r->port = port;
    r->method = _strdup(method);
    r->path = _strdup(path);
    if (body) { r->body = (char*)malloc(body_len+1); memcpy(r->body,body,body_len); r->body[body_len]=0; r->body_len=body_len; }
    r->hdrs = hdrs;

    HANDLE h = CreateThread(NULL, 0, async_thread, r, 0, NULL);
    if (h) CloseHandle(h);
    pL_pushboolean(L, h ? 1 : 0);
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
