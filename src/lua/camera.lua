-- rq.camera (loader 2.83.0): the 3D view's camera held and moved by a mod, on a quest's map and in
-- a fight; rq.battle.motion and rq.battle.on_shown, for a boss's entrance.
--
-- The view is the fight's plugin (CBattleMode's m_Plugin) while a fight runs, else the map's
-- (CMapMode's m_Plugin) while the map screen exists. A hold (priv.camera_hold) keeps the game's
-- own SetCamera* calls on that plugin aside (hll/ReignEngine.c): the game's camera goes on out of
-- sight (the map's follows the party) while the pose drawn is the mod's, set by this part's frame
-- callback (priv.camera_set). A move eases the pose drawn from where it is along its path; a
-- release eases it back to the game's pose as it is at each frame, then ends the hold, the game's
-- last pose drawn. One mod holds the camera at a time, in one view; a hold ends by itself when
-- its view goes (the plugin released, the fight over).
--
-- A call with wait runs the game's frame (UPDATE, as the game's own waits do) until its move ends,
-- so the game's loop, and with it the player's input, waits as under a scene; straight in an
-- rq.on_frame callback it cannot wait (the frame would run that callback inside itself).
--
-- A pose: x, y, z in metres as the game gives them (the map's cells 4 m wide, cell x, z's middle at
-- x * 4 + 2, z * 4 + 2; y up), pitch (up), yaw and roll in degrees, the field of view in degrees
-- across (0: the game's). The forward of pitch p and yaw w is (-sin w cos p, sin p, cos w cos p).
local rq, priv = ...
local call, g, method = rq.ain.call, rq.ain.global, rq.ain.method
local battle = rq.battle

local camera = {}
rq.camera = camera

local MOVE = { to = true, look = true, pitch = true, yaw = true, roll = true, fov = true, path = true,
  ms = true, ease = true, wait = true }
local POINT = { to = true, look = true, pitch = true, yaw = true, roll = true, fov = true }
local RELEASE = { ms = true, ease = true, wait = true }
local MAX_MS = 600000
local MAX_PATH = 64
local REACH = 2000         -- metres a point may lie from the origin
local CELL = 4.0           -- the map's cells, in metres
local LOOK_AHEAD = 10.0    -- a look point made for a pose given by angles

local cur = nil            -- the hold: { mod, view, plugin, move, back }
local motions = {}         -- place -> { idx, no, seen } while a motion of rq.battle.motion plays
local shown_fns = {}       -- rq.battle.on_shown callbacks: { fn, mod }
local shown_hooked = false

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

local function num(v)
  return type(v) == "number" and v == v and v > -1e9 and v < 1e9
end

-- ---- the view ----

local function plugin_of(...)
  local ok, p = pcall(g, ...)
  if ok and int(p) and p >= 0 and priv.camera_pose(p, false) then return p end
  return nil
end

-- The view the camera is in: "fight" or "map", its plugin; or nil and why.
local function find_view()
  if priv.in_battle() then
    local p = plugin_of("g_sBattleMode", "m_Plugin", "m_nPlugin")
    if p then return "fight", p end
    return nil, nil, "the fight has no 3D view yet"
  end
  if rq.dungeon.active() then
    local p = plugin_of("g_sMapMode", "m_Plugin", "m_nPlugin")
    if p then return "map", p end
  end
  return nil, nil, "no 3D view: not on a quest's map or in a fight"
end

-- ---- poses ----

local function forward(pitch, yaw)
  local p, w = math.rad(pitch), math.rad(yaw)
  return -math.sin(w) * math.cos(p), math.sin(p), math.cos(w) * math.cos(p)
end

-- The pitch and yaw that look from a to b; nil when they are one point.
local function aim(a, b)
  local dx, dy, dz = b[1] - a[1], b[2] - a[2], b[3] - a[3]
  local d = math.sqrt(dx * dx + dy * dy + dz * dz)
  if d < 1e-4 then return nil end
  return math.deg(math.asin(math.max(-1, math.min(1, dy / d)))), math.deg(math.atan(-dx, dz))
end

local function wrap(a)
  return (a + 180) % 360 - 180
end

local function lerp(a, b, t)
  return a + (b - a) * t
end

local function lerp_angle(a, b, t)
  return a + wrap(b - a) * t
end

local function pose_now(plugin, game)
  local x, y, z, pitch, yaw, roll, fov = priv.camera_pose(plugin, game)
  if not x then return nil end
  return { at = { x, y, z }, pitch = pitch, yaw = yaw, roll = roll, fov = fov }
end

local function draw(plugin, at, pitch, yaw, roll, fov)
  priv.camera_set(plugin, at[1], at[2], at[3], pitch, yaw, roll, fov or 0)
end

local EASE = {
  linear = function(t) return t end,
  ["in"] = function(t) return t * t * t end,
  out = function(t) t = 1 - t return 1 - t * t * t end,
  in_out = function(t)
    if t < 0.5 then return 4 * t * t * t end
    t = -2 * t + 2
    return 1 - t * t * t / 2
  end,
}

-- A Catmull-Rom curve's point between p1 and p2 at s.
local function curve(p0, p1, p2, p3, s)
  local s2, s3 = s * s, s * s * s
  local out = {}
  for i = 1, 3 do
    out[i] = 0.5 * ((2 * p1[i]) + (-p0[i] + p2[i]) * s + (2 * p0[i] - 5 * p1[i] + 4 * p2[i] - p3[i]) * s2
      + (-p0[i] + 3 * p1[i] - 3 * p2[i] + p3[i]) * s3)
  end
  return out
end

-- The pose of a move at t, 0 to 1 of its time.
local function move_pose(m, t)
  local pts = m.points
  local n = #pts - 1
  local u = m.ease(math.max(0, math.min(1, t))) * n
  local k = math.min(math.floor(u), n - 1)
  local s = u - k
  local a, b = pts[k + 1], pts[k + 2]
  local at = curve(pts[math.max(k, 1)].at, a.at, b.at, pts[math.min(k + 3, n + 1)].at, s)
  local pitch, yaw
  if b.look then
    local la = a.look
    if not la then
      local d = math.sqrt((b.look[1] - b.at[1]) ^ 2 + (b.look[2] - b.at[2]) ^ 2 + (b.look[3] - b.at[3]) ^ 2)
      local fx, fy, fz = forward(a.pitch, a.yaw)
      la = { a.at[1] + fx * d, a.at[2] + fy * d, a.at[3] + fz * d }
      a.look = la
    end
    local lk = { lerp(la[1], b.look[1], s), lerp(la[2], b.look[2], s), lerp(la[3], b.look[3], s) }
    pitch, yaw = aim(at, lk)
  end
  if not pitch then
    pitch, yaw = lerp(a.pitch, b.pitch, s), lerp_angle(a.yaw, b.yaw, s)
  end
  local fov = 0
  if a.fov or b.fov then fov = lerp(a.fov or m.game_fov, b.fov or m.game_fov, s) end
  return at, pitch, yaw, lerp(a.roll, b.roll, s), fov
end

-- ---- points ----

local function check_vec(v)
  return type(v) == "table" and #v == 3 and num(v[1]) and num(v[2]) and num(v[3])
end

local PLACE = { cell = true, party = true, on = true, up = true }
local POINT_USAGE = "a point is { x, y, z } in metres, or { cell = { x, z } }, { party = true } on a "
  .. "quest's map, or { on = 1 to 5 } in a fight, each with up = metres"

-- Checks a point's form; raises (level 3 from the public call) on a wrong one.
local function check_point(who, name, v)
  if check_vec(v) then
    for i = 1, 3 do
      if math.abs(v[i]) > REACH then error(string.format("%s: %s: each of x, y, z within %d m", who, name, REACH), 0) end
    end
    return
  end
  if type(v) ~= "table" then error(who .. ": " .. name .. ": " .. POINT_USAGE, 0) end
  if v[1] ~= nil then error(who .. ": " .. name .. ": a point { x, y, z } is three numbers", 0) end
  local kinds = 0
  for k in pairs(v) do
    if not PLACE[k] then error(who .. ": " .. name .. ": no field " .. tostring(k) .. "; " .. POINT_USAGE, 0) end
    if k ~= "up" then kinds = kinds + 1 end
  end
  if kinds ~= 1 then error(who .. ": " .. name .. ": " .. POINT_USAGE, 0) end
  if v.up ~= nil and (not num(v.up) or math.abs(v.up) > 100) then
    error(who .. ": " .. name .. ": up is metres, -100 to 100", 0)
  end
  if v.cell ~= nil then
    local c = v.cell
    if type(c) ~= "table" or #c ~= 2 or not int(c[1]) or not int(c[2]) or c[1] < 0 or c[1] > 49
      or c[2] < 0 or c[2] > 49 then
      error(who .. ": " .. name .. ": cell is { x, z }, each 0 to 49", 0)
    end
  elseif v.party ~= nil then
    if v.party ~= true then error(who .. ": " .. name .. ": party must be true", 0) end
  elseif not int(v.on) or v.on < 1 or v.on > 5 then
    error(who .. ": " .. name .. ": on is an enemy's place, 1 to 5", 0)
  end
end

local MONSTERS = { "g_sBattleMode", "m_MonsterList", "m_MonsterList" }

local function monster_path(on)
  return { MONSTERS[1], MONSTERS[2], MONSTERS[3], on - 1 }
end

local function monster_no(on)
  local ok, no = pcall(g, MONSTERS[1], MONSTERS[2], MONSTERS[3], on - 1, "m_nMonsterNo")
  return ok and int(no) and no > 0 and no or nil
end

-- A point in metres, or nil and why.
local function resolve(view, v)
  if check_vec(v) then return { v[1] + 0.0, v[2] + 0.0, v[3] + 0.0 } end
  local up = v.up or 0
  if v.cell or v.party then
    if view ~= "map" then return nil, "a point by cell or party is on a quest's map" end
    if v.party then
      local x, y, z = call("３Ｄキャラ_座標Ｘ"), call("３Ｄキャラ_座標Ｙ"), call("３Ｄキャラ_座標Ｚ")
      return { x, y + up, z }
    end
    local x, z = v.cell[1] * CELL + CELL / 2, v.cell[2] * CELL + CELL / 2
    local ok, y = pcall(method, { "g_sMapMode" }, "CMapMode@CalcHeightDetection", x, z)
    if not ok or not num(y) or y < -1000 then y = 0.0 end
    return { x, y + up, z }
  end
  if view ~= "fight" then return nil, "a point by an enemy's place is in a fight" end
  if not monster_no(v.on) then return nil, string.format("no monster at place %d", v.on) end
  local path = monster_path(v.on)
  local x = method(path, "CMonster@GetPosX")
  local y = method(path, "CMonster@GetPosY")
  local z = method(path, "CMonster@GetPosZ")
  return { x, y + up, z }
end

local function check_angle(who, name, v, lo, hi)
  if v ~= nil and (not num(v) or v < lo or v > hi) then
    error(string.format("%s: %s is degrees, %d to %d", who, name, lo, hi), 0)
  end
end

-- A pose's fields; name is "path[N]." in a path, "" for a move's own.
local function check_pose_fields(who, name, p)
  if p.to ~= nil then check_point(who, name .. "to", p.to) end
  if p.look ~= nil then check_point(who, name .. "look", p.look) end
  if p.look ~= nil and (p.pitch ~= nil or p.yaw ~= nil) then
    error(who .. ": " .. name .. "look, or pitch and yaw, not both", 0)
  end
  check_angle(who, name .. "pitch", p.pitch, -89, 89)
  check_angle(who, name .. "yaw", p.yaw, -720, 720)
  check_angle(who, name .. "roll", p.roll, -180, 180)
  if p.fov ~= nil and p.fov ~= false and (not num(p.fov) or p.fov < 5 or p.fov > 150) then
    error(who .. ": " .. name .. "fov is degrees across, 5 to 150, or false for the game's", 0)
  end
end

local function check_ms(who, ms)
  if ms ~= nil and (not int(ms) or ms < 0 or ms > MAX_MS) then
    error(string.format("%s: ms is a whole number of milliseconds, 0 to %d", who, MAX_MS), 0)
  end
end

local function check_ease(who, ease)
  if ease ~= nil and not EASE[ease] then
    error(who .. ': ease is "linear", "in", "out" or "in_out"', 0)
  end
end

-- ---- waiting ----

local function can_wait()
  local _, main = coroutine.running()
  return not (main and priv.frame_direct() and priv.scene_depth() == 0)
end

local function check_wait(who, wait)
  if wait ~= nil and type(wait) ~= "boolean" then error(who .. ": wait must be true or false", 0) end
  if wait and not can_wait() then
    error(who .. ": wait runs the game's frame: call it in a scene, a job from rq.spawn or a callback "
      .. "the game waits under, not straight from rq.on_frame", 0)
  end
end

local function wait_while(test)
  while test() do call("UPDATE", true) end
end

-- ---- the hold ----

local function end_hold(why)
  if not cur then return end
  local c = cur
  cur = nil
  priv.camera_hold(c.plugin, false)
  logf("rq.camera (%s): the %s's camera given back%s", c.mod, c.view, why and (": " .. why) or "")
end

-- Holds the view's camera for the calling mod; true, or nil and why.
local function take(me)
  local view, plugin, why = find_view()
  if not view then return nil, why end
  if cur then
    if cur.mod ~= me then return nil, "the camera is held by " .. cur.mod end
    if cur.plugin == plugin and cur.view == view then
      cur.back = nil
      return cur
    end
    end_hold("held in the " .. view)
  end
  if not priv.camera_hold(plugin, true) then return nil, "the view's camera is gone" end
  cur = { mod = me, view = view, plugin = plugin }
  logf("rq.camera (%s): the %s's camera held", me, view)
  return cur
end

function camera.hold()
  local c, why = take(mod_id())
  if not c then return nil, why end
  return true
end

local function check_move(who, opts)
  if type(opts) ~= "table" then error(who .. ": expected a table of the move", 0) end
  for k in pairs(opts) do
    if not MOVE[k] then error(who .. ": no option " .. tostring(k), 0) end
  end
  local path = opts.path
  local list
  if path ~= nil then
    if opts.to ~= nil or opts.look ~= nil or opts.pitch ~= nil or opts.yaw ~= nil or opts.roll ~= nil
      or opts.fov ~= nil then
      error(who .. ": path or a pose (to, look, pitch, yaw, roll, fov), not both", 0)
    end
    if type(path) ~= "table" or #path < 1 or #path > MAX_PATH then
      error(string.format("%s: path is a list of 1 to %d poses", who, MAX_PATH), 0)
    end
    list = {}
    for i, p in ipairs(path) do
      if type(p) ~= "table" then error(string.format("%s: path[%d] must be a table", who, i), 0) end
      for k in pairs(p) do
        if not POINT[k] then error(string.format("%s: path[%d]: no field %s", who, i, tostring(k)), 0) end
      end
      check_pose_fields(who, "path[" .. i .. "].", p)
      list[i] = p
    end
  else
    check_pose_fields(who, "", opts)
    list = { opts }
  end
  for i, p in ipairs(list) do
    if p.to == nil and p.look == nil and p.pitch == nil and p.yaw == nil and p.roll == nil and p.fov == nil then
      error(who .. ": " .. (path and ("path[" .. i .. "]") or "a move") .. " needs a pose: to, look, pitch, "
        .. "yaw, roll or fov", 0)
    end
  end
  check_ms(who, opts.ms)
  check_ease(who, opts.ease)
  check_wait(who, opts.wait)
  return list, path ~= nil
end

function camera.move(opts)
  local who = "rq.camera.move"
  local fine, list, path = pcall(check_move, who, opts)
  if not fine then error(list, 2) end
  local me = mod_id()
  -- The points are found before the hold, so a move that cannot be made holds nothing.
  local view, plugin, vwhy = find_view()
  if not view then return nil, vwhy end
  if cur and cur.mod ~= me then return nil, "the camera is held by " .. cur.mod end
  local held = cur and cur.plugin == plugin and cur.view == view
  local start = pose_now(plugin, false)
  local game = pose_now(plugin, true)
  local game_fov = game.fov > 0 and game.fov or 60
  local points = { { at = start.at, pitch = start.pitch, yaw = start.yaw, roll = start.roll,
    fov = (held and cur.fov and start.fov > 0) and start.fov or nil } }
  for i, p in ipairs(list) do
    local prev = points[#points]
    local q = { at = prev.at, pitch = prev.pitch, yaw = prev.yaw, roll = p.roll or prev.roll, fov = prev.fov }
    local where = path and string.format("path[%d].", i) or ""
    if p.to ~= nil then
      local at, err = resolve(view, p.to)
      if not at then return nil, where .. "to: " .. err end
      q.at = at
    end
    if p.look ~= nil then
      local lk, err = resolve(view, p.look)
      if not lk then return nil, where .. "look: " .. err end
      local pitch, yaw = aim(q.at, lk)
      if not pitch then return nil, where .. "look: the camera's own place" end
      q.look, q.pitch, q.yaw = lk, pitch, yaw
    else
      q.pitch = p.pitch or prev.pitch
      q.yaw = p.yaw or prev.yaw
    end
    if p.fov == false then q.fov = nil elseif p.fov ~= nil then q.fov = p.fov + 0.0 end
    points[#points + 1] = q
  end
  local c, why = take(me)
  if not c then return nil, why end
  local ms = opts.ms or 1000
  local m = { points = points, ease = EASE[opts.ease or "in_out"], start = rq.time_ms(), ms = ms,
    game_fov = game_fov }
  c.back = nil
  c.fov = points[#points].fov ~= nil
  if ms == 0 then
    local last = points[#points]
    draw(c.plugin, last.at, last.pitch, last.yaw, last.roll, last.fov)
    c.move = nil
    return true
  end
  c.move = m
  if opts.wait then wait_while(function() return cur == c and c.move == m end) end
  return true
end

local function check_release(who, opts)
  if type(opts) ~= "table" then error(who .. ": opts must be a table", 0) end
  for k in pairs(opts) do
    if not RELEASE[k] then error(who .. ": no option " .. tostring(k), 0) end
  end
  check_ms(who, opts.ms)
  check_ease(who, opts.ease)
  check_wait(who, opts.wait)
end

function camera.release(opts)
  local who = "rq.camera.release"
  if opts == nil then opts = {} end
  local fine, err = pcall(check_release, who, opts)
  if not fine then error(err, 2) end
  if not cur then return false end
  local me = mod_id()
  if cur.mod ~= me then return nil, "the camera is held by " .. cur.mod end
  local c = cur
  local ms = opts.ms or 500
  if ms == 0 then
    end_hold()
    return true
  end
  local from = pose_now(c.plugin, false)
  if not from then
    end_hold("its view is gone")
    return true
  end
  c.move = nil
  c.back = { from = from, start = rq.time_ms(), ms = ms, ease = EASE[opts.ease or "in_out"],
    fov = c.fov and from.fov or nil }
  if opts.wait then wait_while(function() return cur == c end) end
  return true
end

function camera.get()
  local view, plugin = find_view()
  if not view then return nil end
  local p = pose_now(plugin, false)
  local fx, fy, fz = forward(p.pitch, p.yaw)
  local held = cur and cur.plugin == plugin and cur.view == view
  local info = { view = view, at = p.at, pitch = p.pitch, yaw = p.yaw, roll = p.roll, fov = p.fov,
    forward = { fx, fy, fz }, held = held and true or false, holder = held and cur.mod or nil,
    moving = held and (cur.move ~= nil or cur.back ~= nil) or false }
  if held then
    local q = pose_now(plugin, true)
    info.game = { at = q.at, pitch = q.pitch, yaw = q.yaw, roll = q.roll, fov = q.fov }
  end
  return info
end

-- ---- each frame, while a hold or a motion runs ----

local function step_hold()
  local c = cur
  local _, _, _, _, _, _, _, held = priv.camera_pose(c.plugin, false)
  if not held then
    cur = nil
    logf("rq.camera (%s): the %s's camera given back: its view is gone", c.mod, c.view)
    return
  end
  if c.view == "fight" and not priv.in_battle() then
    end_hold("the fight is over")
    return
  end
  local now = rq.time_ms()
  if c.move then
    local m = c.move
    local t = (now - m.start) / m.ms
    local at, pitch, yaw, roll, fov = move_pose(m, t)
    if t >= 1 then
      fov = m.points[#m.points].fov
      c.move = nil
    end
    draw(c.plugin, at, pitch, yaw, roll, fov)
  elseif c.back then
    local b = c.back
    local t = (now - b.start) / b.ms
    if t >= 1 then
      end_hold()
      return
    end
    local e = b.ease(math.max(0, t))
    local to = pose_now(c.plugin, true)
    local f = b.from
    local at = { lerp(f.at[1], to.at[1], e), lerp(f.at[2], to.at[2], e), lerp(f.at[3], to.at[3], e) }
    local fov = 0
    if b.fov then fov = lerp(b.fov, to.fov > 0 and to.fov or b.fov, e) end
    draw(c.plugin, at, lerp(f.pitch, to.pitch, e), lerp_angle(f.yaw, to.yaw, e), lerp_angle(f.roll, to.roll, e), fov)
  end
end

local function step_motions()
  if not priv.in_battle() then
    motions = {}
    return
  end
  -- The game blends into a motion over 100 ms (CMonster's BeginMotionBlend), and its number is the
  -- motion before until the blend ends; then the motion plays to its stop, and the enemy blends back
  -- into its idle (the game's own UpdateMotion may start that blend first). The watch ends when the
  -- idle's number shows.
  for on, w in pairs(motions) do
    local path = monster_path(on)
    local ok, mno = pcall(method, path, "CMonster@GetMotionNo")
    if not ok or monster_no(on) ~= w.monster then
      motions[on] = nil -- the monster is gone
    elseif w.back then
      if mno ~= w.no or rq.time_ms() - w.back > 500 then motions[on] = nil end
    elseif not w.on then
      if mno == w.no then
        w.on = true
      elseif rq.time_ms() - w.start > 1000 then
        motions[on] = nil -- it never came: the game started another
      end
    elseif mno ~= w.no then
      motions[on] = nil -- the game moved it on
    else
      local okb, blend = pcall(method, path, "CMonster@IsMotionBlend")
      local oks, stop = pcall(method, path, "CMonster@IsMotionStop")
      if oks and stop then
        w.back = rq.time_ms()
        if not (okb and blend) then
          pcall(method, { "g_sBattleMode" }, "CBattleMode@StartMonsterMotion", on - 1, 0, -1)
        end
      end
    end
  end
end

rq.on_frame(function()
  if cur then step_hold() end
  if next(motions) then step_motions() end
end)

-- ---- rq.battle.motion and on_shown ----

local MOTION = { idle = 0, attack = 1, big_attack = 2, damage = 4 }

function battle.motion(on, motion, opts)
  local who = "rq.battle.motion"
  if not int(on) or on < 1 or on > 5 then error(who .. ": on must be an enemy's place, 1 to 5", 2) end
  local no = MOTION[motion]
  if not no then error(who .. ': motion is "idle", "attack", "big_attack" or "damage"', 2) end
  if opts == nil then opts = {} end
  if type(opts) ~= "table" then error(who .. ": opts must be a table", 2) end
  for k in pairs(opts) do
    if k ~= "wait" then error(who .. ": no option " .. tostring(k), 2) end
  end
  local fine, err = pcall(check_wait, who, opts.wait)
  if not fine then error(err, 2) end
  if not priv.in_battle() then return nil, "not in a fight" end
  local monster = monster_no(on)
  if not monster then return nil, string.format("no monster at place %d", on) end
  local path = monster_path(on)
  local okd, drawn = pcall(method, path, "CMonster@GetDraw")
  if not okd or not drawn then return nil, string.format("the monster at place %d is not shown", on) end
  -- The game's own choice for the model: a big attack it lacks is its attack (motion 1).
  local okm, mapped = pcall(call, "モンスター_モーション確認", monster, no)
  if okm and int(mapped) then
    if mapped < 0 then return nil, string.format("the monster at place %d has no motion %s", on, motion) end
    no = mapped
  end
  -- The game takes no motion while it blends into one (CMonster's BeginNextMotionLoading).
  local okb, blend = pcall(method, path, "CMonster@IsMotionBlend")
  if okb and blend then return nil, string.format("the monster at place %d is changing its motion", on) end
  local ok, started = pcall(method, { "g_sBattleMode" }, "CBattleMode@StartMonsterMotion", on - 1, no, -1)
  if not ok or not started then
    return nil, string.format("the monster at place %d has no motion %s", on, motion)
  end
  motions[on] = nil
  -- The idle goes on; any other motion plays once (CMonster's BeginMotionBlend: state 2 for motion 0,
  -- else 1), so it is watched until it ends.
  if no == 0 then
    if opts.wait then
      wait_while(function() return priv.in_battle() and method(path, "CMonster@IsMotionBlend") end)
    end
    return true
  end
  local w = { no = no, monster = monster, start = rq.time_ms() }
  motions[on] = w
  if opts.wait then wait_while(function() return motions[on] == w end) end
  return true
end

-- The enemies shown: each place with a model, its roster slot (戦闘番号_敵 gives place - 1 its
-- battle number 11 to 15) and its monster's number (Ｃ番号, as rq.monster.get takes it; the
-- CMonster's own m_nMonsterNo is its model's).
local function shown_ctx()
  local enemies = {}
  for on = 1, 5 do
    if monster_no(on) then
      local e = { on = on }
      local okb, unit = pcall(call, "戦闘番号_敵", on - 1)
      local oki, iic = pcall(call, "戦闘番号_ＩＩＣ", okb and unit or -1)
      if okb and oki and int(iic) and iic > 0 then
        e.iic = iic
        local okn, no = pcall(call, "Ｃ番号", iic, -1)
        if okn and int(no) then e.monster = no end
      end
      enemies[#enemies + 1] = e
    end
  end
  return { enemies = enemies }
end

function battle.on_shown(fn)
  if type(fn) ~= "function" then error("rq.battle.on_shown: expected a function", 2) end
  local x = { fn = fn, mod = mod_id() }
  shown_fns[#shown_fns + 1] = x
  if not shown_hooked then
    shown_hooked = true
    -- After the fight's 3D view and its notice of an ambush show, before its first turn.
    rq.ain.hook("戦闘_奇襲", { after = function()
      if #shown_fns == 0 then return end
      local ctx = shown_ctx()
      for _, f in ipairs({ table.unpack(shown_fns) }) do
        local ok, err = pcall(f.fn, ctx)
        if not ok then logf("rq.battle.on_shown (%s): %s", tostring(f.mod), tostring(err)) end
      end
    end })
  end
  return function()
    for i, f in ipairs(shown_fns) do
      if f == x then
        table.remove(shown_fns, i)
        break
      end
    end
  end
end
