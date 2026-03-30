---@alias HttpMethod '"GET"'|'"POST"'|'"PUT"'|'"DELETE"'|'"PATCH"'|'"HEAD"'|'"OPTIONS"'

---@class FetchOptions
---@field method? HttpMethod HTTP请求方法，默认为"GET"
---@field headers? table<string, string> 请求头，键值对形式
---@field source? string 请求体内容

-- 获取 silent_http.exe 的路径（与本文件同目录）
local function get_exe_path()
    local info = debug.getinfo(1, "S")
    local dir = info.source:match("@(.+[\\/])")
    if dir then
        return dir .. "silent_http.exe"
    end
    return "silent_http.exe"
end

local exe_path = get_exe_path()

---使用 silent_http.exe 发送HTTP请求（GUI subsystem，完全不弹窗）
---@param url string 请求的URL
---@param op FetchOptions 请求选项
---@return integer? status_code HTTP状态码，失败时为nil
---@return string|nil response_body 响应体字符串，失败时为错误信息
local function fetch_text(url, op)
    local method = op.method or "GET"
    local tmpfile = os.tmpname() .. ".txt"

    -- 构建命令: silent_http.exe METHOD URL OUTFILE [BODY] [HEADERS...]
    local parts = {
        string.format('"%s"', exe_path),
        method,
        string.format('"%s"', url),
        string.format('"%s"', tmpfile),
    }

    if op.source then
        table.insert(parts, string.format('"%s"', op.source:gsub('"', '\\"')))
    end

    if op.headers then
        for k, v in pairs(op.headers) do
            table.insert(parts, string.format('"%s:%s"', k, v))
        end
    end

    local command = table.concat(parts, " ")

    -- silent_http.exe 是 GUI subsystem，io.popen 不会弹窗
    local handle = io.popen(command)
    if handle then
        handle:read("*a")
        handle:close()
    end

    -- 读取临时文件
    local f = io.open(tmpfile, "r")
    if not f then
        return nil, "无法读取响应"
    end
    local output = f:read("*a")
    f:close()
    os.remove(tmpfile)

    -- 解析：最后一行是状态码
    local last_newline = output:find("\n[0-9]+%s*$")
    if last_newline then
        local response_body = output:sub(1, last_newline - 1)
        local status_code = tonumber(output:sub(last_newline + 1):match("%d+"))
        if status_code and status_code > 0 then
            return status_code, response_body
        end
    end

    return nil, "请求失败: " .. output
end

return fetch_text
