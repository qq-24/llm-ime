local json = require("json")
local fetch_text = require("fetch_text")

local key = "GG5MREnciQt17G2GwKxK8LldZIRkSVkDayO8maQbQPY"

local headers = {
  Authorization = 'Bearer ' .. key,
  ['content-Type'] = 'application/json'
}

local base_url = "http://127.0.0.1:5000"

local translator = {}

function translator.init(env)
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
        }),
        async = true
      })
    end
  end)
end

function translator.fini(env)
  env.notifier:disconnect()
  collectgarbage()
end

function translator.func(input, seg, env)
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
      local c = Candidate("", seg.start, cand_end, word, "")
      c.quality = 2
      c.preedit = v["preedit"]
      yield(c)
    end
  end
end

return { translator = translator }
