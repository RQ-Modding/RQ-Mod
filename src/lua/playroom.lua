-- rqmod-ctl playroom (loader 2.75.0): a mod's room played in the running game, as RQ Map Editor's
-- Play button plays the layout it has open.
--
--   playroom MOD FILE [X,Z[,F]]   from the hub: the room built from FILE (a layout, a .json, or a
--                                 room's glTF file) in MOD's folder, as MOD's rq.dungeon.room builds
--                                 it, and a quest of one area on it started, the party on its start
--                                 or on cell X,Z facing F (N, E, S or W); from that quest's map: the
--                                 room built again and the party walked into it anew
--   playroom stop                 the quest ends as with the escape device, back to the hub
--   playroom status               idle, starting MOD FILE, playing MOD FILE NO, stopping MOD FILE NO
--
-- The quest is RQ MOD's, for the play alone: defined as MOD's under the id "rqmod-play:MOD" and
-- locked, so the quest list never shows it; each exit of the room a link to itself, the party
-- arriving by that exit; random fights held off. Nothing of it stays: the game's two autosaves of a
-- quest (its start and its end) and the suspend save are not written while it plays, and at its
-- end (クエスト_終了, whatever ended it) its number is freed and its definition forgotten, so the
-- save files, the quest list and the quests' entries are as before. The room stays made for the
-- session under the same id, built again at each play. The hooks are placed by the first play.
local rq, priv, run_as_mod = ...
local call, hook = rq.ain.call, rq.ain.hook

local PREFIX = "rqmod-play:"
local HOLD = "rqmod-play"   -- the key random fights are held under
local GROUPS = { 47 }        -- a quest map needs groups; none fights while the play holds them off
local NAME_MAX = 40

local play                  -- { mod, file, id, no, cell, state, t0, saves }
local hooked = false
local stop_hooked = false

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local function word(s)
  if s:find("[%s\"]") then return '"' .. s .. '"' end
  return s
end

local function plain(msg)
  return (tostring(msg):gsub("^[%w_]+:%d+: ", ""))
end

-- Up to n characters of s (UTF-8): its first 6 and its last n - 7 with an ellipsis between.
local function fit(s, n)
  local len = utf8.len(s)
  if not len or len <= n then return s end
  return s:sub(1, utf8.offset(s, 7) - 1) .. "\u{2026}" .. s:sub(utf8.offset(s, len - (n - 7) + 1))
end

local function stem(path)
  return (path:match("([^/\\]+)$") or path):gsub("%.[^.]*$", "")
end

-- X,Z or X,Z,F: a cell of the grid and the way the party faces.
local function parse_cell(s)
  local x, z, f = s:match("^(%d+),(%d+),?([NESWnesw]?)$")
  x, z = tonumber(x), tonumber(z)
  if not x or x > 49 or z > 49 then return nil end
  f = f ~= "" and f:upper() or nil
  return { x = x, z = z, facing = f }
end

local function room_row(id)
  for _, r in ipairs(rq.dungeon.rooms()) do
    if r.id == id then return r end
  end
end

local function tileset_of(room)
  local skin = room.base or room.skin
  if skin then
    for _, s in ipairs(rq.dungeon.skins()) do
      if s.name == skin then return s.tileset end
    end
  end
  return rq.ids.map_kind and rq.ids.map_kind.CAVE or 1
end

-- The room built as MOD's rq.dungeon.room builds it; its row, or nil and RQ MOD's error.
local function build_room(mod, file, cell)
  local def = { id = PREFIX .. mod }
  if file:lower():match("%.json$") then def.layout = file else def.file = file end
  if cell then def.start = { x = cell.x, z = cell.z, facing = cell.facing } end
  local t0 = rq.time_ms()
  local ok, err = pcall(run_as_mod, mod, rq.dungeon.room, def)
  if not ok then return nil, plain(err) end
  local row = room_row(def.id)
  if not row then return nil, "the room was not made" end
  return row, rq.time_ms() - t0
end

-- The quest's map: one area on the room, each of its exits a link to itself, arriving by it.
local function define_quest(mod, file, room)
  local exits, links = "", {}
  for _, side in ipairs({ "N", "E", "S", "W" }) do
    if room.exits and room.exits[side] then
      exits = exits .. side
      links[side] = { area = 1, at = side }
    end
  end
  local def = {
    id = PREFIX .. mod,
    name = fit("Play: " .. file, NAME_MAX),
    place = "RQ Map Editor",
    map = {
      tileset = tileset_of(room), name = fit(stem(file), NAME_MAX), groups = GROUPS, chatter = false, start = 1,
      areas = { [1] = { exits = exits, links = next(links) and links or nil, room = room.id } },
    },
  }
  local ok, err = pcall(run_as_mod, mod, rq.quests.define, def)
  if not ok then return nil, plain(err) end
  return rq.quests.no(def.id)
end

local function finish(why)
  local p = play
  play = nil
  priv.encounters_hold(HOLD, false)
  local n = priv.quest_forget(PREFIX .. p.mod)
  logf("rqmod-ctl playroom: %s %s: %s; quest %s freed, %d save%s not written", p.mod, p.file, why,
    tostring(n or p.no or "-"), p.saves, p.saves == 1 and "" or "s")
end

local function place_hooks()
  if hooked then return end
  hooked = true
  -- The quest's two autosaves (自動セーブ(1): at its start and at its end) and a suspend save
  -- while it plays; the System menu's Save (自動セーブ(0)) is on the hub only, and stays.
  hook("自動セーブ", { before = function(h)
    if play and h.args[1] == 1 then
      play.saves = play.saves + 1
      h.skip, h.result = true, true
    end
  end })
  hook("中断セーブ", { before = function(h)
    if play then
      play.saves = play.saves + 1
      logf("rqmod-ctl playroom: %s %s: the suspend save is not written while a play runs", play.mod, play.file)
      h.skip, h.result = true, false
    end
  end })
  -- Every way a quest ends goes through クエスト_終了 (the map's end, a quest with no map, a start
  -- the game turned down, as with 2,500 items), after its autosave; no other quest runs meanwhile.
  hook("クエスト_終了", { after = function()
    if play then finish(play.state == "starting" and "the game did not start the quest" or "the quest ended") end
  end })
  rq.on_frame(function()
    if play and play.state == "starting" and play.no and rq.quests.current() == play.no then
      play.state = "playing"
      logf("rqmod-ctl playroom: %s %s: quest %d started in %d ms", play.mod, play.file, play.no, rq.time_ms() - play.t0)
    end
  end)
  rq.on_reset(function()
    if play then
      priv.quest_forget(PREFIX .. play.mod, true)
      priv.encounters_hold(HOLD, false)
      play = nil
    end
  end)
end

-- playroom stop: at the map's next look at the input with none, as for a fight or a touch
-- (T_Map@checkInput 2, T_Map@exec 13, then Ｔマップ割り込み), the quest ends as with the escape
-- device: its result screen, then the hub.
local function place_stop_hooks()
  if stop_hooked then return end
  stop_hooked = true
  hook("T_Map@checkInput", { after = function(h)
    if play and play.state == "stopping" and h.result == 0 and play.no == rq.quests.current() then
      play.handed = true
      h.result = 2
    end
  end })
  hook("T_Map@exec", { after = function(h)
    if play and play.handed then h.result = 13 end
  end })
  hook("Ｔマップ割り込み", { before = function(h)
    if not play or not play.handed then return end
    play.handed = false
    logf("rqmod-ctl playroom: %s %s: stopped, the quest ends as with the escape device", play.mod, play.file)
    call("クエスト終了処理", 4)
    call("Ｒ８リザルト画面", 4)
    rq.ain.set_global("◆iiq", 0)
    h.skip, h.result = true, 1
  end })
end

local function status()
  if not play then return "idle" end
  if play.state == "starting" then return ("starting %s %s"):format(play.mod, word(play.file)) end
  return ("%s %s %s %d"):format(play.state, play.mod, word(play.file), play.no)
end

local USAGE = "err usage: playroom MOD FILE [X,Z[,F]] | playroom stop | playroom status"

local function stop()
  if not play then return "err no play runs" end
  if play.state == "starting" then return "err the play's quest has not started yet: stop it on its map" end
  if play.state == "stopping" then return "ok" end
  place_stop_hooks()
  play.state = "stopping"
  return "ok"
end

-- On the play's own map: the room built again and the party walked into it.
local function again(mod, file, cell)
  if mod ~= play.mod then return "err a play of " .. play.mod .. " runs: playroom stop, then Play" end
  if play.state == "stopping" then return "err the play stops: Play again on the hub" end
  if not rq.dungeon.exploring() then
    return "err the party is not walking the map (a fight, a message or a menu): Play again when it walks"
  end
  local room, ms = build_room(mod, file, cell)
  if not room then return "err " .. ms end
  local no, why = define_quest(mod, file, room)
  if not no then return "err " .. tostring(why) end
  local ok, err = pcall(run_as_mod, mod, rq.dungeon.go, 1)
  if not ok then return "err " .. plain(err) end
  play.file, play.cell = file, cell
  logf("rqmod-ctl playroom: %s %s: built again in %d ms, the party sent into it", mod, file, ms)
  return "ok"
end

local function start(mod, file, cell)
  if rq.world.current() == nil then return "err no save is loaded: load one, then Play from the hub" end
  local q = rq.quests.current()
  if q ~= 0 then return "err quest " .. q .. " runs: end it, then Play from the hub" end
  local screen = rq.ui.get().screen
  if screen ~= "hub" and screen ~= "quests" then
    return "err the game shows the " .. tostring(screen) .. " screen: Play starts from the hub"
  end
  local t0 = rq.time_ms()
  local room, ms = build_room(mod, file, cell)
  if not room then return "err " .. ms end
  local no, why = define_quest(mod, file, room)
  if not no then
    priv.quest_forget(PREFIX .. mod)
    return "err " .. tostring(why or "the quest has no number: no free number from 303 to 500 in this save")
  end
  place_hooks()
  play = { mod = mod, file = file, cell = cell, id = PREFIX .. mod, no = no, state = "starting", t0 = t0, saves = 0 }
  priv.encounters_hold(HOLD, true)
  local ok, err = pcall(rq.quests.start, no)
  if not ok then
    finish("not started")
    return "err " .. plain(err)
  end
  logf("rqmod-ctl playroom: %s %s: room %d built in %d ms, quest %d asked to start", mod, file, room.no, ms, no)
  return "ok"
end

return function(w)
  if #w == 1 and w[1] == "status" then return status() end
  if #w == 1 and w[1] == "stop" then return stop() end
  if #w < 2 or #w > 3 then return USAGE end
  local mod, file = w[1], w[2]
  if not pcall(run_as_mod, mod, function() end) then return "err no mod " .. mod end
  local cell
  if w[3] then
    cell = parse_cell(w[3])
    if not cell then return "err " .. w[3] .. " is not a cell: X,Z or X,Z,F, 0 to 49, F one of N, E, S and W" end
  end
  if play and play.state ~= "starting" and rq.quests.current() == play.no then return again(mod, file, cell) end
  if play then return "err a play starts already: wait for its map" end
  return start(mod, file, cell)
end
