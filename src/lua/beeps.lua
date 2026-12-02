-- A face's beeps (loader 2.78.0): rq.scene.beeps and rq.SceneTextOpts.beeps.
--
-- While a line's letters come in, the game plays two sounds in turn for the letters inside quotes
-- and brackets, at most one per wait, unless Config's message speed is at its fastest
-- (T_MessageSound::play). Each line's frame makes them: _メッセージ_枠表示 calls
-- メッセージ効果音_準備(frame, face), which asks メッセージ効果音番号(face, ref wait1, ref wait2), a
-- switch on the face's CG number (143 faces with a sound of their own, the others 901 at 70 ms),
-- and makes g_sMessageSound with that sound and the next one (T_MessageSound@create; a sound under 1
-- or a wait under 0 makes none). Its waits are references, which a hook cannot write, so the answer
-- is given one step up: a before hook on メッセージ効果音_準備, placed by the first beeps a mod gives
-- (rq.scene.beeps, or a line's beeps), either hands it another face's number or skips it and makes
-- g_sMessageSound itself (create with the mod's sounds and waits, or delete for none).
--
-- The faces' beeps are kept while the game runs, the last mod's call for a face winning; a line's
-- own beeps are held while its frame opens (scene.say and scene.think below). A sound number may be
-- a mod's file from rq.sound.add (900000 and up), which the game plays as its own.
--
-- It returns its parser, for scene_file.lua's cast entries.

local rq, priv = ...
local scene = rq.scene
local hook, method = rq.ain.hook, rq.ain.method

local MS = { "g_sMessageSound" }
local MAX_WAIT = 2000
local DEFAULT_WAIT = 70
local INT_MAX = 2147483647

local faces = {}  -- a face's CG number -> { v = its beeps as parse gives them, mod = the mod's id }
local line        -- a line's own beeps, while its frame opens
local hooked, warned

local function is_int(v)
  return math.type(v) == "integer"
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or "?"
end

-- A face of the game's: a CG of its own (or one a mod replaced), not a mod's own picture.
local function game_face(n)
  local ok, info = pcall(rq.image.info, n)
  return ok and type(info) == "table" and info.exists == true and (not info.mod or info.replaced == true)
end

-- The beeps as the hook gives them: { face = n } (that game face's), { none = true }, or
-- { s1, w1, s2, w2 } (T_MessageSound@create's); nil and why when they cannot be.
local function parse(v)
  if v == false then return { none = true } end
  if is_int(v) then
    if v < 1 or v > INT_MAX or not game_face(v) then
      return nil, ("%s is not a face of the game's: a game face's CG number gives that face's beeps"):format(v)
    end
    return { face = v }
  end
  if type(v) ~= "table" then
    return nil, "expected a game face's number, false, or { sounds = { a, b }, wait = ms }"
  end
  for k in pairs(v) do
    if k ~= "sounds" and k ~= "wait" then
      return nil, "beeps have no field " .. tostring(k) .. ": sounds and wait"
    end
  end
  local s = v.sounds
  if type(s) ~= "table" or s[1] == nil or s[3] ~= nil or #s > 2 then
    return nil, "sounds: expected one or two sound numbers, played in turn"
  end
  for i = 1, #s do
    local n = s[i]
    if not is_int(n) or n < 1 or n > INT_MAX then
      return nil, ("sounds[%d]: expected a sound number, 1 or more"):format(i)
    end
    if not priv.sound_exists(n) then
      return nil, ("sounds[%d]: %d is not a sound the game has (a game sound number, or one from rq.sound.add)")
        :format(i, n)
    end
  end
  local w = v.wait
  if w == nil then w = DEFAULT_WAIT end
  local w1, w2 = w, w
  if type(w) == "table" then
    if w[1] == nil or w[3] ~= nil or #w > 2 then
      return nil, "wait: expected ms, or one for each sound"
    end
    w1, w2 = w[1], w[2] == nil and w[1] or w[2]
  end
  for _, x in ipairs({ w1, w2 }) do
    if not is_int(x) or x < 0 or x > MAX_WAIT then
      return nil, "wait: expected ms, a whole number from 0 to " .. MAX_WAIT
    end
  end
  return { s1 = s[1], w1 = w1, s2 = s[2] or s[1], w2 = w2 }
end

-- メッセージ効果音_準備(frame, face): a line's own beeps first, then its face's.
local function on_prepare(h)
  local face = h.args[2]
  local e = line
  if not e and is_int(face) then
    local f = faces[face]
    e = f and f.v
  end
  if not e then return end
  if e.face then
    h.args[2] = e.face
    return
  end
  h.skip = true
  local ok, why
  if e.none then
    ok, why = pcall(method, MS, "T_MessageSound@delete")
  else
    ok, why = pcall(method, MS, "T_MessageSound@create", e.s1, e.w1, e.s2, e.w2)
  end
  if not ok and not warned then
    warned = true
    rq.log("beeps: " .. tostring(why))
  end
end

local function need_hook()
  if hooked then return end
  hooked = true
  hook("メッセージ効果音_準備", { before = on_prepare })
end

function scene.beeps(face, beeps)
  if not is_int(face) or face < 1 or face > INT_MAX then
    error("rq.scene.beeps: expected a face's CG number, 1 or more", 2)
  end
  local mod = mod_id()
  local old = faces[face]
  local v
  if beeps ~= nil then
    local why
    v, why = parse(beeps)
    if not v then error("rq.scene.beeps: " .. why, 2) end
  end
  if old and old.mod ~= mod then
    rq.log(("rq.scene.beeps: face %d's beeps from %s in the place of %s's"):format(face, mod, old.mod))
  end
  if v == nil then
    faces[face] = nil
    return
  end
  faces[face] = { v = v, mod = mod }
  need_hook()
end

-- A line's own beeps (rq.SceneTextOpts.beeps), held while say or think opens its frame.
for _, name in ipairs({ "say", "think" }) do
  local c_fn = scene[name]
  scene[name] = function(face, text, o)
    if type(o) ~= "table" or o.beeps == nil then return c_fn(face, text, o) end
    local v, why = parse(o.beeps)
    if not v then error("rq.scene." .. name .. ": beeps: " .. why, 2) end
    need_hook()
    local outer = line
    line = v
    local ok, err = pcall(c_fn, face, text, o)
    line = outer
    if not ok then error(err, 0) end
  end
end

return { parse = parse }
