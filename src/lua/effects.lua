-- 3D effects of a mod's own in a fight: rq.battle.effect, play_effect, effects and bones (loader
-- 2.77.0).
--
-- An effect is a JSON file of the mod's folder, read and checked at the call (priv.effect_stage:
-- 3d/rq_effect.c, in the words of its maker) and kept under a key (priv.effect_commit), a new one
-- at each call, the last key's effect dropped. A play (priv.effect_play) makes an instance of the
-- engine's particle effects in the fight's plugin (CBattleMode's m_Plugin), built there at its
-- first play and kept in the plugin's effect cache while the plugin lives; its target is the
-- monster's instance at the place `on` (CMonsterList's m_MonsterList, by place less 1: the
-- monster's m_Instance holds its plugin and instance), or the instance itself at the point `at`.
-- The engine releases it at its last frame (rq_effect_reap, once the plugins' motions move on);
-- the handle's stop releases it before, and the fight's end every one still playing
-- (a callback of rq.battle.on_end placed by the first play). `wait` holds the calling job until it
-- ends. Nothing runs while no effect plays.

local rq, priv = ...
local battle = rq.battle
local g = rq.ain.global

local FIELDS = { id = true, file = true }
local PLAY = { on = true, at = true, bone = true, wait = true }
local LIST = { "g_sBattleMode", "m_MonsterList", "m_MonsterList" }

local by_id, order = {}, {}
local noted = {}          -- "id|monster|bones" -> true: a missing bone logged once
local playing = {}        -- serial -> true, while a handle may play
local end_hooked = false

local function int(v)
  return math.type(v) == "integer"
end

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or "?"
end

local function monster_field(place, ...)
  local path = { LIST[1], LIST[2], LIST[3], place - 1, ... }
  local ok, v = pcall(g, table.unpack(path))
  if ok then return v end
  return nil
end

local function row(e)
  local i = e.info
  local bones = {}
  for k, b in ipairs(i.bones) do bones[k] = b end
  return {
    id = e.id, mod = e.mod, file = e.file, objects = i.objects, billboards = i.billboards, models = i.models,
    shakes = i.shakes, particles = i.particles, pictures = i.pictures, model_files = i.model_files,
    first = i.first, last = i.last, bones = bones, play_bone = i.play_bone,
  }
end

function battle.effect(def)
  if type(def) ~= "table" then error("rq.battle.effect: expected a table", 2) end
  local id = def.id
  if type(id) ~= "string" or id == "" or #id > 64 then
    error("rq.battle.effect: the id must be a text of 1 to 64 bytes", 2)
  end
  local who = "rq.battle.effect: " .. id
  for k in pairs(def) do
    if not FIELDS[k] then error(who .. ": no field " .. tostring(k), 2) end
  end
  local file = def.file
  if type(file) ~= "string" or file == "" then error(who .. ": file must be a text", 2) end
  local mod = mod_id()
  local old = by_id[id]
  if old and old.mod ~= mod then error(string.format("%s: made by %s", who, old.mod), 2) end
  -- The file is read and checked now: a refused one changes nothing.
  local info, err = priv.effect_stage(file, who)
  if not info then error(err, 2) end
  local key = priv.effect_commit()
  if old then priv.effect_drop(old.key) end
  local e = { id = id, mod = mod, file = file, key = key, info = info }
  by_id[id] = e
  if not old then order[#order + 1] = id end
  logf("rq.battle.effect: %s is %s (%s), frames %d to %d", id, key, file, info.first, info.last)
  return row(e)
end

function battle.effects()
  local out = {}
  for _, id in ipairs(order) do
    out[#out + 1] = row(by_id[id])
  end
  return out
end

local function stop_all()
  for serial in pairs(playing) do
    priv.effect_stop(serial)
    playing[serial] = nil
  end
end

local function handle(e, serial, first, last)
  local h = { id = e.id, first = first, last = last }
  function h.frame()
    local f = priv.effect_frame(serial)
    if f == nil then playing[serial] = nil end
    return f
  end
  function h.playing()
    return h.frame() ~= nil
  end
  function h.stop()
    priv.effect_stop(serial)
    playing[serial] = nil
  end
  return h
end

local function check_at(at)
  if type(at) ~= "table" or #at ~= 3 then return false end
  for i = 1, 3 do
    local v = at[i]
    if type(v) ~= "number" or v ~= v or v < -100 or v > 100 then return false end
  end
  return true
end

-- The plugin and instance of the monster at place on (1 to 5), or nil and why.
local function monster_at(on)
  local no = monster_field(on, "m_nMonsterNo")
  local plugin = monster_field(on, "m_Instance", "m_nPlugin")
  local inst = monster_field(on, "m_Instance", "m_nInstance")
  if not int(no) or no <= 0 or not int(plugin) or not int(inst) or inst < 0 then
    return nil, string.format("no monster at place %d", on)
  end
  return plugin, inst, no
end

function battle.play_effect(id, opts)
  local e = type(id) == "string" and by_id[id] or nil
  if not e then
    error(string.format("rq.battle.play_effect: no effect %s (rq.battle.effect makes one)", tostring(id)), 2)
  end
  local who = "rq.battle.play_effect: " .. id
  if opts == nil then opts = {} end
  if type(opts) ~= "table" then error(who .. ": opts must be a table", 2) end
  for k in pairs(opts) do
    if not PLAY[k] then error(who .. ": no option " .. tostring(k), 2) end
  end
  local on, at, bone, wait = opts.on, opts.at, opts.bone, opts.wait
  if on ~= nil and (not int(on) or on < 1 or on > 5) then
    error(who .. ": on must be an enemy's place, 1 to 5", 2)
  end
  if at ~= nil and not check_at(at) then
    error(who .. ": at must be a point, { x, y, z } in metres, each -100 to 100", 2)
  end
  if on ~= nil and at ~= nil then error(who .. ": on or at, not both", 2) end
  if bone ~= nil and (type(bone) ~= "string" or bone == "" or #bone > 64) then
    error(who .. ": bone must be a bone's name, 1 to 64 bytes", 2)
  end
  if wait ~= nil and type(wait) ~= "boolean" then error(who .. ": wait must be true or false", 2) end
  if wait and not priv.in_job() then
    error(who .. ": wait holds a job: call it inside a job from rq.spawn", 2)
  end
  if not priv.in_battle() then return nil, "not in a fight" end
  local plugin, target, no
  if on then
    plugin, target, no = monster_at(on)
    if not plugin then return nil, target end
  else
    local ok, p = pcall(g, "g_sBattleMode", "m_Plugin", "m_nPlugin")
    if not ok or not int(p) then return nil, "the fight has no 3D view" end
    plugin, target = p, -1
  end
  local x, y, z = 0.0, 0.0, 0.0
  if at then x, y, z = at[1] + 0.0, at[2] + 0.0, at[3] + 0.0 end
  local serial, first, last, missing = priv.effect_play(plugin, e.key, target, x, y, z, bone)
  if not serial then return nil, first end
  if missing then
    local k = id .. "|" .. tostring(no) .. "|" .. missing
    if not noted[k] then
      noted[k] = true
      logf("%s: the monster at place %d (monster %d) has no bone %s: played at its place", who, on, no, missing)
    end
  end
  if not end_hooked then
    end_hooked = true
    battle.on_end(stop_all)
  end
  playing[serial] = true
  local h = handle(e, serial, first, last)
  if wait then
    -- 30 frames a second at the game's speed; the limit only guards a fight that stops drawing
    local limit = math.floor((last - first + 1) * 1000 / 30) * 4 + 3000
    rq.wait_until(function() return not h.playing() or not priv.in_battle() end, limit)
    if h.playing() then h.stop() end
  end
  return h
end

function battle.bones(on)
  if not int(on) or on < 1 or on > 5 then error("rq.battle.bones: on must be an enemy's place, 1 to 5", 2) end
  if not priv.in_battle() then return nil end
  local plugin, inst = monster_at(on)
  if not plugin then return nil end
  return priv.effect_bones(plugin, inst)
end
