---@alias HttpMethod '"GET"'|'"POST"'|'"PUT"'|'"DELETE"'|'"PATCH"'|'"HEAD"'|'"OPTIONS"'

---@class FetchOptions
---@field method? HttpMethod HTTP请求方法，默认为"GET"
---@field headers? table<string, string> 请求头，键值对形式
---@field source? string 请求体内容

-- 获取 silent_curl.vbs 的路径（与本文件同目录）
local function get_vbs_path()
    local info = debug.getinfo(1, "S")
    local dir = info.source:match("@(.+[\\/])")
    if dir then
        return dir .. "silent_curl.vbs"
    end
    return "silent_curl.vbs"
end

local vbs_path = get_vbs_path()

---使用curl发送HTTP请求（通过 VBS 隐藏窗口）
---@param url string 请求的URL
---@param op FetchOptions 请求选项
---@return integer? status_code HTTP状态码，失败时为nil
---@return string|nil response_body 响应体字符串，失败时为错误信息
local function fetch_text(url, op)
    local command = string.format('curl -s -w "\\n%%{http_code}" --request %s --url "%s"',
        op.method or "GET", url)

    if op.headers then
        for k, v in pairs(op.headers) do
            command = command .. string.format(' --header "%s: %s"', k, v)
        end
    end

    if op.source then
        command = command .. string.format(' --data "%s"', op.source:gsub('"', '\\"'))
    end

    -- 用临时文件接收 curl 输出
    local tmpfile = os.tmpname() .. ".txt"

    -- 通过 VBS 隐藏窗口执行 curl
    local vbs_cmd = string.format(
        'cscript //nologo "%s" "%s" "%s"',
        vbs_path,
        command:gsub('"', '""'),
        tmpfile
    )
    os.execute(vbs_cmd)

    -- 读取临时文件
    local f = io.open(tmpfile, "r")
    if not f then
        return nil, "无法读取响应"
    end
    local output = f:read("*a")
    f:close()
    os.remove(tmpfile)

    -- 解析输出，分离响应体和状态码
    local last_newline = output:find("\n[0-9][0-9][0-9]%s*$")
    if last_newline then
        local response_body = output:sub(1, last_newline - 1)
        local status_code = tonumber(output:sub(last_newline + 1):match("%d+"))
        return status_code, response_body
    else
        return nil, "无效的响应格式"
    end
end

return fetch_text
