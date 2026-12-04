-- Places and the quest list by place (loader 2.81.0):
--   rq.world.place(def)       a place of a mod's own on the game's world map, by its id
--   rq.world.places()         the places the mods made
--   rq.scene.world_map(id)    the world map at a mod's place (the scene file's world_map too)
--   rq.quests.define's and edit's place: a place's id shows its name (quests.lua, priv.place_name)
--   rq.quests.list_filter(fn) which quests the game's quest list shows, for each mod
--   rq.quests.show_list(opts) the game's quest list opened, only the quests at a place
-- rq.uikit.travel_map, the map to travel on, is the kit's (uikit_map.lua).
--
-- The game's quest list (T_QuestListManager::setQuestList) is made by クエスト_一覧, which asks
-- クエスト_一覧_種類確認(no, kind) of each quest open or cleared in the list's storage (0 the list,
-- 1 the Quest Storage): an after hook answers false for a quest a filter leaves out. Its count at the
-- top (T_Quest::setText) is クエスト_発生数 plus クエスト_クリア数 for both storages; after hooks
-- count again without the quests left out. All placed by the first filter or list.
--
-- The list is opened as rq.quests.start leaves for it (modloader_scene.c): a before hook on each
-- screen's key check (the hub's, Frostbuy's, the Party's and the castle's) answers the quest tab
-- 600014, and the screen jumps to the list. A list opened so keeps its filter until T_Quest::run
-- returns; on the list itself クエスト_一覧再作成 makes it again with the filter.
local rq, priv = ...
local call, hook = rq.ain.call, rq.ain.hook

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or nil
end

local function int(v)
  return math.type(v) == "integer"
end

local function plain(msg)
  return (tostring(msg):gsub("^[%w_%.]+:%d+: ", ""))
end

local function yes(v)
  return v == true or (int(v) and v ~= 0)
end

-- ======================================================================================
-- rq.world.place and places
-- ======================================================================================

local NAME_MAX = 40
local places, order = {}, {} -- id -> { id, name, x, y, mod }; the ids in the order they came

local function bad(msg)
  error("rq.world.place: " .. msg, 3)
end

