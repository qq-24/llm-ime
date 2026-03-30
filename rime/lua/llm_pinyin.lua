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
local last_call_time = 0
local cached_input = ""
local cached_candidates = nil

function translator.init(env)
  context_initialized = false
  cached_input = ""
  cached_candidates = nil
  last_call_time = 0
  env.notifier = env.engine.context.commit_notifier:connect(function(ctx)
    local commit = ctx.commit_history:back()
    if commit then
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
  cached_input = ""
  cached_candidates = nil
  collectgarbage()
end

function translator.func(input, seg, env)
  local now = os.clock()
  local dt = (now - last_call_time) * 1000 -- ms
  last_call_time = now

  local ctx = env.engine.context
  local preedit = ctx:get_preedit().text
  if preedit ~= '' then
    local had_select_text = string.sub(preedit, 0, string.len(preedit) - (seg._end - seg.start))
    if had_select_text ~= '' then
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

  -- 快速输入时（< 300ms 间隔）跳过 LLM，让 luna_pinyin 词典兜底
  if dt < 300 and dt > 0 then
    return
  end

  -- 缓存命中
  if cached_candidates and cached_input == input then
    for i, v in ipairs(cached_candidates) do
      local word = string.gsub(v['word'], "'", " ")
      local cand_end = seg.start + v['consumedkeys']
      if cand_end > seg._end then cand_end = seg._end end
      local c = Candidate("", seg.start, cand_end, word, "\xe2\x9a\xa1")
      c.quality = 2
      c.preedit = v["preedit"]
      yield(c)
    end
    return
  end

  -- 同步请求 LLM
  local code, reply = fetch_text(base_url .. "/candidates", {
    headers = headers,
    method = "POST",
    source = json.encode({ keys = input })
  })

  local ok2, j = pcall(json.decode, reply)
  if code == 200 and ok2 and j and j.candidates then
    cached_input = input
    cached_candidates = j.candidates
    for i, v in ipairs(j.candidates) do
      local word = string.gsub(v['word'], "'", " ")
      local cand_end = seg.start + v['consumedkeys']
      if cand_end > seg._end then cand_end = seg._end end
      local c = Candidate("", seg.start, cand_end, word, "\xe2\x9a\xa1")
      c.quality = 2
      c.preedit = v["preedit"]
      yield(c)
    end
  end
end

return { translator = translator }
