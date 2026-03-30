---@alias HttpMethod '"GET"'|'"POST"'|'"PUT"'|'"DELETE"'|'"PATCH"'|'"HEAD"'|'"OPTIONS"'

---@class FetchOptions
---@field method? HttpMethod HTTP请求方法，默认为"GET"
---@field headers? table<string, string> 请求头，键值对形式
---@field source? string 请求体内容

---使用 PowerShell 发送HTTP请求（避免 Windows 上 curl 弹黑窗口）
---@param url string 请求的URL
---@param op FetchOptions 请求选项
---@return integer? status_code HTTP状态码，失败时为nil
---@return string|nil response_body 响应体字符串，失败时为错误信息
local function fetch_text(url, op)
    local method = op.method or "GET"

    local ps_parts = {
        "try{",
        "$h=@{",
    }

    if op.headers then
        for k, v in pairs(op.headers) do
            table.insert(ps_parts, string.format("'%s'='%s';", k, v))
        end
    end

    table.insert(ps_parts, "}")

    local body_param = ""
    if op.source then
        local escaped = op.source:gsub("'", "''")
        body_param = string.format("-Body '%s' -ContentType 'application/json'", escaped)
    end

    table.insert(ps_parts, string.format(
        "$r=Invoke-WebRequest -Uri '%s' -Method %s -Headers $h %s -UseBasicParsing",
        url, method, body_param
    ))
    table.insert(ps_parts, "Write-Output $r.Content")
    table.insert(ps_parts, "Write-Output ('STATUS:'+$r.StatusCode)")
    table.insert(ps_parts, "}catch{Write-Output 'ERROR';Write-Output ('STATUS:0')}")

    local ps_cmd = table.concat(ps_parts, ";")
    local command = string.format(
        'powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -Command "%s"',
        ps_cmd
    )

    local handle = io.popen(command)
    if not handle then
        return nil, "无法执行命令"
    end

    local output = handle:read("*a")
    handle:close()

    local status_line = output:match("STATUS:(%d+)%s*$")
    local status_code = tonumber(status_line)
    local body = output:gsub("STATUS:%d+%s*$", ""):gsub("%s+$", "")

    if status_code and status_code > 0 then
        return status_code, body
    else
        return nil, "请求失败: " .. output
    end
end

return fetch_text
