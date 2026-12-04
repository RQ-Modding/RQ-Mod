-- A game of its own (loader 2.79.0):
--   rq.game.own(spec)         one mod makes the game its own: its new game, the game's story shut
--   rq.game.owner()           that mod's id, or nil
--   rq.game.on_new_game(fn)   the moment a new game starts, for any mod
--   rq.game.texts(find)       the game's texts holding a text, shown or not, and why
--   rq.game.replace_text(from, to)   the game's shown texts changed (priv.texts_*, C)
--
-- The game's new game: the title's START with no autosave (タイトル_ロード) jumps to the prologue,
-- which runs quest 25 (クエスト_実行(25)); its end makes the first autosave and the hub follows.
-- Ｔ初期化 has already made the new game's state (world 1, quests 1 to 301, characters 1 and 19 in
-- the party, 22 made, 200 gold), at the boot and at each return to the title.
--
-- Built only on public calls and the loader's private as_mod:
--   before タイトル_ロード                 notes a new game when there is no autosave
--   before クエスト_実行, only quest 25    on_new_game's moment; the owner's start in the
--                                          prologue's place (its quest, or a scene and the hub)
--   before Ｑ状態, only state 1           under the switch, a game quest (1 to 301) not kept is
--                                          never opened: the game's three writers of the story
--                                          (each quest's clear, the quest list's visit, the boot's
--                                          and each load's registration) all open through it
-- A function reached by jump (the prologue, the hub) is never hooked: its after side never runs.
local rq, priv = ...
local call, hook, g, set = rq.ain.call, rq.ain.hook, rq.ain.global, rq.ain.set_global

local game = rq.game
if type(game) ~= "table" then game = {}; rq.game = game end

local PROLOGUE = 25        -- the game's first quest, which the prologue runs
local GAME_LAST = 301      -- the game's quests are 1 to 301 (Ｔ初期化's Ｑ初期化 loop)
local GAME_CHARS = { 1, 19, 22 } -- Ｔ初期化 makes these; 1 and 19 in the party

local function logf(fmt, ...)
  rq.log("rq.game: " .. string.format(fmt, ...))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or nil
end

local function int(v)
  return math.type(v) == "integer"
end

