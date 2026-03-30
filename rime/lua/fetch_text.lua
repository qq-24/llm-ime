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

---使用 silent_http.exe 发送HTTP请求（GUI subsystem，不弹窗）
---@param url string 请求的URL
---@param op table 请求选项 {method, headers, source}
---@return integer? status_code
---@return string|nil response_body
local function fetch_text(url, op)
    local method = op.method or "GET"
    local tmpout = os.tmpname()
    local tmpbody = "-"

    -- 请求体写入临时文件（避免命令行双引号问题）
    if op.source then
        tmpbody = os.tmpname()
        local bf = io.open(tmpbody, "w")
        if bf then
            bf:write(op.source)
            bf:close()
        end
    end

    -- 构建命令行
    local parts = {
        '"' .. exe_path .. '"',
        method,
        url,
        tmpout,
        tmpbody,
    }

    if op.headers then
        for k, v in pairs(op.headers) do
            -- header 值中不含空格问题：用引号包裹整个 k:v
            table.insert(parts, '"' .. k .. ':' .. v .. '"')
        end
    end

    local command = table.concat(parts, " ")
    local handle = io.popen(command)
    if handle then
        handle:read("*a")
        handle:close()
    end

    -- 清理 body 临时文件
    if tmpbody ~= "-" then
        os.remove(tmpbody)
    end

    -- 读取响应
    local f = io.open(tmpout, "r")
    if not f then
        return nil, "无法读取响应"
    end
    local output = f:read("*a")
    f:close()
    os.remove(tmpout)

    -- 解析：最后一行是状态码
    local last_newline = output:find("\n[0-9]+%s*$")
    if last_newline then
        local body = output:sub(1, last_newline - 1)
        -- 去掉 UTF-8 BOM
        if body:sub(1, 3) == "\xEF\xBB\xBF" then
            body = body:sub(4)
        end
        local code = tonumber(output:sub(last_newline + 1):match("%d+"))
        if code and code > 0 then
            return code, body
        end
    end

    return nil, "请求失败: " .. output
end

return fetch_text
