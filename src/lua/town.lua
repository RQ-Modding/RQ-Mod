-- rq.town (loader 2.81.0): a hub of a mod's own, shown in the game's hub's place.
--   rq.town.define(def)   a town: its picture, its music and its places (tabs)
--   rq.town.go(id)        the town the hub shows from now on, kept with the save; nil the game's hub
--   rq.town.current()     the town the save shows
--   rq.town.towns()       the towns the mods defined
--
-- The game's hub is T_Town (C_Town.jaf): #ゲーム_メイン loops on 画面_クリア, システム曲_再生 and
-- g_sTown.run(), which makes the hub (T_Town::create: the picture of the four columns 11001 on
-- m_spBase at z 1, the columns as the buttons 600011 to 600014 of m_sButton, keys F1 to F4, and the
-- system bar), then waits in checkSelect (checkInput, then checkKey, each pass) and gives exec the
-- id chosen: 600011 to 600014 leave the hub for the castle, Frostbuy, the Party screen and the
-- quest list, which come back to it; an id over 900000 is the system bar's (900002 the Vault,
-- 900003 Trivia), run inside exec, the hub staying.
--
-- A town of a mod's own is drawn over that hub, which goes on running under it:
--   after T_Town@create     the town the save shows: the columns hidden (T_Button answers no mouse
--                           and no key while hidden) and the town's picture set on the hub's own
--                           sprite m_spBase (stretchCg to 1024 × 588, its middle kept), so it takes
--                           part in the game's fades; no picture: the hub's darkened, as the other
--                           screens lay it
--   before T_Town@delete    forget it
--   before T_Town@checkInput   the hub takes input (each pass): the tabs are drawn only then
--   before T_Town@checkKey  a place going to a game screen answers its id, as a click would; a town
--                           changed while the hub shows answers REDO
--   before T_Town@exec      REDO only (`only`, checked in C): answers true with no id, so the hub's
--                           loop makes the hub again, the town's music and picture with it
--   before T_Shop/T_Quest/T_Party/T_Castle@create   the town the save shows is read again
--                           (gamebutton.lua's after hooks ask priv.town_own)
--   after T_Shop/T_Quest/T_Party/T_Castle@create    the game's tabs to screens the town has no
--                           place for (shown and enabled) are hidden on that screen, and drawn over
--                           in its picture, where they are drawn (the hub's top there in their place)
--   after T_Shop/T_Party@createBase   the picture made again (a mode, a layout): drawn over again
--   rq.on_frame (a kit part, before the mods')   the tabs at the top (the town tabs' look) and the
--                           page or shop of the place open, under them
-- Its music: music.lua asks priv.town_music_of() at each town moment (システム曲_再生). The game's
-- 音楽_再生 plays nothing when its track already plays (the town's own, 101, 105 or 106), so a before
-- hook on システム曲_再生 makes the game's playing number _音楽 none when the music wanted changed
-- since the last town moment (another town, or the game's hub again): the track is played again,
-- with the game's crossfade, and music.lua puts the town's music on it.
-- The town shown is kept in the loader's part of rq.savedata ("rq:loader", key "town"), so a save
-- loads on its town; an id no mod defines now shows the game's hub, and is kept.
local rq, ui, kit, priv = ...
local hud, input = rq.hud, rq.input
local call, method, hook = rq.ain.call, rq.ain.method, rq.ain.hook
local interact, show, id_of, frame, with = kit.interact, kit.show, kit.id_of, kit.frame, kit.with
local H = kit.hub
local floor = math.floor

local town = {}
rq.town = town

local SAVE_MOD, SAVE_KEY = "rq:loader", "town"
local HUB_W, HUB_H = 1024, 588
local TAB_Y, TAB_H = 8, 45
local MOST = 6
local NAME_MAX, LABEL_MAX = 40, 40
-- The hub left and made again: exec answers true with no id (T_Town::run's nRet stays 0), and the
-- loop's switch goes round.
local REDO = 600099
local KEY_F1 = 112
-- No track: what music.lua writes into _音楽 for the game to play its track again.
local NO_TRACK = -2147483648
local GO = { castle = 600011, frostbuy = 600012, party = 600013, quests = 600014, vault = 900002, trivia = 900003 }
local GO_NAMES = "castle, frostbuy, party, quests, vault or trivia"
local BUTTONS = { "g_sTown", "m_sButton" }
local BASE = { "g_sTown", "m_spBase" }
-- The other screens of the town: their tabs (街マップ_タブ作成, 256 by 45 at y 8 from x 0 in the
-- order 600011 to 600014), their picture (街マップ_土台作成: the top 53 rows of the hub's picture
-- 11001 with the screen's own laid over it, the tabs drawn in it) and their own tab. A screen that
-- makes its picture again (Frostbuy's BUY and SELL, the Party screen's layouts) does it in
-- `remake`; the Party screen has the town's tabs in its modes 1 and 9 only, and its layouts show
-- every button again after it (`again`).
local SCREENS = {
  { create = "T_Shop@create", remake = "T_Shop@createBase", path = { "g_sShop", "m_sButton" },
    base = { "g_sShop", "m_spBase" }, cg = 11101, own = 600012 },
  { create = "T_Quest@create", path = { "g_sQuest", "m_sButton2" }, base = { "g_sQuest", "m_spBase" }, cg = 11011,
    own = 600014 },
  { create = "T_Party@create", remake = "T_Party@createBase", modes = { [1] = true, [9] = true },
    again = "T_Party@setLayout", path = { "g_sParty", "m_sButton" }, base = { "g_sParty", "m_spBase" }, cg = 11051,
    own = 600013 },
  { create = "T_Castle@create", path = { "g_sCastle", "m_sButton" }, base = { "g_sCastle", "m_spBase" }, cg = 11151,
    own = 600011 },
}
local TAB_W = 256
-- No picture: the hub's, darkened as the other screens' backgrounds lay it over the hub (11011,
-- 11101: 0,47,33 at 179).
local DEFAULT_BG, DIM = 11001, { 0, 47, 33, 179 }

local TOWN_FIELD = { id = true, name = true, background = true, music = true, places = true }
local PLACE_FIELD = { id = true, label = true, tip = true, go = true, place = true, shop = true, page = true,
  title = true, on_click = true, shown = true, enabled = true }

local towns, order = {}, {} -- id -> the town; the ids in the order they came
local tn = {
  hooked = false,
  made = false,      -- the hub exists (after T_Town@create, until delete)
  input_at = -1000,  -- rq.time_ms() of the hub's last checkInput
  cur = nil,         -- the town the save shows, or nil
  cur_id = nil,      -- the id the save keeps, defined or not
  shown = nil,       -- the town the hub was made with
  redo = false,      -- the hub is made again at its next key check
  want = nil,        -- the id its next key check answers (a place going to a game screen)
  open = nil,        -- the place whose page or shop shows
  next_ask = 0,
  keys = {},         -- F1 to F4 down at the last update
  held = {},         -- the place each of F1 to F4 was pressed on, picked when it is let go
  music = "game",    -- the music played at the last town moment: the game's, or a town's
  warned = {},
}

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or nil
end

local function int(v) return math.type(v) == "integer" end

local function plain(msg)
  return (tostring(msg):gsub("^[^\n:]+:%d+: ", ""))
end

local function m(path, name, ...)
  local ok, r = pcall(method, path, name, ...)
  if ok then return r end
  return nil
end

local function text_ok(v, most)
  return type(v) == "string" and v ~= "" and utf8.len(v) ~= nil and utf8.len(v) <= most and not v:find("%c")
end

-- ---- The town the save shows ----

local function saved_id()
  local ok, v = pcall(priv.as_mod, SAVE_MOD, function() return rq.savedata.get(SAVE_KEY) end)
  return ok and type(v) == "string" and v or nil
end

local function refresh()
  local id = saved_id()
  tn.cur_id, tn.cur = id, id and towns[id] or nil
  if id and not tn.cur and not tn.warned[id] then
    tn.warned[id] = true
    logf("rq.town: the save shows the town %s, which no mod defines now: the game's hub shows", id)
  end
end

-- For gamebutton.lua: the hub shows (or will) a town of a mod's own.
function priv.town_own()
  return tn.cur ~= nil
end

-- For music.lua, at each town moment: the music of the town the save shows.
function priv.town_music_of()
  refresh()
  return tn.cur and tn.cur.music_spec or nil
end

-- ---- The places' state ----

-- A place's shown or enabled: true, false, or what its function answers (an error logged once and
-- read as false).
local function ask(p, key)
  local v = p[key]
  if v == nil then return true end
  if type(v) == "boolean" then return v end
  local ok, r = pcall(v)
  if not ok then
    if not p.bad then
      p.bad = true
      logf("rq.town %s, place %s: %s: %s", p.town.id, p.id, key, tostring(r))
    end
    return false
  end
  return r == true
end

-- The game screen a place goes to can be reached now: the castle once it is open, Trivia once the
-- game has some (as the system bar asks).
local function reachable(p)
  if p.go == "castle" then return call("ランス城_オープン確認") == true end
  if p.go == "trivia" then return call("まめ知識_あり") == true end
  return true
end

local function ask_all(t)
  for _, p in ipairs(t.places) do
    p.shown_now = ask(p, "shown")
    local on = p.shown_now and ask(p, "enabled")
    if on and p.go then
      local ok, r = pcall(reachable, p)
      on = ok and r
    end
    p.enabled_now = on
  end
end

-- ---- The hub ----

-- The hub just made: the town the save shows on it, or the game's hub as it is.
local function apply()
  tn.made, tn.redo, tn.want, tn.open = true, false, nil, nil
  local t = tn.cur
  tn.shown = t
  if not t then return end
  tn.next_ask = 0
  -- A key still down from the screen before is not a press.
  for i = 1, 4 do tn.keys[i], tn.held[i] = input.key(KEY_F1 + i - 1), nil end
  -- Its columns hidden: the hub's buttons answer no mouse and no key while hidden.
  m(BUTTONS, "T_ButtonGroup@setShow", false)
  -- The town's picture on the hub's own sprite. A sprite given a CG starts again at 0,0 and z 0,
  -- not shown.
  local bg = t.background or DEFAULT_BG
  if not m(BASE, "T_Sprite@stretchCg", bg, HUB_W, HUB_H) then
    if not t.bg_warned then
      t.bg_warned = true
      logf("rq.town %s: the game has no CG %d for its picture: the hub's shows", t.id, bg)
    end
    bg = DEFAULT_BG
    m(BASE, "T_Sprite@stretchCg", bg, HUB_W, HUB_H)
  end
  if bg == DEFAULT_BG then m(BASE, "T_Sprite@blendColor", DIM[1], DIM[2], DIM[3], DIM[4]) end
  m(BASE, "T_Sprite@setPos", 0, 0)
  m(BASE, "T_Sprite@setZ", 1)
  m(BASE, "T_Sprite@setShow", 1)
end

-- The game's tabs on a screen of the town that no place of the town can be picked for now.
local function unreached(s)
  local t = tn.cur
  if not t then return {} end
  ask_all(t)
  local reach = {}
  for _, p in ipairs(t.places) do
    if p.go and p.enabled_now and GO[p.go] < 900000 then reach[GO[p.go]] = true end
  end
  local out = {}
  for id = 600011, 600014 do
    if id ~= s.own and not reach[id] then out[#out + 1] = id end
  end
  return out
end

-- What a tab leaves when it is taken away: the band over the tabs (the screen's picture's rows 0 to
-- 7, laid over the hub's as 街マップ_土台作成 lays them) repeated down the tab's place, so no tab
-- shows there. Made once a screen and place.
local gaps = {}
local function gap(s, x)
  local key = s.cg .. "." .. x
  local cg = gaps[key]
  if cg == nil then
    local layers = {}
    for y = 0, TAB_H - 1, TAB_Y do
      local h = math.min(TAB_Y, TAB_H - y)
      layers[#layers + 1] = { cg = DEFAULT_BG, src = { x, 0, TAB_W, h }, y = y }
      layers[#layers + 1] = { cg = s.cg, src = { x, 0, TAB_W, h }, y = y }
    end
    local ok, r = pcall(rq.image.compose, "rq.town.gap." .. key, layers, { w = TAB_W, h = TAB_H })
    cg = ok and r or false
    if not ok then logf("rq.town: the place of a tab taken away was not made: %s", plain(r)) end
    gaps[key] = cg
  end
  return cg
end

-- The tabs taken away drawn over in the screen's picture.
local function paint(s, ids)
  for _, id in ipairs(ids) do
    local x = (id - 600011) * TAB_W
    local cg = gap(s, x)
    if cg then m(s.base, "T_Sprite@blendCg", x, TAB_Y, cg, 255) end
  end
end

-- A game screen of the town made its tabs: those no place of the town can be picked for now are
-- hidden (a hidden button takes no mouse and no key) and drawn over.
local function screen_tabs(s)
  if not tn.cur then return end
  local ids, shown = unreached(s), false
  for id = 600011, 600014 do
    local i = id ~= s.own and m(s.path, "T_ButtonGroup@getButtonIndex", id)
    if int(i) and i >= 0 then shown = true end
  end
  -- A screen with none of the town's tabs (the Party screen opened from a quest) is left alone.
  if not shown then return end
  for _, id in ipairs(ids) do
    local i = m(s.path, "T_ButtonGroup@getButtonIndex", id)
    if int(i) and i >= 0 then m(s.path, "T_ButtonGroup@setButtonShow", id, false) end
  end
  paint(s, ids)
end

local function install()
  if tn.hooked then return end
  tn.hooked = true
  hook("T_Town@create", { before = refresh, after = apply })
  hook("システム曲_再生", { before = function()
    refresh()
    local t = tn.cur
    local want = t and t.music_spec and (t.mod .. ":" .. tostring(t.music)) or "game"
    if want ~= tn.music then pcall(rq.ain.set_global, "_音楽", NO_TRACK) end
    tn.music = want
  end })
  hook("T_Town@delete", { before = function()
    tn.made, tn.shown, tn.open, tn.want, tn.redo = false, nil, nil, nil, false
  end })
  hook("T_Town@checkInput", { before = function() tn.input_at = rq.time_ms() end })
  hook("T_Town@checkKey", { before = function(h)
    if h.skip or not tn.made then return end
    if tn.redo then
      tn.redo, tn.want = false, nil
      h.skip, h.result = true, REDO
    elseif tn.want then
      h.skip, h.result = true, tn.want
      tn.want = nil
    end
  end })
  hook("T_Town@exec", { only = { [1] = REDO }, before = function(h)
    h.skip, h.result = true, true
  end })
  for _, s in ipairs(SCREENS) do
    hook(s.create, { before = refresh, after = function() screen_tabs(s) end })
    -- The screen's picture made again after its create (a mode or a layout): the tabs drawn over
    -- again. Inside create the tabs are made after it, and screen_tabs draws them.
    if s.remake then
      hook(s.remake, { after = function(h)
        if not tn.cur or (s.modes and not s.modes[h.args[1]]) then return end
        local made = false
        for id = 600011, 600014 do
          local i = id ~= s.own and m(s.path, "T_ButtonGroup@getButtonIndex", id)
          if int(i) and i >= 0 then made = true end
        end
        if made then paint(s, unreached(s)) end
      end })
    end
    if s.again then hook(s.again, { after = function() screen_tabs(s) end }) end
  end
  -- A town defined while the hub shows (from a job or a callback): the hub was made before the
  -- hooks, so it is made again if the save shows a town.
  refresh()
  local idx = m(BUTTONS, "T_ButtonGroup@getButtonIndex", 600012)
  if int(idx) and idx >= 0 then
    tn.made = true
    if tn.cur then tn.redo = true end
  end
end

-- ---- The places ----

local function close_open()
  tn.open = nil
end

-- A place picked, by a click or its key.
local function choose(t, p)
  if p.go then
    close_open()
    if p.go == "quests" and p.place then
      local ok, err = pcall(rq.quests.show_list, { place = p.place })
      if not ok then logf("rq.town %s, place %s: the quest list: %s", t.id, p.id, plain(err)) end
    else
      tn.want = GO[p.go]
    end
  elseif p.shop or p.page then
    tn.open = p
  elseif p.on_click then
    local fn = p.on_click
    rq.spawn(function()
      local ok, err = pcall(fn, t.id, p.id)
      if not ok then logf("rq.town %s, place %s: on_click: %s", t.id, p.id, tostring(err)) end
    end)
  end
end

-- The town tabs: as rq.uikit.tabs' "town" style draws them, the open place's tab current, a place
-- not enabled greyed.
local tab_style, current_style
local function styles()
  if tab_style then return tab_style, current_style end
  local st = H.style_of("tabs", "town")
  tab_style = { normal = st.normal, hover = st.normal, text = st.text, fit = st.fit, pad = st.pad, cover = st.cover }
  current_style = st
  return tab_style, current_style
end

local function draw_tabs(t, live)
  local list = {}
  for _, p in ipairs(t.places) do
    if p.shown_now then list[#list + 1] = p end
  end
  local n = #list
  if n == 0 then return end
  local st, cur = styles()
  local pitch = n <= 4 and 256 or floor(HUB_W / n)
  for i, p in ipairs(list) do
    local x, w = (i - 1) * pitch + 4, pitch - 8
    local key = t.id .. "-" .. p.id
    local id = id_of({ id = "town-tab:" .. key }, "tab")
    local current = tn.open == p
    local disabled = not p.enabled_now
    local clicked
    if current then
      ui.draw(cur.current, x, TAB_Y, w, TAB_H)
      local ts = H.fitted(p.label, cur.text, cur.fit, w - 2 * cur.pad)
      hud.text(x, TAB_Y, p.label, with(ts, { w = w, h = TAB_H, align = "center", valign = "center" }))
      interact(id, x, TAB_Y, w, TAB_H, false, { nav = false, tip = p.tip })
    else
      _, clicked = H.styled(st, p.label, x, TAB_Y, w, TAB_H, id, disabled, nil, { nav = false, tip = p.tip })
    end
    show("tab", key, p.label, x, TAB_Y, w, TAB_H, { selected = current, disabled = disabled })
    -- F1 to F4 for the first four, as the game's tabs. The place is picked when the key is let go:
    -- the screen it leaves for has the game's tabs on F1 to F4, which a key still down would pick.
    if i <= 4 then
      local down = input.key(KEY_F1 + i - 1)
      local usable = live and not frame.blind and not current
      if down and not tn.keys[i] and usable then
        if disabled then
          pcall(call, "効果音_エラー")
        else
          tn.held[i] = p
        end
      elseif not down and tn.keys[i] and tn.held[i] == p and usable and not disabled then
        kit.play("click")
        clicked = true
      end
      if not down then tn.held[i] = nil end
      tn.keys[i] = down
    end
    if clicked and not current then choose(t, p) end
  end
  for i = n + 1, 4 do tn.keys[i], tn.held[i] = nil, nil end
end

-- The open place's page or shop; false once it closed. An error closes it, logged once.
local function draw_open(t, p)
  local ok, open = pcall(function()
    if p.shop then return ui.shop(p.shop) end
    return ui.page({ id = "town-" .. t.id .. "-" .. p.id, title = p.title or p.label }, p.page)
  end)
  if not ok then
    logf("rq.town %s, place %s: %s", t.id, p.id, plain(open))
    return false
  end
  return open
end

rq.on_frame(function()
  local t = tn.made and tn.shown
  if not t then return end
  local now = rq.time_ms()
  local live = now - tn.input_at < 300
  -- Not while the hub takes no input (the Vault, Trivia, the SYSTEM menu run inside it), unless a
  -- place shows: its page holds the mouse and the keys, so only its own dialogs come over it.
  if not live and not tn.open then
    -- A key down now is not a press when the hub takes input again.
    for i = 1, 4 do tn.keys[i], tn.held[i] = input.key(KEY_F1 + i - 1), nil end
    return
  end
  if frame.covered then return end
  if now >= tn.next_ask then
    tn.next_ask = now + 200
    ask_all(t)
    if tn.open and not (tn.open.shown_now and tn.open.enabled_now) then close_open() end
  end
  draw_tabs(t, live)
  local p = tn.open
  if p and not draw_open(t, p) and tn.open == p then close_open() end
end)

-- ---- The calls ----

local function bad(msg)
  error("rq.town.define: " .. msg, 3)
end

local function check_place(p, i, ids)
  local where = "places[" .. i .. "]"
  if type(p) ~= "table" then bad(where .. " must be a table") end
  for k in pairs(p) do
    if not PLACE_FIELD[k] then
      bad(where .. ": no field " .. tostring(k)
        .. ": id, label, tip, go, place, shop, page, title, on_click, shown and enabled")
    end
  end
  local id = p.id
  if id == nil then
    id = tostring(i)
  elseif type(id) ~= "string" or not id:match("^[%w_%-]+$") or #id > 32 then
    bad(where .. ": id must be a text of 1 to 32 letters, digits, - or _")
  end
  if ids[id] then bad(where .. ": the id " .. id .. " is another place's") end
  ids[id] = true
  if not text_ok(p.label, LABEL_MAX) then
    bad(where .. ": label must be a text of 1 to " .. LABEL_MAX .. " characters, with no line break")
  end
  if p.tip ~= nil and type(p.tip) ~= "string" then bad(where .. ": tip must be a text") end
  if p.title ~= nil and not text_ok(p.title, LABEL_MAX) then
    bad(where .. ": title must be a text of 1 to " .. LABEL_MAX .. " characters, with no line break")
  end
  local n = 0
  for _, k in ipairs({ "go", "shop", "page", "on_click" }) do
    if p[k] ~= nil then n = n + 1 end
  end
  if n ~= 1 then bad(where .. ": give one of go, shop, page and on_click") end
  if p.go ~= nil and not GO[p.go] then bad(where .. ": go must be " .. GO_NAMES) end
  if p.place ~= nil then
    if p.go ~= "quests" then bad(where .. ": place goes with go = \"quests\"") end
    if type(p.place) ~= "string" or p.place == "" then
      bad(where .. ": place must be a place's id or a quest's place text")
    end
  end
  if p.shop ~= nil then
    if type(p.shop) ~= "table" then bad(where .. ": shop must be a table, as rq.uikit.shop takes") end
    local ok, err = pcall(kit.shop_check, p.shop)
    if not ok then bad(where .. ": shop: " .. plain(err):gsub("^uikit%.shop: ", "")) end
  end
  if p.page ~= nil and type(p.page) ~= "function" then bad(where .. ": page must be a function") end
  if p.on_click ~= nil and type(p.on_click) ~= "function" then bad(where .. ": on_click must be a function") end
  if p.title ~= nil and p.page == nil then bad(where .. ": title goes with page") end
  for _, k in ipairs({ "shown", "enabled" }) do
    local v = p[k]
    if v ~= nil and type(v) ~= "boolean" and type(v) ~= "function" then
      bad(where .. ": " .. k .. " must be true, false or a function")
    end
  end
  return id
end

function town.define(def)
  if type(def) ~= "table" then bad("expected a table { id, places, ... }") end
  for k in pairs(def) do
    if not TOWN_FIELD[k] then bad("no field " .. tostring(k) .. ": id, name, background, music and places") end
  end
  local id = def.id
  if type(id) ~= "string" or id == "" or #id > 64 or id:find("%c") then
    bad("the id must be a text of 1 to 64 bytes")
  end
  local mod = mod_id() or "?"
  local old = towns[id]
  if old and old.mod ~= mod then bad(string.format("the id %s is %s's town; give yours another", id, old.mod)) end
  if def.name ~= nil and not text_ok(def.name, NAME_MAX) then
    bad("name must be a text of 1 to " .. NAME_MAX .. " characters, with no line break")
  end
  if def.background ~= nil and not (int(def.background) and def.background > 0) then
    bad("background must be a CG number")
  end
  local music_spec
  if def.music ~= nil then
    if not int(def.music) and type(def.music) ~= "string" then
      bad("music must be a game track's number or a sound file in the mod's folder")
    end
    local ok, spec = pcall(priv.town_music_check, def.music)
    if not ok then bad("music: " .. plain(spec)) end
    music_spec = spec
  end
  if type(def.places) ~= "table" or #def.places < 1 or #def.places > MOST then
    bad("places must be a list of 1 to " .. MOST .. " places")
  end
  local t = { id = id, mod = mod, name = def.name or id, background = def.background, music = def.music,
    music_spec = music_spec, places = {} }
  local ids = {}
  for i, p in ipairs(def.places) do
    local pid = check_place(p, i, ids)
    t.places[i] = { town = t, id = pid, label = p.label, tip = p.tip, go = p.go, place = p.place, shop = p.shop,
      page = p.page, title = p.title, on_click = p.on_click, shown = p.shown, enabled = p.enabled }
  end
  if not old then order[#order + 1] = id end
  towns[id] = t
  install()
  refresh()
  if tn.made then
    if tn.shown and tn.shown.id == id then
      -- The town the hub shows defined again: its tabs at once, and the hub made again for a new
      -- picture or music.
      local was = tn.shown
      tn.shown, tn.open, tn.next_ask = t, nil, 0
      if was.background ~= t.background or was.music ~= t.music then tn.redo = true end
    elseif tn.shown ~= tn.cur then
      -- The town the save names, defined while the game's hub shows: the hub made again with it.
      tn.redo = true
    end
  end
end

function town.go(id)
  if id ~= nil then
    if type(id) ~= "string" then error("rq.town.go: expected a town's id, or nil for the game's hub", 2) end
    if not towns[id] then error("rq.town.go: no town with the id " .. id .. " (rq.town.define makes one)", 2) end
  end
  if not (rq.world and rq.world.current and rq.world.current()) then
    error("rq.town.go: no game is loaded", 2)
  end
  local ok, err = pcall(priv.as_mod, SAVE_MOD, function() rq.savedata.set(SAVE_KEY, id) end)
  if not ok then error("rq.town.go: " .. plain(err), 2) end
  if id then install() end
  refresh()
  if tn.made and tn.shown ~= tn.cur then tn.redo = true end
end

function town.current()
  if not (rq.world and rq.world.current and rq.world.current()) then return nil end
  refresh()
  return tn.cur and tn.cur.id or nil
end

function town.towns()
  local out = {}
  for _, id in ipairs(order) do
    local t = towns[id]
    local places = {}
    for i, p in ipairs(t.places) do
      places[i] = { id = p.id, label = p.label,
        kind = p.go and "go" or p.shop and "shop" or p.page and "page" or "click", go = p.go }
    end
    out[#out + 1] = { id = t.id, mod = t.mod, name = t.name, background = t.background, music = t.music,
      places = places }
  end
  return out
end