-- The game runs once its globals can be read (as the loader's guard on the C calls says it).
local function running()
  return pcall(g, "◆金")
end

local function plain(msg)
  return (tostring(msg):gsub("^[%w_]+:%d+: ", ""))
end

-- ---- the switch's state ----

local own = nil        -- { mod, keep = {[no] = true}, castle, start = {...} }
local new_list = {}    -- on_new_game callbacks: { fn, mod }
local pending = false  -- a new game started at the title, its prologue not reached yet
local allow = 0        -- > 0 while rq.quests.set_state or unlock writes: a mod's own choice
local shut_logged = {}
local save_stop = nil

-- ---- the hooks, placed by the first call that needs them ----

local start_hooked, story_hooked = false, false

local function run_new_game(quest)
  local ctx = { owner = own and own.mod or nil, quest = quest }
  for _, x in ipairs({ table.unpack(new_list) }) do
    local ok, err = pcall(x.fn, ctx)
    if not ok then logf("on_new_game (%s): %s", tostring(x.mod), tostring(err)) end
  end
end

-- The owner's party, gold, items and castle, at the new game's moment.
local function give_start(s)
  if s.party then
    local ranks, listed = {}, {}
    for _, who in ipairs(s.party) do
      local ok, iic, why = pcall(rq.chara.recruit, who)
      if ok and int(iic) then
        ranks[#ranks + 1] = iic
        local no = rq.chara.number(iic)
        if no then listed[no] = true end
      else
        logf("own (%s): start.party: %s not recruited: %s", own.mod, tostring(who),
          tostring(ok and why or plain(iic)))
      end
    end
    if #ranks > 0 then
      local ok, err = pcall(rq.party.set, ranks)
      if not ok then logf("own (%s): start.party: %s", own.mod, plain(err)) end
      for _, no in ipairs(GAME_CHARS) do
        local iic = not listed[no] and rq.chara.find(no)
        if iic then
          local fine, derr = pcall(rq.chara.dismiss, iic)
          if not fine then logf("own (%s): character %d stays: %s", own.mod, no, plain(derr)) end
        end
      end
    end
  end
  if s.gold then rq.game.set_gold(s.gold) end
  for _, item in ipairs(s.items or {}) do
    local ok, err = pcall(rq.item.give, item)
    if not ok then logf("own (%s): start.items: %s: %s", own.mod, tostring(item), plain(err)) end
  end
  if own.castle then set("◆ランス城オープン", 1) end
end

-- After a start with no quest, the game makes no save until the next quest starts: the first
-- autosave is made once the hub shows, as quest 25's end would have made it.
local function save_on_hub()
  if save_stop then return end
  local frames = 0
  save_stop = rq.on_frame(function()
    frames = frames + 1
    local ok, why = rq.saves.autosave()
    if ok or frames > 1800 or (why ~= "only on the hub" and why ~= "the game is saving"
        and why ~= "a quest is running") then
      if not ok then logf("own (%s): the new game's first autosave: %s", own.mod, tostring(why)) end
      local stop = save_stop
      save_stop = nil
      stop()
    end
  end)
end

local function hook_start()
  if start_hooked then return end
  start_hooked = true
  hook("タイトル_ロード", { before = function()
    local ok, has = pcall(call, "自動セーブファイル_あり")
    pending = ok and (has == false or has == 0)
  end })
  hook("クエスト_実行", { only = { [1] = PROLOGUE }, before = function(h)
    if not pending then return end
    pending = false
    local t0 = rq.time_ms()
    if not own then
      run_new_game(PROLOGUE)
      logf("a new game (its callbacks in %d ms)", rq.time_ms() - t0)
      return
    end
    local s = own.start
    give_start(s)
    local t1 = rq.time_ms()
    local quest = nil
    if s.quest ~= nil then
      quest = s.quest
      if type(quest) == "string" then
        local ok, n = pcall(rq.quests.no, quest)
        quest = ok and n or nil
        if not quest then logf("own (%s): start.quest %s has no number; the hub instead", own.mod, s.quest) end
      end
    end
    -- Opened first, as the game's start opens quest 25: the game marks a quest cleared at its end
    -- only when it was open.
    if quest then
      local ok, state = pcall(rq.quests.state, quest)
      if ok and state == 0 then
        local fine, err = pcall(rq.quests.set_state, quest, 1)
        if not fine then logf("own (%s): start.quest %d not opened: %s", own.mod, quest, plain(err)) end
      end
    end
    run_new_game(quest)
    logf("a new game, %s's own: %s (its start in %d ms, the callbacks in %d ms)", own.mod,
      quest and ("quest " .. quest) or (s.scene and ("the scene " .. s.scene.path) or "the hub"),
      t1 - t0, rq.time_ms() - t1)
    if quest then
      h.args[1] = quest
      return
    end
    if s.scene then
      local ok, err = pcall(priv.as_mod, own.mod, function() return rq.scene.play(s.scene.file) end)
      if not ok then
        if tostring(err):find("went to the title", 1, true) then error(err, 0) end
        logf("own (%s): start.scene %s: %s", own.mod, s.scene.path, plain(err))
      end
    end
    h.skip = true
    save_on_hub()
  end })
  hook("タイトル画面", { before = function() pending = false end })
end

local function hook_story()
  if story_hooked then return end
  story_hooked = true
  hook("Ｑ状態", { only = { [2] = 1 }, before = function(h)
    if not own or allow > 0 then return end
    local no = h.args[1]
    if not int(no) or no < 1 or no > GAME_LAST or own.keep[no] then return end
    -- Skipped either way: on a quest already open the game's write changes nothing and returns 0.
    h.skip, h.result = true, 0
    if not shut_logged[no] then
      shut_logged[no] = true
      local ok, state = pcall(rq.quests.state, no)
      if ok and state == 0 then logf("quest %d kept shut (%s's game)", no, own.mod) end
    end
  end })
  -- A mod's own call opens what it names, a game quest too.
  for _, name in ipairs({ "set_state", "unlock" }) do
    local raw = rq.quests[name]
    rq.quests[name] = function(...)
      allow = allow + 1
      local r = table.pack(pcall(raw, ...))
      allow = allow - 1
      if not r[1] then error(plain(r[2]), 2) end
      return table.unpack(r, 2, r.n)
    end
  end
end

-- ---- the calls ----

local function bad(msg)
  error("rq.game.own: " .. msg, 3)
end

local function check_who(v, where)
  if not (type(v) == "string" or (int(v) and v > 0)) then
    bad(where .. " must be a character's id or number")
  end
end

local START_KEYS = { party = true, gold = true, items = true, quest = true, scene = true }
local OWN_KEYS = { name = true, start = true, keep = true, castle = true }

function game.own(spec)
  local mod = mod_id()
  if not mod then error("rq.game.own: call it from a mod", 2) end
  if running() then
    error("rq.game.own: call it at the top level of init.lua, before the game starts", 2)
  end
  if own and own.mod ~= mod then
    error(string.format("rq.game.own: %s already made the game its own; %s cannot", own.mod, mod), 2)
  end
  if type(spec) ~= "table" then bad("expected a table") end
  for k in pairs(spec) do
    if not OWN_KEYS[k] then bad("unknown key " .. tostring(k)) end
  end
  local s = spec.start
  if s ~= nil and type(s) ~= "table" then bad("start must be a table") end
  s = s or {}
  for k in pairs(s) do
    if not START_KEYS[k] then bad("unknown key start." .. tostring(k)) end
  end
  local start = {}
  if s.party ~= nil then
    if type(s.party) ~= "table" or #s.party < 1 or #s.party > 5 then
      bad("start.party must list 1 to 5 characters")
    end
    local seen = {}
    for i, who in ipairs(s.party) do
      check_who(who, "start.party[" .. i .. "]")
      if seen[who] then bad("start.party lists " .. tostring(who) .. " twice") end
      seen[who] = true
    end
    start.party = { table.unpack(s.party) }
  end
  if s.gold ~= nil then
    if not int(s.gold) or s.gold < 0 or s.gold > 999999999 then
      bad("start.gold must be a whole number from 0 to 999,999,999")
    end
    start.gold = s.gold
  end
  if s.items ~= nil then
    if type(s.items) ~= "table" then bad("start.items must be a list of items") end
    for i, item in ipairs(s.items) do
      if not (type(item) == "string" or (int(item) and item > 0)) then
        bad("start.items[" .. i .. "] must be an item's id or number")
      end
    end
    start.items = { table.unpack(s.items) }
  end
  if s.quest ~= nil and s.scene ~= nil then bad("start takes a quest or a scene, not both") end
  if s.quest ~= nil then
    if not (type(s.quest) == "string" or (int(s.quest) and s.quest > 0 and s.quest <= 500)) then
      bad("start.quest must be a quest's id or number")
    end
    start.quest = s.quest
  end
  if s.scene ~= nil then
    if type(s.scene) ~= "string" or s.scene == "" then bad("start.scene must be a path in the mod's folder") end
    local ok, file = pcall(rq.scene.file, s.scene)
    if not ok then bad("start.scene: " .. plain(file)) end
    start.scene = { path = s.scene, file = file }
  end
  local keep = {}
  if spec.keep ~= nil then
    if type(spec.keep) ~= "table" then bad("keep must be a list of the game's quest numbers") end
    for i, no in ipairs(spec.keep) do
      if not int(no) or no < 1 or no > GAME_LAST then
        bad("keep[" .. i .. "] must be a game quest's number, 1 to " .. GAME_LAST)
      end
      keep[no] = true
    end
  end
  if spec.castle ~= nil and type(spec.castle) ~= "boolean" then bad("castle must be true or false") end
  if spec.name ~= nil then
    if type(spec.name) ~= "string" then bad("name must be a text") end
    local ok, err = pcall(rq.ui.set_window_name, spec.name)
    if not ok then bad((plain(err):gsub("^rq%.ui%.set_window_name: ", ""))) end
  elseif own and own.name then
    rq.ui.set_window_name(nil) -- the same mod's switch again, now without a name
  end
  own = { mod = mod, start = start, keep = keep, castle = spec.castle == true, name = spec.name }
  hook_start()
  hook_story()
  logf("%s makes the game its own", mod)
end

function game.owner()
  return own and own.mod or nil
end

-- ---- the game's texts (2.79.0) ----

local function check_text(v, what, name)
  if type(v) ~= "string" then error(name .. ": " .. what .. " must be a text", 3) end
end

function game.texts(find)
  check_text(find, "the text to find", "rq.game.texts")
  if find == "" then error("rq.game.texts: the text to find is empty", 2) end
  local ok, rows = pcall(priv.texts_find, find)
  if not ok then error((plain(rows):gsub("^rq%.game: ", "rq.game.texts: ")), 2) end
  return rows
end

function game.replace_text(from, to)
  check_text(from, "the text to replace", "rq.game.replace_text")
  check_text(to, "the new text", "rq.game.replace_text")
  if from == "" then error("rq.game.replace_text: the text to replace is empty", 2) end
  local ok, lines, texts, ms = pcall(priv.texts_replace, from, to)
  if not ok then error((plain(lines):gsub("^rq%.game: ", "rq.game.replace_text: ")), 2) end
  logf("%s: replace_text %q with %q: %d message lines, %d texts of the code (%d ms)",
    mod_id() or "?", from, to, lines, texts, ms)
  return lines + texts
end

function game.on_new_game(fn)
  if type(fn) ~= "function" then error("rq.game.on_new_game: expected a function", 2) end
  hook_start()
  local x = { fn = fn, mod = mod_id() }
  new_list[#new_list + 1] = x
  return function()
    for i, y in ipairs(new_list) do
      if y == x then table.remove(new_list, i) return end
    end
  end
end