function rq.world.place(def)
  if type(def) ~= "table" then bad("expected a table { id, name, x, y }") end
  for k in pairs(def) do
    if k ~= "id" and k ~= "name" and k ~= "x" and k ~= "y" then
      bad("no field " .. tostring(k) .. ": id, name, x and y")
    end
  end
  local id = def.id
  if type(id) ~= "string" or id == "" or #id > 64 then bad("the id must be a text of 1 to 64 bytes") end
  local name = def.name
  if type(name) ~= "string" or name == "" or not utf8.len(name) or utf8.len(name) > NAME_MAX
      or name:find("[%c]") then
    bad("name must be a text of 1 to " .. NAME_MAX .. " characters, with no line break")
  end
  if not int(def.x) or def.x < 0 or def.x > 1023 then bad("x must be a whole number from 0 to 1023") end
  if not int(def.y) or def.y < 0 or def.y > 767 then bad("y must be a whole number from 0 to 767") end
  local mod = mod_id() or "?"
  local old = places[id]
  if old and old.mod ~= mod then
    bad(string.format("the id %s is %s's place; give yours another", id, old.mod))
  end
  if not old then order[#order + 1] = id end
  places[id] = { id = id, name = name, x = def.x, y = def.y, mod = mod }
  -- A quest whose place is this id shows its name: written again when a game is loaded.
  if (not old or old.name ~= name) and priv.quest_places_changed then
    pcall(priv.quest_places_changed, id)
  end
end

function rq.world.places()
  local out = {}
  for _, id in ipairs(order) do
    local p = places[id]
    out[#out + 1] = { id = p.id, name = p.name, x = p.x, y = p.y, mod = p.mod }
  end
  return out
end

-- For quests.lua and uikit_map.lua: a place by its id, or nil.
function priv.place_of(id)
  return type(id) == "string" and places[id] or nil
end

function priv.place_name(v)
  local p = type(v) == "string" and places[v]
  return p and p.name or nil
end

-- ======================================================================================
-- rq.scene.world_map with a place's id
-- ======================================================================================

local raw_world_map = rq.scene.world_map

function rq.scene.world_map(a, b, c)
  if type(a) == "string" and b == nil and c == nil then
    local p = places[a]
    if not p then
      error("rq.scene.world_map: no place with the id " .. a .. " (rq.world.place makes one)", 2)
    end
    a, b, c = p.x, p.y, p.name
  end
  local ok, err = pcall(raw_world_map, a, b, c)
  if not ok then
    local text = plain(err)
    if text:match("^expected a place") then
      text = "rq.scene.world_map: expected a place of the game's world map (1 to 40), a place's id, or x, y and a name"
    end
    error(text, 2)
  end
end

-- ======================================================================================
-- The quest list: filters, and a list opened at a place
-- ======================================================================================

local KIND = { [0] = "all", [1] = "favourites", [2] = "open", [3] = "cleared", [4] = "main", [5] = "magnum" }

local filters, filter_order = {}, {} -- mod -> fn; the mods in the order they came
local shown_now = nil   -- the list opened by show_list: { place, filter, mod }, while it shows
local wanted = nil      -- show_list's list, until the list opens
local bad_logged = {}

-- What a filter gets: the quest's number, its id when a mod made it, its place as define or edit
-- gave it (a place's id or a text, nil for a game quest no mod placed) and the list's kind.
-- The ctx's id and place are read from the game only when a filter asks for them, and kept.
local CTX = { __index = function(c, k)
  local v
  if k == "id" then
    v = priv.quest_id and priv.quest_id(rawget(c, "quest")) or nil
  elseif k == "place" then
    v = priv.quest_place and priv.quest_place(rawget(c, "quest")) or nil
  end
  if v ~= nil then rawset(c, k, v) end
  return v
end }

local function ctx_of(no, kind)
  return setmetatable({ quest = no, kind = KIND[kind] or "all" }, CTX)
end

local function ask(fn, who, ctx)
  local ok, r = pcall(fn, ctx)
  if not ok then
    if not bad_logged[who] then
      bad_logged[who] = true
      logf("rq.quests: %s's list filter raised an error, its quests are shown: %s", who, tostring(r))
    end
    return true
  end
  return r ~= false
end

-- Whether the list shows the quest (the game said yes).
local function shows(no, kind)
  local ctx
  if shown_now then
    ctx = ctx_of(no, kind)
    if shown_now.place ~= nil and ctx.place ~= shown_now.place then return false end
    if shown_now.filter and not ask(shown_now.filter, shown_now.mod, ctx) then return false end
  end
  for _, mod in ipairs(filter_order) do
    local fn = filters[mod]
    if fn then
      ctx = ctx or ctx_of(no, kind)
      if not ask(fn, mod, ctx) then return false end
    end
  end
  return true
end

local function filtering()
  return shown_now ~= nil or next(filters) ~= nil
end

-- The count over the list (T_Quest::setText, its only caller) as the game counts, without the
-- quests left out: a store's open quests, or its cleared ones.
local function count(store, cleared)
  local n, last = 0, call("クエスト_数")
  local test = cleared and "クエスト_クリア済み" or "クエスト_発生中"
  for no = 1, last do
    if yes(call(test, no)) and call("クエスト倉庫_確認", no) == store and shows(no, 0) then
      n = n + 1
    end
  end
  return n
end

-- The list's hooks, placed while a filter is set or a list opened by show_list is to come or
-- shows, and taken away after, so the list costs what it did when no mod filters it.
local list_hooked = nil -- the removers
local function hook_list()
  if list_hooked then return end
  list_hooked = {
    hook("クエスト_一覧_種類確認", { after = function(h)
      if not filtering() or not yes(h.result) then return end
      if not shows(h.args[1], h.args[2]) then h.result = false end
    end }),
    hook("クエスト_発生数", { after = function(h)
      if filtering() then h.result = count(h.args[1], false) end
    end }),
    hook("クエスト_クリア数", { after = function(h)
      if filtering() then h.result = count(h.args[1], true) end
    end }),
  }
end

local function unhook_list()
  if not list_hooked or filtering() or wanted then return end
  for _, off in ipairs(list_hooked) do pcall(off) end
  list_hooked = nil
end

-- The list on the screen made again, when it shows.
local function remake()
  local ok, screen = pcall(function() return rq.ui.get().screen end)
  if ok and screen == "quests" then pcall(call, "クエスト_一覧再作成") end
end

function rq.quests.list_filter(fn)
  if fn ~= nil and type(fn) ~= "function" then
    error("rq.quests.list_filter: expected a function, or nil to take the mod's away", 2)
  end
  local mod = mod_id() or "?"
  if fn and not filters[mod] then filter_order[#filter_order + 1] = mod end
  filters[mod] = fn
  bad_logged[mod] = nil
  if fn then hook_list() end
  if list_hooked then remake() end
  unhook_list()
end

-- ---- opening the list ----

local SCREENS = { hub = true, frostbuy = true, ["party-edit"] = true, castle = true, quests = true }
local open_hooked = false
local party_tried = false

local function leave(h)
  if wanted then
    h.skip = true
    h.result = 600014
  end
end

local function hook_open()
  if open_hooked then return end
  open_hooked = true
  hook("T_Town@checkKey", { before = leave })
  hook("T_Shop@checkKey", { before = leave })
  hook("T_Castle@checkKey", { before = leave })
  hook("T_Party@checkKey", { before = function(h)
    if not wanted or h.args[1] ~= 0 then return end
    -- The Party screen leaves only when it can close (a party of one at least): once.
    if party_tried then
      logf("rq.quests.show_list: the Party screen did not close; the list is not opened")
      wanted, party_tried = nil, false
      unhook_list()
      return
    end
    party_tried = true
    leave(h)
  end })
  hook("T_Quest@run", {
    before = function()
      shown_now, wanted, party_tried = wanted, nil, false
    end,
    after = function()
      shown_now = nil
      unhook_list()
    end,
  })
end

local SHOW = { place = true, filter = true }

function rq.quests.show_list(opts)
  if opts ~= nil and type(opts) ~= "table" then error("rq.quests.show_list: opts must be a table", 2) end
  opts = opts or {}
  for k in pairs(opts) do
    if not SHOW[k] then error("rq.quests.show_list: no field " .. tostring(k) .. ": place and filter", 2) end
  end
  if opts.place ~= nil then
    if type(opts.place) ~= "string" or opts.place == "" then
      error("rq.quests.show_list: place must be a place's id or a quest's place text", 2)
    end
  end
  if opts.filter ~= nil and type(opts.filter) ~= "function" then
    error("rq.quests.show_list: filter must be a function", 2)
  end
  if not pcall(rq.ain.global, "◆金") then error("rq.quests.show_list: no game is loaded", 2) end
  if rq.quests.current() ~= 0 then error("rq.quests.show_list: a quest is running", 2) end
  local screen = rq.ui.get().screen
  if not SCREENS[screen] then
    error("rq.quests.show_list: only from the hub, Frostbuy, the Party, the castle or the quest list, not "
      .. tostring(screen), 2)
  end
  if wanted then error("rq.quests.show_list: the list is already opening", 2) end
  hook_open()
  hook_list()
  local want = { place = opts.place, filter = opts.filter, mod = mod_id() or "?" }
  if screen == "quests" then
    shown_now = want
    remake()
    return
  end
  wanted, party_tried = want, false
end
