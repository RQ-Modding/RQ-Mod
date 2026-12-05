-- CG mode's entries of a mod's own (loader 2.82.0):
--   rq.cgmode.add(def)       an entry in the game's CG mode: its picture, extra pictures, thumbnail
--                            and a recollection
--   rq.cgmode.unlock(id)     unlocked, as a scene that shows its picture unlocks it
--   rq.cgmode.lock(id)       locked again
--   rq.cgmode.entries()      the mods' entries with their numbers and state
--   rq.cgmode.replaying()    true while a recollection of a mod's entry plays
--
-- The game's CG mode (ＣＧモード_実行): ＴＣＧモード初期化 writes ◆ＣＧ／サムネイル, ◆ＣＧ／番号 and
-- ◆ＣＧ／回想 (arrays of 301) for each of its 219 entries the player unlocked, ＣＧモード_最大数 is
-- ◆ＣＧモードの表示総数 (219), and g_sCgMode.run shows 20 tiles a page under a mini-map
-- (T_CgModeLight: 220 dots, 55 columns of 4, the grid drawn in CG 12251). A tile shows its picture
-- by ＴＣＧ記録閲覧(no), its recollection by Ｔ回想記録閲覧(no); a tile seen is g_abCgMode[no - 1]
-- (220 of them, in GameFlags.asd), set by ＣＧモード見た_設定. The game unlocks a picture by showing
-- it: Ｐ＿ＣＧ設定 registers its name ("%d") in CGMode.asd (PassRegister 0), ＣＧモード_確認 asks.
--
-- The mods' entries come after the game's (220 to 300), or from 1 in a game of a mod's own
-- (rq.game.own), whose CG mode leaves the game's out. After ＴＣＧモード初期化 their rows are written
-- and the count set; after ＣＧモード_実行 the count is the game's again and their rows are emptied,
-- so nothing of theirs goes into a save. An entry is unlocked when its key ("rq:<mod>:<id>") is in
-- CGMode.asd, or when the game registered its picture's number (a scene showed it); its seen flag
-- and its views are kept by key in the loader's part of rq.store, beside GameFlags.asd. Past 220
-- entries the mini-map is drawn closer: T_CgModeLight's arrays as long as the count, its columns
-- narrower (getPosX), its picture, frame and dots composed, the columns' buttons made here.
local rq, priv = ...
local call, hook, method = rq.ain.call, rq.ain.hook, rq.ain.method
local global, set_global = rq.ain.global, rq.ain.set_global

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

local function is_file(v)
  local mt = getmetatable(v)
  return type(mt) == "table" and mt.__name == "rq.SceneFile"
end

local cgmode = {}
rq.cgmode = cgmode

