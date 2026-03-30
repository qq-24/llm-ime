local function get_dir()
    local info = debug.getinfo(1, "S")
    return info.source:match("@(.+[\\/])") or ""
end

package.cpath = get_dir() .. "?.dll;" .. package.cpath

local ok, http = pcall(require, "http")
if not ok then
    local f = io.open((os.getenv("TEMP") or ".") .. "\\lime_debug.log", "a")
    if f then f:write("http.dll 加载失败: " .. tostring(http) .. "\n"); f:close() end
end

local function fetch_text(url, op)
    if not ok then return nil, "http.dll not loaded" end
    local method = op.method or "GET"

    -- 异步模式：发出请求后立即返回，不等结果
    if op.async and http.async_request then
        http.async_request(method, url, op.source, op.headers)
        return 200, ""
    end

    local code, body = http.request(method, url, op.source, op.headers)
    if code then
        return code, body
    else
        return nil, body or "request failed"
    end
end

return fetch_text
