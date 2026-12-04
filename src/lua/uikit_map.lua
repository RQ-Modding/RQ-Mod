-- rq.uikit.travel_map (loader 2.81.0): the game's world map with the mods' places on it to pick, as
-- the game's own world map in a scene shows one place (T_WorldMap::create): its picture, CG 5530, at
-- 0,0 and z 8001; each place's tag, the Flash file 場所名札左向き (or 右向き when the place is right
-- of the middle, x 512 or more) of 244 by 34, its bottom corner on the place, at z 8002, kept on the
-- screen (x 0 to 780, y 0 to 734); the name in the box of 216 by 32 from the tag's left plus 22 (or
-- less 15), the game's font 257 at 24, bold, white, a black shadow a pixel down, its letters drawn
-- closer (spacing 1 down to 0) to fit. The tag under the mouse, the keys' cursor or the current
-- place plays its sweep over and over; the others hold its 16th frame, the plate alone.
--
-- Made at the call and shown until closed: the picture and the tags are the calling mod's sprites
-- (keep = "screen", so a change of screen closes it); the names, the title and the close button
-- are the HUD's top layer, drawn from the kit's own rq.on_frame below, which runs before the mods'.
-- It takes the mouse and the keys from the game while it shows, and covers the rest of the kit
-- (kit.cover): the widgets the mods draw on that update take nothing and are not listed, and what
-- they draw on the HUD's first layer is clipped away. Esc, the
-- right button and the close button close it. on_pick and on_close are the mod's own functions,
-- so they run as that mod.
local rq, ui, kit = ...
local hud, input = rq.hud, rq.input
local interact, show, play = kit.interact, kit.show, kit.play
local mouse, frame, text_w = kit.mouse, kit.frame, kit.text_w
local floor = math.floor

local MAP_CG = 5530
local Z_MAP, Z_TAG = 8001, 8002
local TAG_W, TAG_H = 244, 34
local NAME_W, NAME_H = 216, 32
local STILL_FRAME = 16
local MOST = 32
local ESC = 27

local NAME = { font = "game", face = 257, size = 24, bold = true, r = 255, g = 255, b = 255,
  shadow = { x = 0, y = 1, r = 0, g = 0, b = 0 }, space = -4, w = NAME_W, h = NAME_H,
  align = "center", valign = "center" }
local CURRENT = { r = 255, g = 214, b = 96 }
local TITLE = { font = "game", face = 258, size = 30, bold = true, r = 255, g = 255, b = 255,
  shadow = { x = 0, y = 1, r = 0, g = 0, b = 0 }, w = 1024, align = "center" }

local open_map = nil -- the map that shows, one at a time

-- The name's style with its letters drawn closer until it fits the box, as the game's
-- setMinMaxSpacing(0, 1) does; kept per name.
local fitted = {}
local function name_style(name, current)
  local key = (current and "1" or "0") .. name
  local st = fitted[key]
  if st then return st end
  st = {}
  for k, v in pairs(NAME) do st[k] = v end
  if current then st.r, st.g, st.b = CURRENT.r, CURRENT.g, CURRENT.b end
  local s = 1
  while s > 0 do
    st.spacing = s
    local ok, w = pcall(text_w, name, st)
    if not ok or not w or w <= NAME_W then break end
    s = floor((s - 0.1) * 10 + 0.5) / 10
  end
  if s <= 0 then st.spacing = 0 end
  fitted[key] = st
  return st
end

local function clamp(v, lo, hi)
  if v < lo then return lo end
  if v > hi then return hi end
  return v
end

