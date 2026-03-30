local json = require("json")
local fetch_text = require("fetch_text")

local key = "GG5MREnciQt17G2GwKxK8LldZIRkSVkDayO8maQbQPY"

local headers = {
  Authorization = 'Bearer ' .. key,
  ['content-Type'] = 'application/json'
}

local base_url = "http://127.0.0.1:5000"

local translator = {}
local context_initialized = false

function translator.init(env)
  context_initialized = false
  env.notifier = env.engine.context.commit_notifier:connect(function(ctx)
    local commit = ctx.commit_history:back()
    if commit then
      -- 同步 commit，确保上下文在下次 candidates 前更新
      fetch_text(base_url .. "/commit", {
        headers = headers,
        method = "POST",
        source = json.encode({
          text = commit.text,
          update = true,
          new = true
        })
      })
    end
  end)
end

function translator.fini(env)
  env.notifier:disconnect()
  context_initialized = false
  collectgarbage()
end

function translator.func(input, seg, env)
  local ctx = env.engine.context
  local preedit = ctx:get_preedit().text
  if preedit ~= '' then
    local had_select_text = string.sub(preedit, 0, string.len(preedit) - (seg._end - seg.start))
    if had_select_text ~= '' then
      -- 中间 commit 可以异步（不影响最终上屏的 commit）
      fetch_text(base_url .. "/commit", {
        headers = headers,
        method = "POST",
        source = json.encode({
          text = had_select_text,
          update = true,
          new = false
        }),
        async = true
      })
    end
  end

  -- 首次输入时读取输入框上下文
  if not context_initialized then
    local http = package.loaded["http"]
    if http and http.get_context then
      local ok2, surrounding = pcall(http.get_context, "200")
      if ok2 and surrounding and #surrounding > 0 then
        context_initialized = true
        fetch_text(base_url .. "/commit", {
          headers = headers,
          method = "POST",
          source = json.encode({
            text = surrounding,
            update = true,
            new = true
          })
        })
      end
    end
  end

  local code, reply = fetch_text(base_url .. "/candidates", {
    headers = headers,
    method = "POST",
    source = json.encode({ keys = input })
  })

  local ok2, j = pcall(json.decode, reply)
  if code == 200 and ok2 and j and j.candidates then
    for i, v in ipairs(j.candidates) do
      local word = string.gsub(v['word'], "'", " ")
      local cand_end = seg.start + v['consumedkeys']
      if cand_end > seg._end then cand_end = seg._end end
      local c = Candidate("", seg.start, cand_end, word, "⚡")
      c.quality = 2
      c.preedit = v["preedit"]
      yield(c)
    end
  end
end

return { translator = translator }
