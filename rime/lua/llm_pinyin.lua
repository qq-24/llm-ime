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
local cached_input = ""
local cached_candidates = nil

function translator.init(env)
  context_initialized = false
  cached_input = ""
  cached_candidates = nil
  env.notifier = env.engine.context.commit_notifier:connect(function(ctx)
    local commit = ctx.commit_history:back()
    if commit then
      -- P2: async commit, no blocking on key-up
      fetch_text(base_url .. "/commit", {
        headers = headers,
        method = "POST",
        source = json.encode({
          text = commit.text,
          update = true,
          new = true
        }),
        async = true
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
  -- P2: removed had_select_text commit (commit_notifier already handles it)

  -- first keystroke: read surrounding text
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
          }),
          async = true
        })
      end
    end
  end

  -- cache hit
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
