local function get_dir()
    local info = debug.getinfo(1, "S")
    return info.source:match("@(.+[\\/])") or ""
end
package.cpath = get_dir() .. "?.dll;" .. package.cpath

local ok, http = pcall(require, "http")
if not ok then
    local f = io.open((os.getenv("TEMP") or ".") .. "\\lime_debug.log", "a")
    if f then f:write("http.dll fail: " .. tostring(http) .. "\n"); f:close() end
end

local function fetch_text(url, op)
    if not ok then return nil, "no dll" end
    local method = op.method or "GET"
    if op.async and http.async_request then
        http.async_request(method, url, op.source, op.headers)
        return 200, ""
    end
    local code, body = http.request(method, url, op.source, op.headers)
    if code then return code, body
    else return nil, body or "fail" end
end

return fetch_text
