-- The scene file's checker (loader 2.61.0, split from scene_file.lua): the rules of a scene file,
-- in plain Lua with no call into the game, so a program that writes scene files can check them with
-- the loader's own rules. It returns a table: check(doc, env) and the names the rules know.
--
-- doc is the file as read_json gives it: a JSON object or array is a table, an array's metatable is
-- ARRAY and null is NULL (both below). env holds what the file is checked against, each one optional
-- (left out, that check is skipped):
--   from          a label's name or a step's place ("steps[4]", "steps[2].choice[0].steps[1]") to
--                 start at
--   functions     the mod's functions by name (rq.scene.functions); a name missing is a problem
--   find_game     find_game(kind, v): the game's number for a quest, chara, item or (2.82.0)
--                 monster, or nil and why
--   save_loaded   save_loaded(): true when a save is loaded (a mod's quest has a number only then)
--   file_exists   file_exists(path): true when a picture's or a sound's file is in the mod's folder
-- check gives c: c.problems ("place: what" texts, none when the file is good), and for the runner
-- c.kind (a step's or condition's kind by its table), c.place (a step's place), c.at (the step at a
-- place), c.trail (where a step sits, as { list, i } pairs from the file's steps down), c.labels
-- (name -> { trail, place }) and c.cast.

local FORMAT = 1 -- the newest format this loader reads; it reads every older one
local NULL = setmetatable({}, { __name = "json null", __tostring = function() return "null" end })
local ARRAY = { __name = "json array" }
local NAME = "^[%a_][%w_]*$"
local EXT = { png = true, PNG = true, jpg = true, JPG = true, jpeg = true, JPEG = true,
  webp = true, WEBP = true, gif = true, GIF = true }
-- A sound's file (2.78.0), as rq.sound.add reads it.
local SOUND_EXT = { wav = true, ogg = true, flac = true, opus = true, mp3 = true }
local MAX_WAIT = 2000 -- a beep's wait, in ms

---- helpers ----

local function is_array(v) return type(v) == "table" and getmetatable(v) == ARRAY end
local function is_object(v) return type(v) == "table" and getmetatable(v) == nil end
local function is_int(v) return math.type(v) == "integer" end
local function is_name(v) return type(v) == "string" and v:find(NAME) ~= nil end
local function unnull(v) if v == NULL then return nil end return v end
local function quote(s) return '"' .. tostring(s) .. '"' end

-- A path in the mod's folder (not absolute, no "..", no ":"): a picture's of a kind rq.image reads,
-- or a sound's of a kind rq.sound.add reads (2.78.0).
local function in_mod(v)
  return type(v) == "string" and not v:find("^[/\\]") and not v:find("..", 1, true)
    and not v:find(":", 1, true)
end
local function is_path(v)
  if not in_mod(v) then return false end
  local ext = v:match("%.(%w+)$")
  return ext ~= nil and EXT[ext] == true
end
local function is_sound_path(v)
  if not in_mod(v) then return false end
  local ext = v:match("%.(%w+)$")
  return ext ~= nil and SOUND_EXT[ext:lower()] == true
end

local function keys_of(t)
  local ks = {}
  for k in pairs(t) do ks[#ks + 1] = k end
  table.sort(ks, function(a, b) return tostring(a) < tostring(b) end)
  return ks
end

local function quoted_list(ks)
  local q = {}
  for i, k in ipairs(ks) do q[i] = quote(k) end
  return table.concat(q, ", ")
end

-- A step's place as the checks name it: steps[k], then any of .then[k], .else[k] and
-- .choice[r].steps[k], counted from 0.
local function is_place(v)
  if type(v) ~= "string" then return false end
  local rest = v:match("^steps%[%d+%](.*)$")
  while rest and rest ~= "" do
    rest = rest:match("^%.then%[%d+%](.*)$") or rest:match("^%.else%[%d+%](.*)$")
      or rest:match("^%.choice%[%d+%]%.steps%[%d+%](.*)$")
  end
  return rest == ""
end

---- the checks ----

local function add(c, place, msg)
  c.problems[#c.problems + 1] = place == "" and msg or (place .. ": " .. msg)
end

-- The simple types: nil when v fits, else what was expected.
local CHECK = {}
function CHECK.on(v) if v ~= true then return "expected true" end end
function CHECK.bool(v) if type(v) ~= "boolean" then return "expected true or false" end end
function CHECK.str(v) if type(v) ~= "string" then return "expected a text" end end
function CHECK.flag(v)
  if type(v) ~= "string" or v == "" then return "expected an event flag's name (a text)" end
end
function CHECK.nonempty(v)
  if type(v) ~= "string" or v == "" then return "expected a text that is not empty" end
end
function CHECK.int(v) if not is_int(v) then return "expected a whole number" end end
function CHECK.uint(v)
  if not is_int(v) or v < 0 then return "expected a whole number, 0 or more" end
end
function CHECK.speed(v)
  if not is_int(v) or v < -1 then return "expected a whole number, -1 or more" end
end
function CHECK.color(v)
  if not is_int(v) or v < 0 or v > 255 then return "expected a whole number from 0 to 255" end
end
function CHECK.chance(v)
  if not is_int(v) or v < 0 or v > 100 then return "expected a whole number from 0 to 100" end
end
function CHECK.number(v) if type(v) ~= "number" then return "expected a number" end end
function CHECK.name(v)
  if not is_name(v) then return "expected a name: letters, digits and _, not starting with a digit" end
end
function CHECK.value(v)
  local t = type(v)
  if not (t == "string" or t == "number" or t == "boolean" or v == NULL) then
    return "expected a text, a number, true, false or null"
  end
end

local COMPLEX = {}
local check_steps, check_cond

local function check_value(c, typ, v, place, trail)
  local simple = CHECK[typ]
  if simple then
    local m = simple(v)
    if m then add(c, place, m) end
    return
  end
  COMPLEX[typ](c, v, place, trail)
end

-- A file the scene names (a picture's, or since 2.78.0 a sound's), checked with env.file_exists.
local function picture_at(c, v, place)
  c.pictures[#c.pictures + 1] = { v, place }
end

local SOUND_USAGE = "expected a sound: a sound number, or a path in the mod's folder ending in .wav, "
  .. ".ogg, .flac, .opus or .mp3 (no \"..\", no \":\")"

-- A sound (2.78.0): the game's number, 0 or more, or a mod's file, which plays as rq.sound.add's.
function COMPLEX.sound(c, v, place)
  if is_int(v) then
    if v < 0 then add(c, place, "expected a sound number, 0 or more") end
  elseif is_sound_path(v) then
    picture_at(c, v, place)
  else
    add(c, place, SOUND_USAGE)
  end
end

-- Music (2.82.0): a track number, 0 or more (0 stops the music), or a mod's sound file, which
-- plays as rq.music.add's.
function COMPLEX.music(c, v, place)
  if is_int(v) then
    if v < 0 then add(c, place, "expected a music number, 0 or more") end
  elseif is_sound_path(v) then
    picture_at(c, v, place)
  else
    add(c, place, "expected music: a track number, or a path in the mod's folder ending in .wav, "
      .. ".ogg, .flac, .opus or .mp3 (no \"..\", no \":\")")
  end
end

-- A face's beeps (2.78.0), as rq.scene.beeps takes them: a game face's number (its beeps), false
-- (none), or { "sounds": one or two sounds, "wait": ms, or one for each }.
local BEEPS_USAGE = 'expected beeps: a game face\'s number, false, or { "sounds": [903, 904], "wait": 70 }'
function COMPLEX.beeps(c, v, place)
  if v == false then return end
  if is_int(v) then
    if v < 1 then add(c, place, "expected a game face's CG number, 1 or more") end
    return
  end
  if not is_object(v) then
    add(c, place, BEEPS_USAGE)
    return
  end
  for _, k in ipairs(keys_of(v)) do
    if k ~= "sounds" and k ~= "wait" then
      add(c, place, "beeps have no field " .. quote(k) .. ": sounds and wait")
    end
  end
  local s = v.sounds
  if s == nil then
    add(c, place, 'beeps need "sounds"')
  elseif not is_array(s) or #s < 1 or #s > 2 then
    add(c, place .. ".sounds", "expected one or two sounds, played in turn")
  else
    for k = 1, #s do
      if is_int(s[k]) and s[k] == 0 then
        add(c, place .. ".sounds[" .. (k - 1) .. "]", "expected a sound number, 1 or more")
      else
        COMPLEX.sound(c, s[k], place .. ".sounds[" .. (k - 1) .. "]")
      end
    end
  end
  local w = v.wait
  local function wait_ok(x, at)
    if not is_int(x) or x < 0 or x > MAX_WAIT then
      add(c, at, "expected a wait in ms, a whole number from 0 to " .. MAX_WAIT)
    end
  end
  if is_array(w) then
    if #w < 1 or #w > 2 then
      add(c, place .. ".wait", "expected a wait in ms, or one for each sound")
    else
      for k = 1, #w do wait_ok(w[k], place .. ".wait[" .. (k - 1) .. "]") end
    end
  elseif w ~= nil then
    wait_ok(w, place .. ".wait")
  end
end

function COMPLEX.picture(c, v, place)
  if is_int(v) then
    if v < 0 then add(c, place, "expected a CG number, 0 or more") end
  elseif is_path(v) then
    picture_at(c, v, place)
  else
    add(c, place, "expected a picture: a CG number, or a path in the mod's folder ending in .png, "
      .. ".jpg, .jpeg, .webp or .gif (no \"..\", no \":\")")
  end
end

function COMPLEX.face(c, v, place)
  if is_int(v) then
    if v < 0 then add(c, place, "expected a face's CG number, 0 or more") end
  elseif is_name(v) then
    if c.cast[v] == nil then add(c, place, quote(v) .. " is not in the file's cast") end
  elseif is_path(v) then
    picture_at(c, v, place)
  else
    add(c, place, "expected a face: a CG number, a name of the file's cast, or a picture path")
  end
end

function COMPLEX.text(c, v, place)
  if type(v) == "string" then return end
  if is_array(v) and #v >= 1 then
    for k = 1, #v do
      if type(v[k]) ~= "string" then add(c, place .. "[" .. (k - 1) .. "]", "expected a text") end
    end
    return
  end
  add(c, place, "expected a text, or a list of pages (texts)")
end

function COMPLEX.args(c, v, place)
  if not is_array(v) then
    add(c, place, "expected a list of values")
    return
  end
  for k = 1, #v do
    local m = CHECK.value(v[k])
    if m then add(c, place .. "[" .. (k - 1) .. "]", m) end
  end
end

function COMPLEX.steps(c, v, place, trail) check_steps(c, v, place, trail) end
function COMPLEX.condition(c, v, place) check_cond(c, v, place) end

function COMPLEX.conditions(c, v, place)
  if not is_array(v) or #v == 0 then
    add(c, place, "expected a list of conditions")
    return
  end
  for k = 1, #v do check_cond(c, v[k], place .. "[" .. (k - 1) .. "]") end
end

function COMPLEX.fname(c, v, place)
  local m = CHECK.name(v)
  if m then add(c, place, m) else c.calls[#c.calls + 1] = { v, place } end
end

function COMPLEX.target(c, v, place)
  local m = CHECK.name(v)
  if m then add(c, place, m) else c.gotos[#c.gotos + 1] = { v, place } end
end

local function game_ref(kind)
  return function(c, v, place)
    if is_int(v) then
      if v < 1 then add(c, place, "expected a number, 1 or more") end
    elseif type(v) ~= "string" or v == "" then
      add(c, place, "expected a number or a name")
    else
      c.games[#c.games + 1] = { kind, v, place }
    end
  end
end
COMPLEX.quest = game_ref("quest")
COMPLEX.chara = game_ref("chara")
COMPLEX.item = game_ref("item")
COMPLEX.monster = game_ref("monster")

-- A line's voice (2.82.0): a sound number, 1 or more, or a mod's file, which plays on the Voice
-- mixer as rq.sound.add's with mixer "voice".
function COMPLEX.voice(c, v, place)
  if is_int(v) then
    if v < 1 then add(c, place, "expected a sound number, 1 or more") end
  elseif is_sound_path(v) then
    picture_at(c, v, place)
  else
    add(c, place, "expected a voice: a sound number, or a path in the mod's folder ending in .wav, "
      .. ".ogg, .flac, .opus or .mp3 (no \"..\", no \":\")")
  end
end

-- An item step's fanfare (2.82.0), the jingle as it is handed over: false for none, or a sound.
-- Its own key, as "jingle" names a step.
function COMPLEX.fanfare(c, v, place)
  if v ~= false then COMPLEX.sound(c, v, place) end
end

function CHECK.storage(v)
  if v ~= "vault" and v ~= "quest" then return 'expected "vault" or "quest"' end
end

-- A fight (2.82.0), as rq.scene.fight takes it: its enemies by rank or a mod's group, and the
-- options rq.battle.start has.
local FIGHT = { enemies = true, group = true, background = true, music = true, boss = true,
  strong = true, double_hp = true, escape = true, gold = true, exp = true, names = true }
local FIGHT_USAGE = 'expected a fight, such as { "enemies": ["COCKROACH", 0, "COCKROACH"] }'
function COMPLEX.fight(c, v, place)
  if not is_object(v) then
    add(c, place, FIGHT_USAGE)
    return
  end
  for _, k in ipairs(keys_of(v)) do
    if not FIGHT[k] then
      add(c, place, "a fight has no field " .. quote(k) .. ": enemies, group, background, music, boss, "
        .. "strong, double_hp, escape, gold, exp and names")
    end
  end
  local en, g = v.enemies, v.group
  if en ~= nil and g ~= nil then
    add(c, place, 'a fight takes "enemies" or "group", not both')
  elseif en == nil and g == nil then
    add(c, place, 'a fight needs "enemies" (monsters by rank) or "group" (a mod\'s enemy group)')
  end
  if en ~= nil then
    if not is_array(en) or #en == 0 or #en > 5 then
      add(c, place .. ".enemies", "expected a list of 1 to 5 ranks: a monster's number or name, or 0 for none")
    else
      local any = false
      for k = 1, #en do
        local m, p = en[k], place .. ".enemies[" .. (k - 1) .. "]"
        if m == NULL or m == 0 then
          -- an empty rank
        elseif is_int(m) then
          if m < 0 then add(c, p, "expected a monster number, 0 for none") else any = true end
        elseif type(m) == "string" and m ~= "" then
          c.games[#c.games + 1] = { "monster", m, p }
          any = true
        else
          add(c, p, "expected a monster's number or name, or 0 for none")
        end
      end
      if not any then add(c, place .. ".enemies", "a fight needs a monster in one rank at least") end
    end
  end
  if g ~= nil and not (is_int(g) and g >= 1) and not (type(g) == "string" and g ~= "") then
    add(c, place .. ".group", "expected a mod's enemy group: its number or its id (rq.monster.group)")
  end
  local b = v.background
  if b ~= nil and not (is_int(b) and b >= 0) and not (type(b) == "string" and b ~= "") then
    add(c, place .. ".background", "expected a fight background: a number or a name from "
      .. "rq.battle.backgrounds, or a mod's background's id")
  end
  if v.music ~= nil then
    if is_int(v.music) then
      if v.music < 1 then add(c, place .. ".music", "expected a music number, 1 or more") end
    elseif is_sound_path(v.music) then
      picture_at(c, v.music, place .. ".music")
    else
      add(c, place .. ".music", "expected music: a track number, or a path in the mod's folder "
        .. "ending in .wav, .ogg, .flac, .opus or .mp3 (no \"..\", no \":\")")
    end
  end
  for _, k in ipairs({ "boss", "strong", "double_hp" }) do
    if v[k] ~= nil then check_value(c, "bool", v[k], place .. "." .. k) end
  end
  if (v.strong == true or v.double_hp == true) and v.boss ~= true then
    add(c, place, (v.strong == true and '"strong"' or '"double_hp"') .. ' needs "boss": true')
  end
  if v.escape ~= nil then check_value(c, "chance", v.escape, place .. ".escape") end
  if v.gold ~= nil then check_value(c, "uint", v.gold, place .. ".gold") end
  if v.exp ~= nil then check_value(c, "uint", v.exp, place .. ".exp") end
  local n = v.names
  if n ~= nil then
    if not is_array(n) or #n > 5 then
      add(c, place .. ".names", 'expected a list of up to 5 texts, a name per rank ("" keeps the monster\'s)')
    else
      for k = 1, #n do
        if type(n[k]) ~= "string" and n[k] ~= NULL then
          add(c, place .. ".names[" .. (k - 1) .. "]", "expected a text")
        end
      end
    end
  end
end

-- The camera (2.83.0), as rq.camera takes it: "hold", "release", or a move: a pose (to, look,
-- pitch, yaw, roll, fov) or a path of poses, with its ms and ease.
local CAMERA_MOVE = { to = true, look = true, pitch = true, yaw = true, roll = true, fov = true, path = true,
  ms = true, ease = true }
local CAMERA_POSE = { to = true, look = true, pitch = true, yaw = true, roll = true, fov = true }
local CAMERA_EASE = { linear = true, ["in"] = true, out = true, in_out = true }
local CAMERA_USAGE = 'expected "hold", "release" or a move, such as { "to": [40, 6, 30], "look": { "party": true }, "ms": 2000 }'
local CAMERA_POINT = 'expected a point: [x, y, z] in metres, or { "cell": [x, z] }, { "party": true } or { "on": 1 to 5 }, each with "up" in metres'

local function camera_point(c, v, place)
  if is_array(v) then
    if #v ~= 3 then
      add(c, place, "a point [x, y, z] is three numbers")
      return
    end
    for k = 1, 3 do
      if type(v[k]) ~= "number" or v[k] < -2000 or v[k] > 2000 then
        add(c, place .. "[" .. (k - 1) .. "]", "expected metres, -2000 to 2000")
      end
    end
    return
  end
  if not is_object(v) then
    add(c, place, CAMERA_POINT)
    return
  end
  local kinds = 0
  for _, k in ipairs(keys_of(v)) do
    if k == "cell" or k == "party" or k == "on" then
      kinds = kinds + 1
    elseif k ~= "up" then
      add(c, place, "a point has no field " .. quote(k) .. ": cell, party, on and up")
    end
  end
  if kinds ~= 1 then
    add(c, place, CAMERA_POINT)
    return
  end
  if v.up ~= nil and (type(v.up) ~= "number" or v.up < -100 or v.up > 100) then
    add(c, place .. ".up", "expected metres, -100 to 100")
  end
  if v.cell ~= nil then
    local cell = v.cell
    if not is_array(cell) or #cell ~= 2 or not is_int(cell[1]) or not is_int(cell[2]) or cell[1] < 0
      or cell[1] > 49 or cell[2] < 0 or cell[2] > 49 then
      add(c, place .. ".cell", "expected a cell [x, z], each 0 to 49")
    end
  elseif v.party ~= nil then
    if v.party ~= true then add(c, place .. ".party", "expected true") end
  elseif not is_int(v.on) or v.on < 1 or v.on > 5 then
    add(c, place .. ".on", "expected an enemy's place, 1 to 5")
  end
end

local function camera_angle(c, v, place, lo, hi)
  if v ~= nil and (type(v) ~= "number" or v < lo or v > hi) then
    add(c, place, ("expected degrees, %d to %d"):format(lo, hi))
  end
end

local function camera_pose(c, v, place)
  if v.to ~= nil then camera_point(c, v.to, place .. ".to") end
  if v.look ~= nil then camera_point(c, v.look, place .. ".look") end
  if v.look ~= nil and (v.pitch ~= nil or v.yaw ~= nil) then
    add(c, place, 'a pose takes "look", or "pitch" and "yaw", not both')
  end
  camera_angle(c, v.pitch, place .. ".pitch", -89, 89)
  camera_angle(c, v.yaw, place .. ".yaw", -720, 720)
  camera_angle(c, v.roll, place .. ".roll", -180, 180)
  local f = v.fov
  if f ~= nil and f ~= false and (type(f) ~= "number" or f < 5 or f > 150) then
    add(c, place .. ".fov", "expected degrees across, 5 to 150, or false for the game's")
  end
  if v.to == nil and v.look == nil and v.pitch == nil and v.yaw == nil and v.roll == nil and f == nil then
    add(c, place, 'a pose needs "to", "look", "pitch", "yaw", "roll" or "fov"')
  end
end

function COMPLEX.camera(c, v, place)
  if v == "hold" or v == "release" then return end
  if not is_object(v) then
    add(c, place, CAMERA_USAGE)
    return
  end
  for _, k in ipairs(keys_of(v)) do
    if not CAMERA_MOVE[k] then
      add(c, place, "a move has no field " .. quote(k) .. ": to, look, pitch, yaw, roll, fov, path, ms and ease")
    end
  end
  if v.path ~= nil then
    for k in pairs(CAMERA_POSE) do
      if v[k] ~= nil then
        add(c, place, 'a move takes "path" or a pose, not both (' .. quote(k) .. " is in the path's poses)")
        break
      end
    end
    if not is_array(v.path) or #v.path < 1 or #v.path > 64 then
      add(c, place .. ".path", "expected a list of 1 to 64 poses")
    else
      for k = 1, #v.path do
        local p, at = v.path[k], place .. ".path[" .. (k - 1) .. "]"
        if not is_object(p) then
          add(c, at, 'expected a pose, such as { "to": [40, 6, 30], "yaw": 90 }')
        else
          for _, key in ipairs(keys_of(p)) do
            if not CAMERA_POSE[key] then
              add(c, at, "a pose has no field " .. quote(key) .. ": to, look, pitch, yaw, roll and fov")
            end
          end
          camera_pose(c, p, at)
        end
      end
    end
  else
    camera_pose(c, v, place)
  end
  if v.ms ~= nil and (not is_int(v.ms) or v.ms < 0 or v.ms > 600000) then
    add(c, place .. ".ms", "expected milliseconds, a whole number from 0 to 600000")
  end
  if v.ease ~= nil and not CAMERA_EASE[v.ease] then
    add(c, place .. ".ease", 'expected "linear", "in", "out" or "in_out"')
  end
end

local LAYERS = { wallpaper = true, background = true, portrait = true, mini = true, cg = true }
function COMPLEX.layers(c, v, place)
  if not is_object(v) or next(v) == nil then
    add(c, place, 'expected the layers to show, such as { "background": 5280 }')
    return
  end
  for _, k in ipairs(keys_of(v)) do
    if LAYERS[k] then
      COMPLEX.picture(c, v[k], place .. "." .. k)
    else
      add(c, place, "no layer " .. quote(k) .. ": wallpaper, background, portrait, mini or cg")
    end
  end
end

-- A place on the game's world map: one of the game's (世界地図データ取得 has 40, numbered from 1),
-- a place a mod made by its id (2.81.0, rq.world.place; known only when the scene plays), or a
-- point of the mod's own with the name its tag shows.
local PLACES = 40
local MAP_POINT = { x = true, y = true, name = true }
function COMPLEX.place(c, v, place)
  if is_int(v) then
    if v < 1 or v > PLACES then
      add(c, place, "expected a place of the game's world map, 1 to " .. PLACES)
    end
    return
  end
  if type(v) == "string" then
    if v == "" or #v > 64 then add(c, place, "expected a place's id, a text of 1 to 64 bytes") end
    return
  end
  if not is_object(v) then
    add(c, place, "expected a place of the game's world map (1 to " .. PLACES
      .. '), a place\'s id, such as "my-mod:harbour", or a point of its own, such as { "x": 620, "y": 340, "name": "Cidade" }')
    return
  end
  for _, k in ipairs(keys_of(v)) do
    if not MAP_POINT[k] then add(c, place, "a point has no field " .. quote(k) .. ": x, y and name") end
  end
  if not is_int(v.x) or v.x < 0 or v.x > 1023 then
    add(c, place .. ".x", "expected a whole number from 0 to 1023")
  end
  if not is_int(v.y) or v.y < 0 or v.y > 767 then
    add(c, place .. ".y", "expected a whole number from 0 to 767")
  end
  local m = CHECK.nonempty(v.name)
  if m then add(c, place .. ".name", m) end
end

-- A roll of the mod's own (2.79.0), as rq.scene.credits takes it: its sections, its cast, its
-- background, music, logo, speed and skip.
local CREDITS = { sections = true, cast = true, background = true, music = true, logo = true,
  speed = true, skip = true }
local CREDITS_USAGE = 'expected a roll, such as { "sections": [ { "title": "Story", "names": "Mira" } ] }'
function COMPLEX.credits(c, v, place)
  if not is_object(v) then
    add(c, place, CREDITS_USAGE)
    return
  end
  for _, k in ipairs(keys_of(v)) do
    if not CREDITS[k] then
      add(c, place, "a roll has no field " .. quote(k)
        .. ": sections, cast, background, music, logo, speed and skip")
    end
  end
  local s, cs = v.sections, v.cast
  if s ~= nil then
    if not is_array(s) then
      add(c, place .. ".sections", 'expected a list of sections, such as { "title": "Story", "names": ["Mira"] }')
    else
      for k = 1, #s do
        local e, p = s[k], place .. ".sections[" .. (k - 1) .. "]"
        if not is_object(e) then
          add(c, p, 'expected a section: { "title": a text, "names": a text or a list of texts }')
        else
          for _, f in ipairs(keys_of(e)) do
            if f ~= "title" and f ~= "names" and f ~= "page" then
              add(c, p, "a section has no field " .. quote(f) .. ": title, names and page")
            end
          end
          local m = CHECK.nonempty(e.title)
          if m then add(c, p .. ".title", m) end
          local n = e.names
          if is_array(n) then
            for j = 1, #n do
              if type(n[j]) ~= "string" then add(c, p .. ".names[" .. (j - 1) .. "]", "expected a text") end
            end
          elseif n ~= nil and type(n) ~= "string" then
            add(c, p .. ".names", "expected a text, or a list of texts (a line each)")
          end
          if e.page ~= nil then check_value(c, "bool", e.page, p .. ".page") end
        end
      end
    end
  end
  if cs ~= nil then
    if not is_array(cs) then
      add(c, place .. ".cast", 'expected a list of characters, such as { "face": "mira", "text": "..." }')
    else
      for k = 1, #cs do
        local e, p = cs[k], place .. ".cast[" .. (k - 1) .. "]"
        if not is_object(e) then
          add(c, p, 'expected a character: { "face": a face, "name": a text, "text": a text }')
        else
          for _, f in ipairs(keys_of(e)) do
            if f ~= "face" and f ~= "name" and f ~= "text" then
              add(c, p, "a character has no field " .. quote(f) .. ": face, name and text")
            end
          end
          if e.face ~= nil then COMPLEX.face(c, e.face, p .. ".face") end
          if e.name ~= nil then check_value(c, "str", e.name, p .. ".name") end
          if e.text ~= nil then check_value(c, "str", e.text, p .. ".text") end
        end
      end
    end
  end
  if (s == nil or (is_array(s) and #s == 0)) and (cs == nil or (is_array(cs) and #cs == 0)) then
    add(c, place, 'a roll needs "sections" or "cast"')
  end
  if v.background ~= nil and v.background ~= false then
    COMPLEX.picture(c, v.background, place .. ".background")
  end
  if v.music ~= nil and v.music ~= false then
    if is_int(v.music) then
      if v.music < 1 then add(c, place .. ".music", "expected a music number, 1 or more") end
    elseif is_sound_path(v.music) then
      picture_at(c, v.music, place .. ".music")
    else
      add(c, place .. ".music", "expected music: a track number, false, or a path in the mod's folder "
        .. "ending in .wav, .ogg, .flac, .opus or .mp3 (no \"..\", no \":\")")
    end
  end
  if v.logo ~= nil then
    local m = CHECK.nonempty(v.logo)
    if m then add(c, place .. ".logo", m) end
  end
  if v.speed ~= nil and (type(v.speed) ~= "number" or v.speed < 0.25 or v.speed > 10) then
    add(c, place .. ".speed", "expected a number from 0.25 to 10")
  end
  if v.skip ~= nil then check_value(c, "bool", v.skip, place .. ".skip") end
end

local ROW = { text = "str", id = "int", comment = "str", r = "color", g = "color", b = "color",
  sound = "sound", ["if"] = "condition", steps = "steps", ["goto"] = "target", ["end"] = "value" }

function COMPLEX.choice(c, v, place, trail)
  local usage = 'expected a list of rows, or { "call": "a function" } for rows from the mod\'s Lua'
  if is_object(v) then
    for _, k in ipairs(keys_of(v)) do
      if k == "call" then
        COMPLEX.fname(c, v.call, place .. ".call")
      elseif k == "args" then
        COMPLEX.args(c, v.args, place .. ".args")
      else
        add(c, place, 'rows from a function take "call" and "args", not ' .. quote(k))
      end
    end
    if v.call == nil then add(c, place, usage) end
    return
  end
  if not is_array(v) or #v == 0 then
    add(c, place, usage)
    return
  end
  local ids, picks = {}, 0
  for k = 1, #v do
    local row, rp, id = v[k], place .. "[" .. (k - 1) .. "]", nil
    if row == "-" then -- a separator
    elseif type(row) == "string" then
      picks, id = picks + 1, k
    elseif is_object(row) then
      picks = picks + 1
      for _, key in ipairs(keys_of(row)) do
        local typ = ROW[key]
        if typ then
          check_value(c, typ, row[key], rp .. "." .. key, trail)
        else
          add(c, rp, "a row has no field " .. quote(key))
        end
      end
      if row.text == nil then add(c, rp, 'a row needs "text"') end
      local ways = (row.steps ~= nil and 1 or 0) + (row["goto"] ~= nil and 1 or 0)
        + (row["end"] ~= nil and 1 or 0)
      if ways > 1 then add(c, rp, 'a row goes one way: "steps", "goto" or "end"') end
      id = is_int(row.id) and row.id or k
    else
      add(c, rp, 'expected a row: a text, "-", or an object with "text"')
    end
    if id then
      if ids[id] then
        add(c, rp, "the id " .. id .. " is also the id of row " .. ids[id] .. " (a row's id is its place, "
          .. "from 1, unless it has one)")
      else
        ids[id] = k - 1
      end
    end
  end
  if picks == 0 then add(c, place, "no row to pick") end
end

-- Each step: its main value's type, its options, and an option it needs.
local LINE = { text = "text", name = "str", hide_face = "bool", page = "bool", wait = "bool",
  voice = "voice" }
local PICTURE = { effect = "uint", time = "uint" }
local STEP = {
  say = { "face", LINE, need = "text" },
  think = { "face", LINE, need = "text" },
  narrate = { "text", { paper = "bool", page = "bool", wait = "bool", voice = "voice" } },
  clear_text = { "on" },
  speed = { "speed" },
  background = { "picture", PICTURE },
  wallpaper = { "picture", PICTURE },
  mask_wallpaper = { "picture", PICTURE },
  portrait = { "picture", PICTURE },
  mini = { "picture", PICTURE },
  cg = { "picture", PICTURE },
  background_in = { "picture", { time = "uint" } },
  background_out = { "on", { time = "uint" } },
  set = { "layers", { effect = "uint" } },
  black = { "on", PICTURE },
  white = { "on", PICTURE },
  clear = { "on" },
  flash = { "on", { time = "uint" } },
  shake = { "on", { mode = "uint" } },
  shake_face = { "on", { mode = "uint" } },
  shake_portrait = { "on", { mode = "uint" } },
  music = { "music", { effect = "int", time = "int" } },
  sound = { "sound" },
  jingle = { "sound", { wait = "bool" } },
  wait_click = { "on" },
  world_map = { "place" },
  credits = { "credits", { into = "name" } },
  camera = { "camera", { wait = "bool", ms = "uint" } },
  fight = { "fight", { into = "name" } },
  item = { "item", { place = "storage", fanfare = "fanfare", into = "name" } },
  choice ={ "choice", { into = "name", x = "int", y = "int" } },
  ["if"] = { "condition", { ["then"] = "steps", ["else"] = "steps" }, need = "then" },
  flag = { "flag" },
  unflag = { "flag" },
  call = { "fname", { args = "args", into = "name" } },
  label = { "name" },
  ["goto"] = { "target" },
  ["end"] = { "value" },
  cmd = { "nonempty", { args = "args" } },
  note = { "str" },
}

local function check_step(c, st, place, trail)
  if not is_object(st) then
    add(c, place, 'expected a step: an object such as { "say": 2000, "text": "Hello." }')
    return
  end
  local all, kinds = keys_of(st), {}
  for _, k in ipairs(all) do
    if STEP[k] then kinds[#kinds + 1] = k end
  end
  if #kinds == 0 then
    add(c, place, #all == 0 and "an empty step"
      or ("not a step: no step is named " .. quoted_list(all)))
    return
  end
  if #kinds > 1 then
    add(c, place, "two steps in one object: " .. quoted_list(kinds) .. " (one step per object)")
    return
  end
  local kind = kinds[1]
  local spec = STEP[kind]
  c.kind[st], c.place[st], c.trail[st], c.at[place] = kind, place, trail, st
  check_value(c, spec[1], st[kind], place .. "." .. kind, trail)
  local opts = spec[2] or {}
  for _, k in ipairs(all) do
    if k ~= kind then
      if opts[k] then
        check_value(c, opts[k], st[k], place .. "." .. k, trail)
      else
        add(c, place, quote(kind) .. " has no field " .. quote(k))
      end
    end
  end
  if spec.need and st[spec.need] == nil then
    add(c, place, quote(kind) .. " needs " .. quote(spec.need))
  end
  if kind == "camera" and st.ms ~= nil then
    if st.camera ~= "release" then
      add(c, place, '"ms" goes with "release": a move gives its time inside, as its "ms"')
    elseif is_int(st.ms) and st.ms > 600000 then
      add(c, place .. ".ms", "expected milliseconds, a whole number from 0 to 600000")
    end
  end
  if kind == "label" and is_name(st.label) then
    local old = c.labels[st.label]
    if old then
      add(c, place, "the label " .. quote(st.label) .. " is also at " .. old.place)
    else
      c.labels[st.label] = { trail = trail, place = place }
    end
  end
end

-- trail: where the list sits, as { list, i } pairs from the file's steps down; each step and
-- label keeps its own, and a goto or a start elsewhere rebuilds the runner's stack from it.
function check_steps(c, list, place, trail)
  if not is_array(list) then
    add(c, place, "expected a list of steps")
    return
  end
  for k = 1, #list do
    local t = {}
    for n, x in ipairs(trail) do t[n] = x end
    t[#t + 1] = { list = list, i = k }
    check_step(c, list[k], place .. "[" .. (k - 1) .. "]", t)
  end
end

local COND = { seen = "flag", var = "name", call = "fname", ["not"] = "condition",
  all = "conditions", any = "conditions", cleared = "quest", recruited = "chara",
  in_party = "chara", has_item = "item", gold = "uint", chance = "chance" }
local COND_OPTS = { var = { is = "value", at_least = "number", at_most = "number" },
  call = { args = "args" } }

function check_cond(c, v, place)
  if not is_object(v) then
    add(c, place, 'expected a condition, such as { "seen": "mymod:met" }')
    return
  end
  local all, kinds = keys_of(v), {}
  for _, k in ipairs(all) do
    if COND[k] then kinds[#kinds + 1] = k end
  end
  if #kinds == 0 then
    add(c, place, #all == 0 and "an empty condition"
      or ("not a condition: no condition is named " .. quoted_list(all)))
    return
  end
  if #kinds > 1 then
    add(c, place, "two conditions in one object: " .. quoted_list(kinds)
      .. ' (put them in { "all": [...] } or { "any": [...] })')
    return
  end
  local kind = kinds[1]
  c.kind[v] = kind
  check_value(c, COND[kind], v[kind], place .. "." .. kind)
  local opts = COND_OPTS[kind] or {}
  for _, k in ipairs(all) do
    if k ~= kind then
      if opts[k] then
        check_value(c, opts[k], v[k], place .. "." .. k)
      else
        add(c, place, quote(kind) .. " has no field " .. quote(k))
      end
    end
  end
  if kind == "var" and v.is == nil and v.at_least == nil and v.at_most == nil then
    add(c, place, '"var" needs "is", "at_least" or "at_most"')
  end
end

local function check_cast(c, v)
  if not is_object(v) then
    add(c, "cast", 'expected names for faces, such as { "mira": { "face": 2816 } }')
    return
  end
  for _, name in ipairs(keys_of(v)) do
    local e, p = v[name], "cast." .. name
    if not is_name(name) then
      add(c, "cast", quote(name) .. " is not a name: letters, digits and _, not starting with a digit")
    elseif not is_object(e) then
      add(c, p, 'expected { "face": a CG number or a picture path, "name": the name plate, "beeps": its beeps }')
    else
      for _, k in ipairs(keys_of(e)) do
        if k == "face" then
          if is_name(e.face) then
            add(c, p .. ".face", "expected a CG number or a picture path")
          else
            COMPLEX.picture(c, e.face, p .. ".face")
          end
        elseif k == "name" then
          check_value(c, "str", e.name, p .. ".name")
        elseif k == "beeps" then
          COMPLEX.beeps(c, e.beeps, p .. ".beeps")
        else
          add(c, p, "a cast entry has no field " .. quote(k))
        end
      end
      if e.face == nil then add(c, p, 'a cast entry needs "face"') end
    end
  end
end

-- What a schema cannot say: the labels, where to start, the functions, the game's names and the
-- pictures' files.
local function check_refs(c, env)
  for _, g in ipairs(c.gotos) do
    if not c.labels[g[1]] then add(c, g[2], "no label " .. quote(g[1]) .. " in the file") end
  end
  local from = env.from
  if from ~= nil then
    if is_place(from) then
      if not c.at[from] then add(c, "", "no step at " .. from .. " to start at") end
    elseif not (type(from) == "string" and c.labels[from]) then
      add(c, "", "no label " .. quote(from) .. " to start at")
    end
  end
  local fns = env.functions
  if fns then
    for _, x in ipairs(c.calls) do
      if not fns[x[1]] then
        add(c, x[2], "no function " .. quote(x[1]) .. ": the mod names its functions with "
          .. "rq.scene.functions")
      end
    end
  end
  if env.find_game then
    local loaded
    for _, g in ipairs(c.games) do
      local no, why = env.find_game(g[1], g[2])
      if not no then
        -- A mod's quest has its number only in a save that has it.
        if g[1] ~= "quest" then
          add(c, g[3], why)
        else
          if loaded == nil then loaded = env.save_loaded ~= nil and env.save_loaded() end
          if loaded then add(c, g[3], why) end
        end
      end
    end
  end
  if env.file_exists then
    local seen = {}
    for _, p in ipairs(c.pictures) do
      if not seen[p[1]] then
        seen[p[1]] = true
        if not env.file_exists(p[1]) then add(c, p[2], "no file " .. p[1] .. " in the mod's folder") end
      end
    end
  end
end

local function check_doc(doc, env)
  env = env or {}
  local c = { problems = {}, kind = {}, place = {}, at = {}, trail = {}, labels = {}, gotos = {},
    calls = {}, games = {}, pictures = {}, cast = {} }
  if not is_object(doc) then
    add(c, "", 'expected an object with "format" and "steps"')
    return c
  end
  local fmt = doc.format
  if fmt == nil then
    add(c, "", 'needs "format": 1')
  elseif is_int(fmt) and fmt > FORMAT then
    add(c, "format", ("format %d is newer than this RQ MOD reads (%d): update RQ MOD"):format(fmt, FORMAT))
    return c
  elseif fmt ~= FORMAT then
    add(c, "format", "expected 1")
  end
  if is_object(doc.cast) then c.cast = doc.cast end
  for _, k in ipairs(keys_of(doc)) do
    if k == "$schema" then
      check_value(c, "str", doc[k], k)
    elseif k == "once" then
      check_value(c, "flag", doc.once, "once")
    elseif k == "cast" then
      check_cast(c, doc.cast)
    elseif k == "steps" then
      check_steps(c, doc.steps, "steps", {})
    elseif k ~= "format" then
      add(c, "", "a scene file has no field " .. quote(k))
    end
  end
  if doc.steps == nil then add(c, "", 'needs "steps"') end
  check_refs(c, env)
  return c
end

return {
  check = check_doc,
  FORMAT = FORMAT, NULL = NULL, ARRAY = ARRAY,
  is_array = is_array, is_object = is_object, is_int = is_int, is_name = is_name,
  is_place = is_place, is_path = is_path, is_sound_path = is_sound_path, unnull = unnull, quote = quote,
  MAX_WAIT = MAX_WAIT,
  -- What the rules know, for a program's lists: each step's main value's type, its options and
  -- the option it needs; each condition's type and options; a choice row's fields; the layers;
  -- how many places the game's world map has.
  STEP = STEP, COND = COND, COND_OPTS = COND_OPTS, ROW = ROW, LAYERS = LAYERS, PLACES = PLACES,
}