local MAX_NO = 300        -- the game's three arrays hold 1 to 300
local GAME_MINIMAP = 220  -- T_CgModeLight's arrays
local MIN_OWN = 20        -- a game of its own shows at least a page (the game's page math wants 20)
local MAX_EXTRA = 16
local THUMB_W, THUMB_H = 192, 144
local STORE_MOD, STORE_PREFIX = "rq:loader", "cgmode:"
local ID_CHARS = "^[%w_%-%.]+$"

local entries, order = {}, {} -- key -> entry; the keys in the order they came

-- ======================================================================================
-- The state kept beside the saves: an entry's seen flag and views, one number by its key in the
-- loader's part of rq.store (views * 2, plus 1 when seen)
-- ======================================================================================

local function store_read(key)
  local ok, v = pcall(priv.as_mod, STORE_MOD, rq.store.get, STORE_PREFIX .. key)
  if ok and int(v) and v >= 0 then return { seen = v % 2 == 1, views = v // 2 } end
  return { seen = false, views = 0 }
end

local function store_write(key, st)
  local ok, err = pcall(priv.as_mod, STORE_MOD, rq.store.set, STORE_PREFIX .. key, st.views * 2 + (st.seen and 1 or 0))
  if not ok then logf("cgmode: cannot keep %s's seen flag: %s", key, plain(err)) end
end

-- ======================================================================================
-- Unlocked: the entry's key in CGMode.asd, or its picture's number registered by the game
-- ======================================================================================

local function registered(text)
  local ok, r = pcall(call, "ＣＧモード確認", text)
  return ok and r == true
end

local function shown_by_game(no)
  local ok, r = pcall(call, "ＣＧモード_確認", no)
  return ok and r == true
end

local replaying = false

-- keep: a picture the game showed makes the key too, so the entry stays unlocked if its number moves.
local function unlocked(e, keep)
  if registered(e.key) then return true end
  if shown_by_game(e.cg) then
    if keep and not replaying then pcall(call, "ＣＧモード登録", e.key) end
    return true
  end
  return false
end

local function extra_open(e, k)
  return registered(e.key .. ":" .. k) or shown_by_game(e.extras[k])
end

-- ======================================================================================
-- rq.cgmode.add
-- ======================================================================================

local function bad(msg, level)
  error("rq.cgmode.add: " .. msg, level or 3)
end

-- A CG number, or a path in the mod's folder added as the mod's picture under key.
local function picture(key, v, what, opts)
  if int(v) then
    if v <= 0 then bad(what .. " must be a CG number above 0 or a path in the mod's folder", 4) end
    return v
  end
  if type(v) == "string" and v ~= "" then
    local ok, r = pcall(rq.image.add, key, v, opts)
    if not ok then bad(what .. ": " .. plain(r), 4) end
    return r
  end
  bad(what .. " must be a CG number or a path in the mod's folder", 4)
end

local FIELDS = { id = true, cg = true, extra = true, thumb = true, scene = true, at = true }
local hook_more -- below: the hooks on the screen, placed by the first entry

function cgmode.add(def)
  if type(def) ~= "table" then bad("expected a table { id, cg, extra, thumb, scene, at }") end
  for k in pairs(def) do
    if not FIELDS[k] then bad("no field " .. tostring(k) .. ": id, cg, extra, thumb, scene and at") end
  end
  local id = def.id
  if type(id) ~= "string" or #id < 1 or #id > 64 or not id:find(ID_CHARS) then
    bad("the id must be 1 to 64 letters, digits, _, - or .")
  end
  local mod = mod_id()
  if not mod then bad("call it from a mod") end
  if def.cg == nil then bad("cg is the entry's picture: a CG number or a path in the mod's folder") end
  if def.at ~= nil and (not int(def.at) or def.at < 1 or def.at > MAX_NO) then
    bad("at must be a whole number from 1 to 300")
  end
  local extra = def.extra
  if extra ~= nil then
    if type(extra) ~= "table" then bad("extra is a list of pictures") end
    local n = #extra
    for k in pairs(extra) do
      if not int(k) or k < 1 or k > n then bad("extra is a list (it has the key " .. tostring(k) .. ")") end
    end
    if n > MAX_EXTRA then bad("extra holds at most " .. MAX_EXTRA .. " pictures") end
  end
  local key = "rq:" .. mod .. ":" .. id
  local old = entries[key]
  if not old and #order >= MAX_NO then bad("CG mode holds at most 300 entries") end
  if def.at then
    for _, k in ipairs(order) do
      local o = entries[k]
      if k ~= key and o.at == def.at then
        bad(("at %d is %s's entry %s"):format(def.at, o.mod, o.id))
      end
    end
  end
  -- The recollection: a function, or a scene file made again here with the value replay.
  local play, label = nil, nil
  local sc = def.scene
  if sc ~= nil then
    local path, from, vars = nil, nil, { replay = true }
    if type(sc) == "function" then
      play, label = sc, "a function"
    elseif type(sc) == "string" and sc ~= "" then
      path = sc
    elseif is_file(sc) then
      path, from = sc.path, sc.from
      for k, v in pairs(sc.vars or {}) do vars[k] = v end
      vars.replay = true
    else
      bad("scene is a function, a scene file or its path")
    end
    if path then
      local ok, f = pcall(rq.scene.file, path, { vars = vars, from = from })
      if not ok then bad("scene: " .. plain(f)) end
      play, label = f, path
    end
  end
  -- The pictures, the mod's when they are paths.
  local base = mod .. ":cgmode:" .. id
  local cg = picture(base, def.cg, "cg")
  local extras = {}
  for k, v in ipairs(extra or {}) do
    extras[k] = picture(base .. ":" .. k, v, ("extra[%d]"):format(k))
  end
  local thumb
  if def.thumb ~= nil then
    thumb = picture(base .. ":thumb", def.thumb, "thumb", { w = THUMB_W, h = THUMB_H, fit = "cover" })
  else
    local ok, r = pcall(rq.image.compose, base .. ":thumb", { { cg = cg, w = THUMB_W, h = THUMB_H } },
      { w = THUMB_W, h = THUMB_H })
    if not ok then bad("its thumbnail: " .. plain(r)) end
    thumb = r
  end
  local e = old or { mod = mod, id = id, key = key }
  e.cg, e.extras, e.thumb, e.play, e.label, e.at = cg, extras, thumb, play, label, def.at
  if not old then
    entries[key] = e
    order[#order + 1] = key
  end
  hook_more()
end

-- An entry of the calling mod by its id.
local function own_entry(what, id)
  if type(id) ~= "string" or id == "" then error(what .. ": expected an entry's id", 3) end
  local mod = mod_id()
  if not mod then error(what .. ": call it from a mod", 3) end
  local e = entries["rq:" .. mod .. ":" .. id]
  if not e then error(what .. ": the mod has no entry " .. id .. " (rq.cgmode.add makes one)", 3) end
  return e
end

function cgmode.unlock(id)
  local e = own_entry("rq.cgmode.unlock", id)
  local ok, err = pcall(call, "ＣＧモード登録", e.key)
  if not ok or not registered(e.key) then
    error("rq.cgmode.unlock: CG mode's file is not open yet; call it once the game runs", 2)
  end
  for k in ipairs(e.extras) do pcall(call, "ＣＧモード登録", e.key .. ":" .. k) end
end

-- A picture of a mod's, which the game registered by its number when a scene showed it.
local function mod_picture(no)
  local ok, info = pcall(rq.image.info, no)
  return ok and type(info) == "table" and info.mod == true
end

function cgmode.lock(id)
  local e = own_entry("rq.cgmode.lock", id)
  priv.cgmode_forget(e.key)
  if mod_picture(e.cg) then priv.cgmode_forget(tostring(e.cg)) end
  for k, no in ipairs(e.extras) do
    priv.cgmode_forget(e.key .. ":" .. k)
    if mod_picture(no) then priv.cgmode_forget(tostring(no)) end
  end
end

function cgmode.replaying()
  return replaying
end

-- ======================================================================================
-- The entries' numbers: those with at first, the others in the order they came
-- ======================================================================================

local warned = {}

local function place(first, quiet)
  local taken, left = {}, {}
  for _, k in ipairs(order) do
    local e = entries[k]
    if e.at and e.at >= first then
      taken[e.at] = e
    else
      if e.at and not quiet and not warned[k .. "@"] then
        warned[k .. "@"] = true
        logf("cgmode (%s): %s's at %d is among the game's entries; it takes the next free number",
          e.mod, e.id, e.at)
      end
      left[#left + 1] = e
    end
  end
  local no = first
  for _, e in ipairs(left) do
    while taken[no] do no = no + 1 end
    if no > MAX_NO then
      if not quiet and not warned[e.key] then
        warned[e.key] = true
        logf("cgmode (%s): no room for %s: CG mode holds 300 entries", e.mod, e.id)
      end
    else
      taken[no] = e
      no = no + 1
    end
  end
  return taken
end

local function owner()
  local ok, o = pcall(function() return rq.game.owner and rq.game.owner() end)
  return ok and o or nil
end

local GAME_COUNT = "◆ＣＧモードの表示総数"
local game_count = 219
local state = {}       -- key -> { seen, views }, read when CG mode shows
local dirty = {}       -- the keys whose state changed while it shows

function cgmode.entries()
  local own = owner()
  local taken = place(own and 1 or game_count + 1, true)
  local no_of = {}
  for no, e in pairs(taken) do no_of[e] = no end
  local out = {}
  for _, k in ipairs(order) do
    local e = entries[k]
    local s = state[k] or store_read(k)
    local extra = {}
    for i, no in ipairs(e.extras) do extra[i] = no end
    out[#out + 1] = {
      mod = e.mod, id = e.id, no = no_of[e], cg = e.cg, extra = extra, thumb = e.thumb,
      scene = e.play ~= nil, unlocked = unlocked(e, false), seen = s.seen, views = s.views,
    }
  end
  return out
end

-- ======================================================================================
-- The screen: rows written after ＴＣＧモード初期化, emptied after ＣＧモード_実行
-- ======================================================================================

local active = false   -- CG mode shows the mods' entries
local own_now = false  -- in a game of a mod's own: the game's entries left out
local shown = {}       -- number -> entry, while CG mode shows
local mini = nil       -- the mini-map drawn closer, past 220 entries

local ROWS = { "◆ＣＧ／サムネイル", "◆ＣＧ／番号", "◆ＣＧ／回想" }

local function empty_rows(from)
  for no = from, MAX_NO do
    for _, name in ipairs(ROWS) do set_global(name, no, 0) end
  end
end

local function compose(key, layers, w, h)
  local ok, r = pcall(rq.image.compose, key, layers, { w = w, h = h })
  if ok then return r end
  logf("cgmode: %s: %s", key, plain(r))
  return nil
end

-- The mini-map past 220 entries: columns of 4 dots, w pixels apart (18 in the game's grid), its
-- grid drawn into a copy of the screen's picture, the frame of the five columns shown narrower.
local BAND = { 50, 50, 50, 255 }
local GREY = { 66, 66, 66, 255 }
local BOX = { 101, 115, 0, 255 }
local INSIDE = { 0, 0, 0, 255 }

local function make_mini(count)
  local cols = (count + 3) // 4
  local w = math.min(18, 1002 // cols)
  local col_layers = { { fill = BAND } }
  for r = 0, 3 do
    col_layers[#col_layers + 1] = { fill = BOX, x = 2, y = 2 + 14 * r, w = w - 2, h = 12 }
    col_layers[#col_layers + 1] = { fill = INSIDE, x = 3, y = 3 + 14 * r, w = w - 4, h = 10 }
  end
  local col = compose("rq.cgmode.column." .. w, col_layers, w, 58)
  if not col then return nil end
  local layers = { { cg = 12251 }, { fill = BAND, x = 12, y = 36, w = 1004, h = 58 } }
  for c = 0, cols - 1 do layers[#layers + 1] = { cg = col, x = 12 + w * c, y = 36 } end
  local tail = 12 + w * cols + 2
  if tail < 1016 then layers[#layers + 1] = { fill = GREY, x = tail, y = 36, w = 1016 - tail, h = 58 } end
  for i = count, cols * 4 - 1 do
    layers[#layers + 1] = { fill = GREY, x = 13 + w * (i // 4), y = 36 + 14 * (i % 4), w = w + 1, h = 16 }
  end
  local picture = compose("rq.cgmode.screen." .. count, layers, 1024, 736)
  local lw = 5 * w + 2
  local half = (lw + 1) // 2
  local frame = compose("rq.cgmode.frame." .. w, {
    { cg = 12254, src = { 0, 0, half, 58 } },
    { cg = 12254, src = { 92 - (lw - half), 0, lw - half, 58 }, x = half },
  }, lw, 58)
  local dot_seen = compose("rq.cgmode.dot." .. w .. ".seen", { { cg = 12253, w = w - 6, h = 8 } }, w - 6, 8)
  local dot_new = compose("rq.cgmode.dot." .. w .. ".new", { { cg = 12259, w = w - 6, h = 8 } }, w - 6, 8)
  if not (picture and frame and dot_seen and dot_new) then return nil end
  return { count = count, cols = cols, w = w, picture = picture, frame = frame,
    dots = { [12253] = dot_seen, [12259] = dot_new } }
end

local LIGHT = { "g_sCgMode", "m_sLight" }
local function light_len(n)
  local ok, err = pcall(function()
    rq.ain.set_global_len("g_sCgMode", "m_sLight", "m_aspLight", n)
    rq.ain.set_global_len("g_sCgMode", "m_sLight", "m_anStatus", n)
  end)
  if not ok then logf("cgmode: the mini-map's arrays: %s", plain(err)) end
end

local more_hooked = false

local function fill()
  local own = owner()
  own_now = own ~= nil
  if #order == 0 and not own_now then return end
  hook_more()
  local ok, n = pcall(global, GAME_COUNT)
  if ok and int(n) and n > 0 and n <= MAX_NO then game_count = n end
  local first = own_now and 1 or game_count + 1
  local t0 = rq.time_ms()
  empty_rows(first)
  local taken = place(first, false)
  state, dirty, shown = {}, {}, {}
  local count = own_now and 0 or game_count
  local open_n = 0
  for no, e in pairs(taken) do
    shown[no] = e
    state[e.key] = store_read(e.key)
    if no > count then count = no end
    local open = unlocked(e, true)
    if open then open_n = open_n + 1 end
    set_global("◆ＣＧ／サムネイル", no, open and e.thumb or 0)
    set_global("◆ＣＧ／番号", no, e.cg)
    set_global("◆ＣＧ／回想", no, e.play and 1 or 0)
  end
  if own_now and count < MIN_OWN then count = MIN_OWN end
  set_global(GAME_COUNT, count)
  active = true
  mini = count > GAME_MINIMAP and make_mini(count) or nil
  logf("cgmode: %d entries of the mods (%d unlocked) at %d to %d, %d in all%s; written in %d ms",
    #order, open_n, first, count, count, mini and (", the mini-map's columns " .. mini.w .. " apart") or "",
    rq.time_ms() - t0)
end

local function restore()
  if not active then return end
  active = false
  pcall(set_global, GAME_COUNT, game_count)
  pcall(empty_rows, own_now and 1 or game_count + 1)
  if mini then
    light_len(GAME_MINIMAP)
    mini = nil
  end
  shown = {}
  for key in pairs(dirty) do store_write(key, state[key]) end
  state, dirty = {}, {}
end

-- ======================================================================================
-- The viewer and the recollection, the seen flags, the mini-map
-- ======================================================================================

local function title_error(err)
  return tostring(err):find("went to the title", 1, true) ~= nil
end

local function note(e)
  local s = state[e.key]
  if not s then
    s = store_read(e.key)
    state[e.key] = s
  end
  return s
end

local function view(e)
  local s = note(e)
  s.views = s.views + 1
  dirty[e.key] = true
end

local function show_pictures(e)
  local ok, err = pcall(function()
    call("ＴＣＧ", e.cg, 1)
    for k, no in ipairs(e.extras) do
      if extra_open(e, k) then call("ＴＣＧ", no, 1) end
    end
  end)
  if not ok then
    if title_error(err) then error(err, 0) end
    logf("cgmode (%s): %s's pictures: %s", e.mod, e.id, plain(err))
  end
end

local function replay(e)
  local t0 = rq.time_ms()
  replaying = true
  local ok, err = pcall(priv.as_mod, e.mod, function()
    if type(e.play) == "function" then return rq.scene.play(e.play, { id = e.id, replay = true }) end
    return rq.scene.play(e.play)
  end)
  replaying = false
  pcall(call, "音楽", 0, -1, -1)
  if not ok then
    if title_error(err) then error(err, 0) end
    logf("cgmode (%s): %s's recollection: %s", e.mod, e.id, plain(err))
    return
  end
  logf("cgmode (%s): %s's recollection (%s) played in %d ms", e.mod, e.id, e.label, rq.time_ms() - t0)
end

local BUTTONS = { "g_sCgMode", "m_sButton" }

-- T_Sprite::setCg deletes the sprite and makes another, with no place or z: both put back.
local function recg(path, cg)
  local x, y = method(path, "T_Sprite@getPosX"), method(path, "T_Sprite@getPosY")
  local z = method(path, "T_Sprite@getZ")
  method(path, "T_Sprite@setCg", cg)
  method(path, "T_Sprite@setPos", x, y)
  method(path, "T_Sprite@setZ", z)
end

-- T_CgMode::createLight for a mini-map drawn closer: the column's button and its frame over the
-- five columns the page would show.
local function make_light(i)
  local w = mini.w
  local id = 180001 + i
  local x = 13 + w * i
  local top = math.min(math.max(i - 2, 0), mini.cols - 5)
  method(BUTTONS, "T_ButtonGroup@addButtonRect", id, w, 56, -1, -1, -1, -1)
  method(BUTTONS, "T_ButtonGroup@setButtonFrame", id, 0, 5 * w, 56, 216, 255, 0, 102, w * (top - i), 0, 0)
  method(BUTTONS, "T_ButtonGroup@setButtonPos", id, x, 37)
  return true
end

function hook_more()
  if more_hooked then return end
  more_hooked = true
  -- A tile's seen flag: the entry's, kept by key; under a game of its own the game's are not read.
  hook("ＣＧモード見た", { after = function(h)
    if not active then return end
    local e = shown[h.args[1] + 1]
    if e then
      h.result = note(e).seen
    elseif own_now then
      h.result = false
    end
  end })
  hook("ＣＧモード見た_設定", { before = function(h)
    if not active then return end
    local e = shown[h.args[1] + 1]
    if e then
      local s = note(e)
      if s.seen ~= (h.args[2] == true) then
        s.seen = h.args[2] == true
        dirty[e.key] = true
      end
      h.skip, h.result = true, h.args[2] == true
    elseif own_now or h.args[1] >= GAME_MINIMAP then
      h.skip, h.result = true, false
    end
  end })
  -- The viewer: the entry's picture, then each extra picture unlocked, as the game's own shows them.
  hook("ＴＣＧ記録閲覧", { before = function(h)
    local e = active and shown[h.args[1]]
    if not e then return end
    h.skip = true
    view(e)
    show_pictures(e)
  end })
  hook("Ｔ回想記録閲覧", { before = function(h)
    local e = active and shown[h.args[1]]
    if not e then return end
    h.skip = true
    if not e.play then return end
    view(e)
    replay(e)
  end })
  -- The mini-map past 220 entries.
  hook("T_CgModeLight@create", {
    before = function()
      if not active then return end
      light_len(mini and mini.count or GAME_MINIMAP)
      if mini then pcall(recg, { "g_sCgMode", "m_spBase" }, mini.picture) end
    end,
    after = function()
      if mini then pcall(recg, { "g_sCgMode", "m_sLight", "m_spLock" }, mini.frame) end
    end,
  })
  hook("T_CgModeLight@getPosX", { after = function(h)
    if mini and int(h.result) and h.result >= 0 then h.result = 13 + mini.w * (h.args[1] // 4) end
  end })
  hook("T_CgModeLight@createLight", { after = function(h)
    if not (mini and h.result == true) then return end
    local path = { "g_sCgMode", "m_sLight", "m_aspLight", h.args[1] }
    local ok, cg = pcall(method, path, "T_Sprite@getCgNo")
    local dot = ok and mini.dots[cg]
    if dot then pcall(recg, path, dot) end
  end })
  hook("T_CgMode@createLight", { before = function(h)
    if not mini then return end
    h.skip = true
    local ok, r = pcall(make_light, h.args[1])
    if not ok then logf("cgmode: the mini-map's column %d: %s", h.args[1], plain(r)) end
    h.result = ok and r or false
  end })
end

-- Placed at the start: CG mode's opening and closing, which return at once with no entry and no game
-- of a mod's own (a game of its own leaves the game's entries out with or without entries). The
-- others are placed by the first entry, or by the first CG mode of a game of a mod's own.
hook("ＴＣＧモード初期化", { after = function()
  local ok, err = pcall(fill)
  if not ok then
    active = false
    logf("cgmode: %s", plain(err))
  end
end })
hook("ＣＧモード_実行", { after = function() restore() end })

-- ======================================================================================
-- A recollection replays: the save's flags are left alone
-- ======================================================================================

local raw_seen, raw_once = rq.scene.seen, rq.scene.once

function rq.scene.seen(id, set)
  if set ~= nil and replaying then return raw_seen(id) end
  return raw_seen(id, set)
end

function rq.scene.once(id, fn, ...)
  if replaying then
    rq.scene.play(fn, ...)
    return true
  end
  return raw_once(id, fn, ...)
end