local function log(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or "?"
end

-- Ends the map: its sprites removed, on_close called once.
local function finish(st)
  if not st.open then return end
  st.open = false
  if open_map == st then open_map = nil end
  if st.base and st.base:alive() then st.base:remove() end
  for _, sp in pairs(st.tags) do
    if sp:alive() then sp:remove() end
  end
  st.tags = {}
  if st.on_close then
    local ok, err = pcall(st.on_close, st.handle)
    if not ok then log("rq.uikit.travel_map (%s): on_close raised an error: %s", st.mod, tostring(err)) end
  end
end

-- Esc (pressed and let go, not a field's) or the right button let go
local function closing(st)
  local esc = input.key(ESC) and not kit.typed(ESC)
  if frame.blind then
    st.esc_down = false
  elseif esc and not st.esc_was then
    st.esc_down = true
  end
  st.esc_was = esc
  local closed = false
  if mouse.right_released or (st.esc_down and not esc) then
    closed = true
    play("click")
  end
  if not esc then st.esc_down = false end
  return closed
end

local function each_frame(st)
  if not st.base:alive() then
    finish(st)
    return
  end
  hud.capture_mouse()
  hud.block_keys()
  ui.keys()
  local picked, shut = nil, false
  hud.top(function()
    show("map", "travel", st.title or "Travel map", 0, 0, 1024, 768)
    if st.title then hud.text(0, 14, st.title, TITLE) end
    -- The places first, so the keys' first stop is the first place.
    for _, p in ipairs(st.list) do
      local cur = st.current == p.id
      local hot, clicked = interact("travelmap:" .. p.id, p.tx, p.ty, TAG_W, TAG_H, false,
        { oid = p.id })
      hud.text(p.nx, p.ty, p.name, name_style(p.name, cur))
      show("place", p.id, p.name, p.tx, p.ty, TAG_W, TAG_H, { selected = cur or nil })
      local lit = hot or cur
      local tag = st.tags[p.id]
      if tag and lit ~= st.lit[p.id] then
        st.lit[p.id] = lit
        if tag:alive() then
          if lit then tag:play({ loop = true }) else tag:stop() tag:frame(STILL_FRAME) end
        end
      end
      if clicked and not picked then picked = p end
    end
    if ui.close({ x = 990, y = 10, id = "travel-map" }) then shut = true end
  end)
  if closing(st) then shut = true end
  -- The rest of this update's widgets, the mods', take nothing under the map, and the rest of the
  -- HUD's first layer is clipped away (the HUD is drawn over every sprite, so it would show over
  -- the map); the clips start again at the next update.
  kit.cover()
  pcall(hud.clip_push, 0, 0, 0, 0)
  if picked then
    play("click")
    if st.on_pick then
      local info = { id = picked.id, name = picked.name, x = picked.x, y = picked.y, mod = picked.mod }
      local ok, err = pcall(st.on_pick, info, st.handle)
      if not ok then log("rq.uikit.travel_map (%s): on_pick raised an error: %s", st.mod, tostring(err)) end
    end
  end
  if shut then finish(st) end
end

rq.on_frame(function()
  local st = open_map
  if st and st.open then each_frame(st) end
end)

local SPEC = { places = true, picture = true, title = true, on_pick = true, on_close = true, current = true }

function ui.travel_map(spec)
  if spec ~= nil and type(spec) ~= "table" then error("uikit.travel_map: spec must be a table", 2) end
  spec = spec or {}
  for k in pairs(spec) do
    if not SPEC[k] then
      error("uikit.travel_map: no field " .. tostring(k) .. ": places, picture, title, current, on_pick and on_close", 2)
    end
  end
  if open_map then error("uikit.travel_map: a travel map is open; close it first", 2) end
  if spec.picture ~= nil and (math.type(spec.picture) ~= "integer" or spec.picture <= 0) then
    error("uikit.travel_map: picture must be a CG number (rq.image.add gives one for a file)", 2)
  end
  if spec.title ~= nil and type(spec.title) ~= "string" then error("uikit.travel_map: title must be a text", 2) end
  if spec.on_pick ~= nil and type(spec.on_pick) ~= "function" then
    error("uikit.travel_map: on_pick must be a function", 2)
  end
  if spec.on_close ~= nil and type(spec.on_close) ~= "function" then
    error("uikit.travel_map: on_close must be a function", 2)
  end
  local all = {}
  for _, p in ipairs(rq.world.places()) do all[p.id] = p end
  local list = {}
  if spec.places == nil then
    for _, p in ipairs(rq.world.places()) do list[#list + 1] = p end
  else
    if type(spec.places) ~= "table" then error("uikit.travel_map: places must be a list of places' ids", 2) end
    local seen = {}
    for i, id in ipairs(spec.places) do
      if type(id) ~= "string" then error("uikit.travel_map: places[" .. i .. "] is not a place's id", 2) end
      if not all[id] then error("uikit.travel_map: no place with the id " .. id .. " (rq.world.place makes one)", 2) end
      if not seen[id] then
        seen[id] = true
        list[#list + 1] = all[id]
      end
    end
  end
  if #list > MOST then error("uikit.travel_map: at most " .. MOST .. " places on one map, not " .. #list, 2) end
  if spec.current ~= nil then
    if type(spec.current) ~= "string" then error("uikit.travel_map: current must be a place's id", 2) end
    if not all[spec.current] then
      error("uikit.travel_map: no place with the id " .. spec.current .. " (rq.world.place makes one)", 2)
    end
  end

  -- Each place's tag and its name's box, as the game places them.
  for _, p in ipairs(list) do
    local left = p.x < 512
    p.left = left
    p.tx = clamp(left and p.x or p.x - TAG_W, 0, 780)
    p.ty = clamp(p.y - TAG_H, 0, 734)
    p.nx = left and p.tx + 22 or p.tx - 15
  end

  local picture = spec.picture or MAP_CG
  -- The sprites are made now, as the calling mod's.
  local ok, base = pcall(rq.sprite.new, { cg = picture, x = 0, y = 0, z = Z_MAP, keep = "screen" })
  if not ok then
    error("uikit.travel_map: the picture " .. picture .. " could not show: " .. tostring(base), 2)
  end
  local tags = {}
  for _, p in ipairs(list) do
    local ok2, tag = pcall(rq.sprite.new, { flash = p.left and "場所名札左向き" or "場所名札右向き",
      x = p.tx, y = p.ty, z = Z_TAG, keep = "screen", sound = false })
    if ok2 then
      tag:stop()
      tag:frame(STILL_FRAME)
      tags[p.id] = tag
    else
      log("rq.uikit.travel_map (%s): the tag of %s could not show: %s", mod_id(), p.id, tostring(tag))
    end
  end

  local map = {}
  local st = { open = true, list = list, current = spec.current, title = spec.title,
    on_pick = spec.on_pick, on_close = spec.on_close, base = base, tags = tags, lit = {},
    mod = mod_id(), handle = map, esc_was = false, esc_down = false }
  function map.close() finish(st) end
  function map.is_open() return st.open end
  open_map = st
  return map
end
