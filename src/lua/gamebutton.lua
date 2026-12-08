-- rq.gamebutton: buttons of mods in the game's own button groups (loader 2.16.0).
--
-- "system-menu" (2.16.0): the SYSTEM menu gets one more row, MODS, under Save, made by
-- the game itself. A click closes the menu as any row does, and the game's choice menu
-- (rq.ui.choose) lists every mod's entry. Mods add entries, not rows.
--
-- "skill-window" (2.17.0): buttons under the Potential Skills list, in the game's look (CG 11153,
-- as the castle's buttons), two to a row, up to four. See the skill window's part below.
--
-- "status" (2.20.0): icon buttons in a character's status page's title row, up to two, and (2.58.0)
-- icons that are not buttons at the left end of the LV row, up to two. (2.59.0) More than two title
-- entries, or one that asks for it, become one MODS button that opens a list of them. See the status
-- page's part below.
--
-- "map" (2.32.0): tabs on a quest's map, attached to the panel's left edge under the area map, up to
-- four. See the map panel's part below.
--
-- "town" (2.81.0): the castle's column on the hub while Rance Castle is shut, and its tab on the
-- town's other screens; buttons of the kit on that column for the other entries, or for all of them
-- while the castle is open. See the town's part below and uikit_town.lua.
--
-- Built on public calls only:
--   rq.image.compose   CG 10051 (the menu's rows) and 10052 (the rows under the cursor) one row
--                      taller: the MODS row is the game's own pieces (the SAVE row's plate, "MOD"
--                      from CG MODE, "S" from MUSIC MODE, the key icon 10086 in the icon box)
--   after T_SystemMenu@createButton(Save or Suspend Save)   T_SystemMenu::createButton(910050)
--                      through rq.ain.method: the game cuts the row from 10052 at 30 × count,
--                      the menu's base is the taller 10051, open() places it at 740 − its height,
--                      and the keys reach it as any row (the input key is made after the rows)
--   after システムメニュー_有効確認   the row is active while an entry is enabled
--   before システムメニュー_処理      910050: open the list; the game then does nothing for it
local rq, priv = ...
local hook, method, g = rq.ain.hook, rq.ain.method, rq.ain.global

local gamebutton = {}
rq.gamebutton = gamebutton

local ROW_ID = 910050
local GROUPS = { ["system-menu"] = true, ["skill-window"] = true, ["status"] = true, ["map"] = true,
  ["town"] = true }

local entries = {}   -- in the order they were added
local hooked, composed = false, false

local function logf(fmt, ...)
  rq.log("rq.gamebutton: " .. string.format(fmt, ...))
end

local function live(group)
  local out = {}
  for _, e in ipairs(entries) do
    if not e.removed and (not group or e.group == group) then out[#out + 1] = e end
  end
  return out
end

local function is_enabled(e, ...)
  if e.removed then return false end
  local v = e.enabled
  if v == nil then return true end
  if type(v) == "function" then
    local ok, r = pcall(v, ...)
    if not ok then
      logf("%s %s enabled: %s", e.mod, e.id, tostring(r))
      return false
    end
    v = r
  end
  return v ~= false and v ~= nil
end

local function any_enabled(group)
  for _, e in ipairs(entries) do
    if e.group == group and is_enabled(e) then return true end
  end
  return false
end

-- The MODS row in both CGs. Coordinates are in the game's 164 × 276 CGs: nine rows of 30 from y 0,
-- then a 6 pixel bottom edge; each row's plate is x 31 to 154, its icon box x 4 to 26.
local function row_layers(cg)
  return {
    { cg = cg, src = { 0, 0, 164, 270 }, mode = "copy" },
    { cg = cg, src = { 0, 240, 164, 30 }, y = 270, mode = "copy" },        -- the SAVE row
    { cg = cg, src = { 0, 270, 164, 6 }, y = 300, mode = "copy" },         -- the bottom edge
    { fill = { 0x61, 0xb2, 0x76, 255 }, x = 5, y = 275, w = 21, h = 21, mode = "copy" }, -- the icon box
    { cg = cg, src = { 69, 34, 49, 23 }, x = 35, y = 274, mode = "copy" }, -- "MOD" from CG MODE
    { cg = cg, src = { 63, 64, 11, 23 }, x = 84, y = 274, mode = "copy" }, -- "S" from MUSIC MODE
    { cg = 10086, src = { 3, 3, 26, 22 }, x = 6, y = 277, w = 19, h = 17 }, -- the key icon
  }
end

local function compose()
  if composed then return end
  composed = true
  for _, cg in ipairs({ 10051, 10052 }) do
    local ok, err = pcall(rq.image.compose, cg, row_layers(cg), { w = 164, h = 306 })
    if not ok then logf("CG %d: %s", cg, tostring(err)) end
  end
end

local function uncompose()
  if not composed then return end
  composed = false
  pcall(rq.image.restore, 10051)
  pcall(rq.image.restore, 10052)
end

local function open_list()
  local rows, by = {}, {}
  for i, e in ipairs(live("system-menu")) do
    if is_enabled(e) then
      rows[#rows + 1] = { id = i, text = e.label, comment = e.tip }
      by[i] = e
    end
  end
  if #rows == 0 then return end
  if #rows > 20 then
    logf("%d entries; the list shows the first 20", #rows)
    for i = #rows, 21, -1 do rows[i] = nil end
  end
  rq.ui.choose(rows, function(id)
    local e = by[id]
    if not e or e.removed then return end
    local ok, err = pcall(e.on_click, e.handle)
    if not ok then logf("%s %s on_click: %s", e.mod, e.id, tostring(err)) end
  end, { message = "Mods" })
end

local function install()
  hooked = true
  hook("T_SystemMenu@createButton", { after = function(h)
    local id = h.args[1]
    if (id ~= 910001 and id ~= 910009) or #live("system-menu") == 0 then return end
    local ok, err = pcall(method, { "g_sSystemMenu" }, "T_SystemMenu@createButton", ROW_ID, "Mods")
    if not ok then logf("the MODS row: %s", tostring(err)) end
  end })
  hook("システムメニュー_有効確認", { after = function(h)
    if h.args[2] == ROW_ID then h.result = any_enabled("system-menu") end
  end })
  hook("システムメニュー_処理", { before = function(h)
    if h.args[1] == ROW_ID then open_list() end
  end })
end

-- ---- The skill window ("skill-window", 2.17.0) ----
--
-- The window is g_sSkillPoint (T_SkillPoint, the only one); its list of skills to buy is
-- m_sNewSkill (T_NewSkillManager, the only one), a button group of ids 200001 to 200036 that
-- T_NewSkillManager::create makes again on every build (open, a buy, a character change, a page).
-- Built on public calls only:
--   after T_NewSkillManager@create   each entry as a button of that group, ids 200101 to 200104
--                                    (T_ButtonGroup::addButtonRect, its three sprites set to faces
--                                    composed from CG 11153 with the label, the game's frames).
--                                    The window then sets the group's z and shows it.
--   before T_SkillPoint@exec         a click on an entry: the window stays, on_click runs there
--   after スキルポイント_上/下/左/右矢印  the keys: Down from a column's last skill reaches the entries
--   T_SkillPoint@showComment / hideComment   the tip, in the skill comment's window
-- Inactive (status 1) shows the first face darkened, as T_Button::createSp makes it; pressed
-- (status 2 / exec) shows the CG's second cell.
local SW_GRID = { "g_sSkillPoint", "m_sNewSkill", "m_sButton" }
local SW_MGR = { "g_sSkillPoint", "m_sNewSkill" }
local SW_WIN = { "g_sSkillPoint" }
local SW_BASE = 200100
-- Under the list's image (CG 11551's yellow band ends with its grey border at y 658).
local SW_CELLS = { { 531, 660 }, { 745, 660 }, { 531, 692 }, { 745, 692 } }
local SW_W, SW_H = 206, 30
local MIN_INT = -2147483648

local sw = {
  hooked = false,
  by_id = {},      -- button id -> entry, for the grid on screen
  faces = {},      -- label -> { normal, inactive, pressed }
  nfaces = 0,
  tip = nil,       -- the button id whose tip is shown
}

local function call(name, ...)
  local ok, r = pcall(rq.ain.call, name, ...)
  if not ok then logf("%s: %s", name, tostring(r)) end
  return ok and r or nil
end

local function m(path, name, ...)
  local ok, r = pcall(method, path, name, ...)
  if not ok then logf("%s: %s", name, tostring(r)) return nil end
  return r
end

-- The label as the engine's C page buttons of 2.17.0 drew it (T_TextSprite::textDrawCenter2 with space -4 and
-- spacing 0, size 24, face 258), the size shrunk by 2 down to 12 when it is wider than the button.
local LABEL = { font = "game", face = 258, size = 24, space = -4, spacing = 0 }
local function fit_label(text)
  local size = LABEL.size
  while size > 12 do
    local st = { font = "game", face = LABEL.face, size = size, space = LABEL.space, spacing = LABEL.spacing }
    if rq.hud.text_width(text, st) <= SW_W - 4 then break end
    size = size - 2
  end
  return size, LABEL.spacing
end

local function faces_for(label)
  local f = sw.faces[label]
  if f then return f end
  sw.nfaces = sw.nfaces + 1
  local size, spacing = fit_label(label)
  local text = { text = label, w = SW_W, h = SW_H, align = "center", valign = "center", font = "game",
    face = LABEL.face, size = size, spacing = spacing, space = LABEL.space,
    color = { 25, 25, 25 }, outline = { 144, 144, 136 } }
  local function face(state, cell, dark)
    -- Inactive darkens the plate only (T_Button::createSp blends the base sprite; the label is
    -- its own layer above it).
    local layers = { { cg = 11153, src = { SW_W * cell, 0, SW_W, SW_H }, mode = "copy" } }
    if dark then layers[#layers + 1] = { fill = { 0, 0, 0, 128 } } end
    layers[#layers + 1] = text
    return rq.image.compose(string.format("rq.gamebutton:skill:%d:%d", sw.nfaces, state), layers,
      { w = SW_W, h = SW_H })
  end
  f = { face(0, 0, false), face(1, 0, true), face(2, 1, false) }
  sw.faces[label] = f
  return f
end

local function sw_cell_of(id) return id - SW_BASE end

local function sw_control(e, id)
  local name = e.mod .. "." .. e.id
  if id then
    pcall(rq.agent.control, name, { label = e.label, button = id })
  else
    pcall(rq.agent.control, name)
  end
end

local function sw_make(e, id, x, y, active)
  local f = faces_for(e.label)
  m(SW_GRID, "T_ButtonGroup@addButtonRect", id, SW_W, SW_H, SW_W, SW_H, SW_W, SW_H)
  local idx = m(SW_GRID, "T_ButtonGroup@getButtonIndex", id)
  if not idx or idx < 0 then return false end
  for state = 0, 2 do
    m({ "g_sSkillPoint", "m_sNewSkill", "m_sButton", "m_asButton", idx, "m_aspButton", state, "m_spBase" },
      "T_TextSprite@setCg", f[state + 1])
  end
  -- The game's frames (ＣＧ_システムボタン作成): yellow, red under the cursor while inactive.
  m(SW_GRID, "T_ButtonGroup@setButtonFrame", id, 0, -1, -1, 216, 255, 0, 102, MIN_INT, MIN_INT, 0)
  m(SW_GRID, "T_ButtonGroup@setButtonFrame", id, 1, -1, -1, 255, 0, 0, 128, MIN_INT, MIN_INT, 0)
  m(SW_GRID, "T_ButtonGroup@setButtonFrame", id, 2, -1, -1, 216, 255, 0, 102, MIN_INT, MIN_INT, 0)
  m(SW_GRID, "T_ButtonGroup@setButtonPos", id, x, y)
  m(SW_GRID, "T_ButtonGroup@setButtonSoundClick", id, 0)
  m(SW_GRID, "T_ButtonGroup@setButtonShow", id, true)
  m(SW_GRID, "T_ButtonGroup@setButtonActive", id, active)
  return true
end

local function sw_build()
  for _, e in ipairs(entries) do
    if e.group == "skill-window" then
      if e.button then sw_control(e, nil) end
      e.button, e.cell, e.active = nil, nil, nil
      if not e.removed then e.placed = false end
    end
  end
  sw.by_id = {}
  sw.tip = nil
  local list = live("skill-window")
  if #list == 0 then return end
  local first = 1
  for i, e in ipairs(list) do
    local cell = first + i - 1
    if cell > #SW_CELLS then
      if not e.warned then
        e.warned = true
        logf("%s %s: no cell left under the skill list (up to %d)", e.mod, e.id, #SW_CELLS - first + 1)
      end
    else
      local id = SW_BASE + cell
      local active = is_enabled(e)
      if sw_make(e, id, SW_CELLS[cell][1], SW_CELLS[cell][2], active) then
        e.button, e.cell, e.active, e.placed = id, cell, active, true
        sw.by_id[id] = e
        sw_control(e, id)
      else
        logf("%s %s: the button was not made", e.mod, e.id)
      end
    end
  end
end

local function sw_at(cell)
  local e = sw.by_id[SW_BASE + cell]
  if e and e.active then return e.button end
end

-- The entry under a column: the same column first, then the other, row by row.
local function sw_below(col)
  for row = 0, 1 do
    local id = sw_at(row * 2 + col + 1) or sw_at(row * 2 + (1 - col) + 1)
    if id then return id end
  end
end

local function sw_chara()
  local ok, n = pcall(method, { "g_sSkillPoint", "m_sCard" }, "T_StatusCard@getCharaNo")
  return ok and type(n) == "number" and n > 0 and n or nil
end

local function sw_open() return sw_chara() ~= nil end

local function sw_install()
  sw.hooked = true
  hook("T_NewSkillManager@create", { after = function(h)
    if h.result then sw_build() end
  end })
  hook("T_SkillPoint@exec", { before = function(h)
    local e = sw.by_id[h.args[1]]
    if not e then return end
    h.skip = true
    h.result = false
    m(SW_WIN, "T_SkillPoint@hideComment", -1)
    if e.removed or not e.active then
      call("効果音_エラー")
      return
    end
    call("効果音_クリック")
    local ok, err = pcall(e.on_click, e.handle)
    if not ok then logf("%s %s on_click: %s", e.mod, e.id, tostring(err)) end
  end })
  local function grid_id(id) return type(id) == "number" and id > 200000 and id <= 200036 end
  hook("スキルポイント_下矢印", { after = function(h)
    local id = h.args[1]
    if grid_id(id) then
      local col = m(SW_MGR, "T_NewSkillManager@getCol", id)
      if col and m(SW_MGR, "T_NewSkillManager@getLast", col) == id then
        local to = sw_below(col)
        if to then h.result = to end
      end
    elseif sw.by_id[id] then
      local cell = sw_cell_of(id)
      local col = (cell - 1) % 2
      h.result = (cell <= 2 and sw_at(cell + 2)) or m(SW_WIN, "T_SkillPoint@getFirstNew", col) or id
    end
  end })
  hook("スキルポイント_上矢印", { after = function(h)
    local id = h.args[1]
    if not sw.by_id[id] then return end
    local cell = sw_cell_of(id)
    local col = (cell - 1) % 2
    h.result = (cell > 2 and sw_at(cell - 2)) or m(SW_WIN, "T_SkillPoint@getLastNew", col) or id
  end })
  local function side(h)
    local id = h.args[1]
    if not sw.by_id[id] then return end
    local cell = sw_cell_of(id)
    local other = cell % 2 == 1 and cell + 1 or cell - 1
    h.result = sw_at(other) or id
  end
  hook("スキルポイント_左矢印", { after = side })
  hook("スキルポイント_右矢印", { after = side })
  hook("T_SkillPoint@showComment", { after = function(h)
    local id = h.args[1]
    local e = sw.by_id[id]
    if not e or not e.tip or e.removed then return end
    local cell = sw_cell_of(id)
    call("スキル説明_表示２", id, 0, e.label, e.tip, SW_CELLS[cell][1], SW_CELLS[cell][2] + SW_H, 500)
    pcall(rq.ain.set_global, "g_sSkillPoint", "m_nCommentID", id)
  end })
end

-- ---- The status page ("status", 2.20.0) ----
--
-- The page is g_sStatus (T_Status); its buttons are one group, m_sButton, made by T_Status::create.
-- The free room is the title row (the name is drawn from x 245 and the widest name ends at 435, the
-- X is at 510, 65): two button cells, right to left from the X, spot "title". And (2.58.0) the left
-- end of the LV row, plain grey from x 10 to 91 and y 91 to 116 under the class icon (47 to 79, 63
-- to 90) and left of "LV." (from 92): two icon cells, spot "left" (2.58.0).
-- Built on public calls only:
--   rq.statuspage.on_open      the cells as buttons of that group, ids 100101 to 100105
--                              (T_ButtonGroup::addButtonRect, its three sprites set to faces composed
--                              from the page's own background, CG 11501, under the cell and the icon;
--                              a left cell also from the window's left strip, CG 11500 at 8, 59, which
--                              covers 11501 there and is the grey the screen shows)
--   rq.statuspage.on_update    shown, enabled, icon and tip asked again on every draw of the card
--   after T_Status@checkSelect a click: the page stays, on_click runs there
--   after ステータス_上/下/左/右矢印  the keys: Up from the special slot reaches the title cells
--   after T_Status@showComment the tip, in the game's comment window
-- Inactive (status 1) is the face darkened, as T_Button::createSp darkens its base; pressed is the
-- icon moved 1 right and 1 down, as the game's two-cell CG buttons (10007, 11505, 11506).
-- A left cell is an icon: always inactive (the game's keys skip it, and a click does nothing), its
-- three faces alike (darkened only when `enabled` says false). T_Button shows the frame of the face
-- under the mouse whether the button is active or not, so the inactive face's frame is the title
-- buttons' highlight (yellow-green, 102) instead of the game's red: the mark lights up under the
-- mouse as they do. The page shows its comment under the mouse, as for any greyed button.
--
-- MODS (2.59.0): when more than two title
-- entries are shown on a draw and one of them may go in a list (`list` not false), or one shown asks
-- for the list (`list = true`), the title row has one button instead of the cells, MODS, over both
-- cells (cell 5, id 100105): SKILL SCREEN's grey button (CG 11505) with the word in the game's font.
-- Its click opens the list under it, drawn with the kit on the HUD's top layer (rq.uikit.icon_button
-- rows, faces composed from the map tabs' grey bar, CG 11009, the icon and the text) while the
-- page's own input is held: rq.hud.capture_mouse and rq.hud.block_keys, the kit's keys for the rows.
-- A row's click closes the list and runs on_click from the frame, with the page there. An entry with
-- `list = false` has no button while the list shows ("aside"); `on_state` and handle.state() tell
-- where an entry is.
local ST_GRID = { "g_sStatus", "m_sButton" }
local ST_WIN = { "g_sStatus" }
local ST_BASE = 100100
-- x, y, w, h, spot. Ids ST_BASE + the index. Cell 5 is MODS, over cells 1 and 2 (2.59.0).
local ST_CELLS = {
  { 472, 61, 32, 29, "title" }, { 436, 61, 32, 29, "title" },
  { 20, 90, 32, 26, "left" }, { 56, 90, 32, 26, "left" },
  { 436, 62, 68, 27, "mods" },
}
local ST_SPOTS = { title = { 1, 2 }, left = { 3, 4 } }
-- The page a fight's result opens on a level up (mode 20, "battle-result") has no left strip: the
-- window starts at x 43, so the first left cell lies outside it and only the second's place is in.
local ST_LEFT_RESULT = { 4 }
local ST_MODS = 5
local ST_MODS_ID = ST_BASE + ST_MODS
local ST_BACK = 11501
-- The window's left strip (the scroll bar's column and the grey corner), drawn over ST_BACK.
local ST_STRIP, ST_STRIP_X, ST_STRIP_Y = 11500, 8, 59
-- MODS: SKILL SCREEN's button (CG 11505, two cells of 140 × 46, normal and pressed), its 4 pixel
-- edges around a flat centre of the button's own grey (the CG's word cut away), and "MODS" in the
-- game's font at the weight of SKILL SCREEN's painted word (size 26, 51 pixels wide).
local MODS_CG, MODS_W, MODS_H, MODS_EDGE = 11505, 140, 46, 4
local MODS_FILL = { 96, 96, 84, 255 }
local MODS_TEXT = { font = "game", face = 258, size = 26, space = -4, spacing = 1, outline = { 120, 120, 112 } }
-- The list: rows of the map tabs' grey bar, 30 high, from y 91 under MODS, the right edge at MODS's
-- (504), as wide as the widest row (68 to 320); up to 16 rows (down to y 571). In a row the icon is
-- fitted in 26 × 24 at x 8 and the text starts at x 40 (at 10 with no icon).
local LIST_RIGHT, LIST_Y, ROW_H, ROW_MAX, ROW_W_MIN, ROW_W_MAX = 504, 91, 30, 16, 68, 320
local ROW_FACE = { cg = 11009, src = { 0, 0, 228, 30 }, edge = { 6, 6, 6, 6 } }
local ROW_ICON_X, ROW_ICON_W, ROW_ICON_H, ROW_TEXT_X, ROW_TEXT_X0 = 8, 26, 24, 40, 10
local ROW_TEXT = { font = "game", face = 258, size = 18, min = 14, color = { 196, 196, 196 }, outline = { 20, 20, 20 } }

local st = {
  hooked = false,
  made = false,    -- the cells exist in the group (since the page opened)
  by_id = {},      -- button id -> entry, for this draw
  faces = {},      -- icon .. ":" .. cell -> { normal, inactive, pressed }
  nfaces = 0,
  shown_face = {}, -- button id -> the face key set on it
  mods_faces = nil,
  rows_cg = {},    -- a row's look (icon, text, size, width) -> its CG
  nrows = 0,
  placing = false, again = false, -- st_place running, and asked again while it ran
  held = {},       -- key codes down when the list closed, kept from the game until they come up
  -- The MODS list: shown (MODS is on the page), open, its rows (entries) and width, the character it
  -- opened for, the keys' cursor to set on the next frame ("first" or "none"), and the edges of Esc
  -- and the right button.
  list = { shown = false, open = false, rows = {}, w = ROW_W_MIN, chara = nil, focus = nil,
    esc_was = false, right_was = false, control = false },
}

local function ask(e, field, ...)
  local v = e[field]
  if type(v) ~= "function" then return v end
  local ok, r = pcall(v, ...)
  if not ok then
    logf("%s %s %s: %s", e.mod, e.id, field, tostring(r))
    return nil, true
  end
  return r
end

-- The icon fitted in a w × h cell: centered, shrunk with its proportions when larger.
local function icon_layer(icon, cw, ch, dx, dy)
  local w, h = rq.hud.cg_size(icon)
  if not w or w <= 0 or h <= 0 then return nil end
  local s = math.min(1, cw / w, ch / h)
  local fw, fh = math.max(1, math.floor(w * s + 0.5)), math.max(1, math.floor(h * s + 0.5))
  return { cg = icon, x = (cw - fw) // 2 + dx, y = (ch - fh) // 2 + dy, w = fw, h = fh }
end

-- The three faces (normal, inactive, pressed) of an icon in a cell. A button's: darkened when
-- inactive, moved when pressed. An icon's (a left cell): all alike, darkened when `dark`.
local function st_faces(icon, cell, dark)
  local c = ST_CELLS[cell]
  local is_icon = c[5] == "left"
  local key = icon .. ":" .. cell .. (is_icon and (dark and ":dark" or ":icon") or "")
  local f = st.faces[key]
  if f then return f, key end
  st.nfaces = st.nfaces + 1
  local cx, cy, cw, ch = c[1], c[2], c[3], c[4]
  -- The part of the cell the left strip covers (a left cell only).
  local over = 0
  if is_icon then
    local sw = rq.hud.cg_size(ST_STRIP)
    if sw and cx >= ST_STRIP_X then over = math.min(cw, ST_STRIP_X + sw - cx) end
  end
  local function face(state, dx, darken)
    local layers = { { cg = ST_BACK, src = { cx, cy, cw, ch }, mode = "copy" } }
    if over > 0 then
      layers[#layers + 1] = { cg = ST_STRIP, src = { cx - ST_STRIP_X, cy - ST_STRIP_Y, over, ch }, w = over, h = ch }
    end
    local il = icon_layer(icon, cw, ch, dx, dx)
    if il then layers[#layers + 1] = il end
    if darken then layers[#layers + 1] = { fill = { 0, 0, 0, 128 } } end
    return rq.image.compose(string.format("rq.gamebutton:status:%d:%d", st.nfaces, state), layers,
      { w = cw, h = ch })
  end
  if is_icon then
    local one = face(0, 0, dark)
    f = { one, one, one }
  else
    f = { face(0, 0, false), face(1, 0, true), face(2, 1, false) }
  end
  st.faces[key] = f
  return f, key
end

-- A part of a CG stretched to w × h, without its middle: the 8 edge pieces of a box e wide.
local function edge_layers(cg, sx, sy, sw, sh, e, w, h)
  return {
    { cg = cg, src = { sx, sy, e, e }, x = 0, y = 0 },
    { cg = cg, src = { sx + e, sy, sw - 2 * e, e }, x = e, y = 0, w = w - 2 * e, h = e },
    { cg = cg, src = { sx + sw - e, sy, e, e }, x = w - e, y = 0 },
    { cg = cg, src = { sx, sy + e, e, sh - 2 * e }, x = 0, y = e, w = e, h = h - 2 * e },
    { cg = cg, src = { sx + sw - e, sy + e, e, sh - 2 * e }, x = w - e, y = e, w = e, h = h - 2 * e },
    { cg = cg, src = { sx, sy + sh - e, e, e }, x = 0, y = h - e },
    { cg = cg, src = { sx + e, sy + sh - e, sw - 2 * e, e }, x = e, y = h - e, w = w - 2 * e, h = e },
    { cg = cg, src = { sx + sw - e, sy + sh - e, e, e }, x = w - e, y = h - e },
  }
end

-- MODS's three faces (2.59.0): normal; inactive, darkened; pressed, the CG's second cell with the
-- word 1 pixel right and down.
local function mods_faces()
  if st.mods_faces then return st.mods_faces end
  local c = ST_CELLS[ST_MODS]
  local w, h = c[3], c[4]
  local size = MODS_TEXT.size
  while size > 12 do
    local ts = { font = "game", face = MODS_TEXT.face, size = size, space = MODS_TEXT.space, spacing = MODS_TEXT.spacing }
    local ok, tw = pcall(rq.hud.text_width, "MODS", ts)
    if not ok or tw <= w - 12 then break end
    size = size - 2
  end
  local function face(state, sx, d, darken)
    local layers = { { fill = MODS_FILL, mode = "copy" } }
    for _, l in ipairs(edge_layers(MODS_CG, sx, 0, MODS_W, MODS_H, MODS_EDGE, w, h)) do layers[#layers + 1] = l end
    layers[#layers + 1] = { text = "MODS", x = d, y = d, w = w, h = h, align = "center", valign = "center",
      font = "game", face = MODS_TEXT.face, size = size, space = MODS_TEXT.space, spacing = MODS_TEXT.spacing,
      color = { 25, 25, 25 }, outline = MODS_TEXT.outline }
    if darken then layers[#layers + 1] = { fill = { 0, 0, 0, 128 } } end
    return rq.image.compose("rq.gamebutton:status:mods:" .. state, layers, { w = w, h = h })
  end
  st.mods_faces = { face(0, 0, 0, false), face(1, 0, 0, true), face(2, MODS_W, 1, false) }
  return st.mods_faces
end

-- A row's text size: 18, smaller down to 14 while the row would be wider than the list's most.
local function row_text(text, start)
  local size, tw = ROW_TEXT.size, 0
  while true do
    local ok, w = pcall(rq.hud.text_width, text, { font = "game", face = ROW_TEXT.face, size = size })
    tw = ok and w or 0
    if size <= ROW_TEXT.min or start + tw + 10 <= ROW_W_MAX then break end
    size = size - 2
  end
  return size, tw
end

-- A row's face (2.59.0): the grey bar w wide, the icon, the text. One CG for each look, under its own
-- key: a key composed again at another size keeps its old size until it is drawn, and the kit fits
-- the picture by that size.
local function row_face(e, w)
  local sig = string.format("%s|%s|%d|%d", tostring(e.icon_now), e.text_now or "", e.text_size or 0, w)
  if e.row_sig == sig and e.row_cg then return e.row_cg end
  local cached = st.rows_cg[sig]
  if cached then
    e.row_cg, e.row_sig = cached, sig
    return cached
  end
  local layers = rq.uikit.layers(ROW_FACE, 0, 0, w, ROW_H)
  local tx = ROW_TEXT_X0
  if e.icon_now then
    local il = icon_layer(e.icon_now, ROW_ICON_W, ROW_ICON_H, ROW_ICON_X, (ROW_H - ROW_ICON_H) // 2)
    if il then layers[#layers + 1] = il end
    tx = ROW_TEXT_X
  end
  if e.text_now then
    layers[#layers + 1] = { text = e.text_now, x = tx, y = 0, w = math.max(1, w - tx - 4), h = ROW_H,
      align = "start", valign = "center", font = "game", face = ROW_TEXT.face, size = e.text_size,
      color = ROW_TEXT.color, outline = ROW_TEXT.outline }
  end
  st.nrows = st.nrows + 1
  e.row_cg = rq.image.compose(string.format("rq.gamebutton:status:row:%d", st.nrows), layers, { w = w, h = ROW_H })
  e.row_sig = sig
  st.rows_cg[sig] = e.row_cg
  return e.row_cg
end

local function st_make()
  st.by_id, st.shown_face = {}, {}
  for cell, c in ipairs(ST_CELLS) do
    local id = ST_BASE + cell
    -- Frame 1 is the inactive face's: the game's red, but on a left cell (always inactive) the
    -- title buttons' highlight, so the mark lights up under the mouse as they do.
    local r1, g1, a1 = 255, 0, 128
    if c[5] == "left" then r1, g1, a1 = 216, 255, 102 end
    m(ST_GRID, "T_ButtonGroup@addButtonRect", id, c[3], c[4], c[3], c[4], c[3], c[4])
    m(ST_GRID, "T_ButtonGroup@setButtonFrame", id, 0, -1, -1, 216, 255, 0, 102, MIN_INT, MIN_INT, 0)
    m(ST_GRID, "T_ButtonGroup@setButtonFrame", id, 1, -1, -1, r1, g1, 0, a1, MIN_INT, MIN_INT, 0)
    m(ST_GRID, "T_ButtonGroup@setButtonFrame", id, 2, -1, -1, 216, 255, 0, 102, MIN_INT, MIN_INT, 0)
    m(ST_GRID, "T_ButtonGroup@setButtonPos", id, c[1], c[2])
    m(ST_GRID, "T_ButtonGroup@setButtonSoundClick", id, 0)
    -- A left cell is never active: T_Button::checkDown would play the deny sound on its click.
    if c[5] == "left" then m(ST_GRID, "T_ButtonGroup@setButtonSoundError", id, 0) end
    m(ST_GRID, "T_ButtonGroup@setButtonShow", id, false)
    m(ST_GRID, "T_ButtonGroup@setButtonActive", id, false)
  end
  st.made = true
end

local function st_control(e, id)
  local name = e.mod .. "." .. e.id
  if id then
    pcall(rq.agent.control, name, { label = e.label, button = id })
  else
    pcall(rq.agent.control, name)
  end
end

-- MODS as the agents' control status-mods, while it is on the page.
local function mods_control(on)
  if st.list.control == on then return end
  st.list.control = on
  if on then
    pcall(rq.agent.control, "status-mods", { label = "MODS", button = ST_MODS_ID })
  else
    pcall(rq.agent.control, "status-mods")
  end
end

-- An entry's icon for this draw: the CG, or a function's answer (2.58.0). nil for none. quiet: no
-- log line for an answer that is not a CG (an entry with list = true and a text may have none).
local function st_icon(e, chara, mode, quiet)
  local v, bad = ask(e, "icon", chara, mode)
  if bad then return nil end
  if math.type(v) == "integer" and v > 0 then return v end
  if not quiet and not e.warned_icon then
    e.warned_icon = true
    logf("%s %s icon: expected a CG number, got %s", e.mod, e.id, tostring(v))
  end
  return nil
end

-- Sets a cell's three faces on its button, once per face key.
local function st_set_faces(id, cell, f, key)
  if st.shown_face[id] == key then return end
  local idx = m(ST_GRID, "T_ButtonGroup@getButtonIndex", id)
  if not idx or idx < 0 then return end
  for state = 0, 2 do
    m({ "g_sStatus", "m_sButton", "m_asButton", idx, "m_aspButton", state, "m_spBase" },
      "T_TextSprite@setCg", f[state + 1])
  end
  -- setCg makes the sprite again at 0,0 with no z: the group's z (T_Status::create's setZ ran
  -- before these cells existed) is the X's, and the place again.
  local xi = m(ST_GRID, "T_ButtonGroup@getButtonIndex", 100009)
  local z = xi and xi >= 0 and m({ "g_sStatus", "m_sButton", "m_asButton", xi }, "T_Button@getZ")
  if z and z > 0 then m(ST_GRID, "T_ButtonGroup@setButtonZ", id, z) end
  m(ST_GRID, "T_ButtonGroup@setButtonPos", id, cell[1], cell[2])
  st.shown_face[id] = key
end

local function no_room(e, what)
  if e.warned then return end
  e.warned = true
  logf("%s %s: no %s left on the status page", e.mod, e.id, what)
end

-- Every draw of the card: the entries shown get their spot's cells in load order; the title entries
-- go in the MODS list when it shows (2.59.0). Returns the entries whose state changed.
local function st_place_body(chara, mode)
  local old = st.by_id
  st.by_id = {}
  local title, left_used = {}, 0
  local left_cells = mode == "battle-result" and ST_LEFT_RESULT or ST_SPOTS.left
  for _, e in ipairs(entries) do
    if e.group == "status" then
      e.was_button = e.button
      e.button, e.cell, e.active, e.placed, e.shown_now, e.icon_now, e.text_now, e.row =
        nil, nil, nil, false, false, nil, nil, nil
      e.next_state = "hidden"
      if not e.removed then
        local shown, bad = ask(e, "shown", chara, mode)
        if shown == nil and not bad then shown = true end
        e.shown_now = shown == true
        if e.shown_now and e.spot == "left" then
          local icon = st_icon(e, chara, mode)
          if icon then
            left_used = left_used + 1
            local cell = left_cells[left_used]
            if not cell then
              no_room(e, ("cell in the left spot (up to %d)"):format(#left_cells))
              e.next_state = "aside"
            else
              e.button, e.cell, e.placed, e.icon_now = ST_BASE + cell, cell, true, icon
              e.active = is_enabled(e, chara)
              st.by_id[e.button] = e
              e.next_state = "button"
            end
          end
        elseif e.shown_now then
          -- A title entry: its icon, and its text for a row. An entry with list = true needs one of
          -- the two; the others the icon, as they may be a button.
          local text
          if e.text ~= nil then
            local t, tbad = ask(e, "text", chara, mode)
            if not tbad and type(t) == "string" and t ~= "" then text = t end
          end
          local icon = e.icon ~= nil and st_icon(e, chara, mode, e.list == true and text ~= nil) or nil
          if icon or (e.list == true and text) then
            e.icon_now, e.text_now = icon, text
            title[#title + 1] = e
          end
        end
      end
    end
  end
  -- The list shows for an entry that asks for it, or for more than two that may go in it.
  local wants, listable = false, 0
  for _, e in ipairs(title) do
    if e.list == true then wants = true end
    if e.list ~= false then listable = listable + 1 end
  end
  local L = st.list
  L.shown = listable > 0 and (wants or #title > 2)
  local rows = {}
  if L.shown then
    for _, e in ipairs(title) do
      if e.list == false then
        e.next_state = "aside"
      elseif #rows >= ROW_MAX then
        no_room(e, "row in the MODS list (up to 16)")
        e.next_state = "aside"
      else
        rows[#rows + 1] = e
        e.row, e.next_state = #rows, "row"
        e.active = is_enabled(e, chara)
      end
    end
  else
    local used = 0
    for _, e in ipairs(title) do
      used = used + 1
      local cell = ST_SPOTS.title[used]
      if not cell then
        no_room(e, "cell in the title row (up to 2)")
        e.next_state = "aside"
      else
        e.button, e.cell, e.placed = ST_BASE + cell, cell, true
        e.active = is_enabled(e, chara)
        st.by_id[e.button] = e
        e.next_state = "button"
      end
    end
  end
  -- The rows' width: the widest, 68 to 320.
  local w = ROW_W_MIN
  for _, e in ipairs(rows) do
    local need = ROW_ICON_X + ROW_ICON_W + ROW_ICON_X
    if e.text_now then
      local start = e.icon_now and ROW_TEXT_X or ROW_TEXT_X0
      local tw
      e.text_size, tw = row_text(e.text_now, start)
      need = start + tw + 10
    else
      e.text_size = nil
    end
    if need > w then w = need end
  end
  L.w = math.min(w, ROW_W_MAX)
  L.rows = rows
  for _, e in ipairs(rows) do
    local ok, err = pcall(row_face, e, L.w)
    if not ok then logf("%s %s row: %s", e.mod, e.id, tostring(err)) end
  end
  for c, cell in ipairs(ST_CELLS) do
    local id = ST_BASE + c
    local e = st.by_id[id]
    if c == ST_MODS then
      if L.shown then
        st_set_faces(id, cell, mods_faces(), "mods")
        m(ST_GRID, "T_ButtonGroup@setButtonShow", id, true)
        m(ST_GRID, "T_ButtonGroup@setButtonActive", id, true)
      else
        m(ST_GRID, "T_ButtonGroup@setButtonShow", id, false)
        m(ST_GRID, "T_ButtonGroup@setButtonActive", id, false)
      end
    elseif e then
      local f, key = st_faces(e.icon_now, c, not e.active)
      st_set_faces(id, cell, f, key)
      m(ST_GRID, "T_ButtonGroup@setButtonShow", id, true)
      -- An icon is always inactive: the keys skip it and a click does nothing.
      m(ST_GRID, "T_ButtonGroup@setButtonActive", id, e.spot == "title" and e.active)
      if old[id] ~= e then st_control(e, id) end
    else
      m(ST_GRID, "T_ButtonGroup@setButtonShow", id, false)
      m(ST_GRID, "T_ButtonGroup@setButtonActive", id, false)
    end
  end
  mods_control(L.shown)
  -- States, and the on_state callbacks of the entries whose state changed.
  local changed = {}
  for _, e in ipairs(entries) do
    if e.group == "status" then
      -- A button that moved to another cell was registered again above, under the same name.
      if e.was_button and not e.button then st_control(e, nil) end
      e.was_button = nil
      if e.next_state ~= e.state then
        e.state = e.next_state
        if e.on_state then changed[#changed + 1] = e end
      end
    end
  end
  return changed
end

local function st_place(chara)
  if not st.made then return end
  if st.placing then
    st.again = true
    return
  end
  st.placing = true
  local mode = rq.statuspage.mode()
  local ok, changed = pcall(st_place_body, chara, mode)
  st.placing = false
  if not ok then
    logf("the status page's buttons: %s", tostring(changed))
    return
  end
  -- on_state may change an entry (handle.set): that draw comes after this one, once.
  for _, e in ipairs(changed) do
    local ok2, err = pcall(e.on_state, e.state, chara, mode)
    if not ok2 then logf("%s %s on_state: %s", e.mod, e.id, tostring(err)) end
  end
  if st.again then
    st.again = false
    st_place(rq.statuspage.chara() or chara)
  end
end

-- A title cell's button, when it is active (the keys reach only those). MODS while it shows.
local function st_at(cell)
  if cell == ST_MODS then return st.list.shown and ST_MODS_ID or nil end
  local e = st.by_id[ST_BASE + cell]
  if e and e.active and e.spot == "title" then return e.button end
end

-- MODS, else the rightmost active cell (the first), else the other.
local function st_first() return st_at(ST_MODS) or st_at(1) or st_at(2) end

-- ---- The MODS list (2.59.0) ----

local K_ESC = 0
pcall(function() K_ESC = rq.input.code("esc") end)

local function card_shown()
  local ok, s = pcall(g, "g_sStatus", "m_sCard", "m_bShow")
  return not ok or s == true
end

local function list_open(by_keys)
  local L = st.list
  if L.open or not L.shown or #L.rows == 0 then return end
  L.open, L.chara = true, rq.statuspage.chara()
  L.focus = by_keys and "first" or "none"
  L.esc_was = K_ESC > 0 and rq.input.key(K_ESC) or false
  local _, _, _, right = rq.input.mouse()
  L.right_was = right == true
  for _, e in ipairs(L.rows) do e.tip_hot = false end
  priv.status_mods_open = true
end

-- Closes the list. The keys down now stay hidden from the game until they come up: the Enter that
-- picked a row would press MODS again, an Esc would close the page.
local function list_close()
  local L = st.list
  if not L.open then return end
  L.open, L.chara, L.focus = false, nil, nil
  priv.status_mods_open = nil
  for code = 8, 254 do
    local ok, down = pcall(rq.input.key, code)
    if ok and down then st.held[code] = true end
  end
end

local function list_frame()
  if next(st.held) then
    local keep = {}
    for code in pairs(st.held) do
      local ok, down = pcall(rq.input.key, code)
      if ok and down then keep[#keep + 1] = code else st.held[code] = nil end
    end
    if #keep > 0 then pcall(rq.hud.block_keys, keep) end
  end
  local L = st.list
  if not L.open then return end
  local chara = rq.statuspage.chara()
  if not st.made or not L.shown or #L.rows == 0 or not chara or chara ~= L.chara or not card_shown()
      or (rq.ui.choosing and rq.ui.choosing()) then
    list_close()
    return
  end
  rq.hud.capture_mouse()
  rq.hud.block_keys()
  local mx, my, _, right, pressed = rq.input.mouse()
  local esc = K_ESC > 0 and rq.input.key(K_ESC) or false
  local esc_hit, right_hit = esc and not L.esc_was, right and not L.right_was
  L.esc_was, L.right_was = esc, right == true
  local w, n = L.w, #L.rows
  local x0 = LIST_RIGHT - w
  local in_list = mx >= x0 and mx < LIST_RIGHT and my >= LIST_Y and my < LIST_Y + n * ROW_H
  -- Esc, the right button, or a click off the list (MODS too) only closes the list.
  if esc_hit or right_hit or (pressed and not in_list) then
    list_close()
    return
  end
  local ui = rq.uikit
  local old = ui.theme
  ui.use(ui.themes.hub)
  local picked, denied
  local ok, err = pcall(function()
    if L.focus == "first" then
      local first
      for _, e in ipairs(L.rows) do
        if e.active then first = e.mod .. "." .. e.id break end
      end
      ui.focus(first)
    elseif L.focus == "none" then
      ui.focus(nil)
    end
    L.focus = nil
    ui.keys()
    local focused = ui.focused()
    rq.hud.top(function()
      rq.hud.rect(x0 + 3, LIST_Y + 3, w, n * ROW_H, 0, 0, 0, 90)
      for i, e in ipairs(L.rows) do
        local y = LIST_Y + ROW_H * (i - 1)
        local id = e.mod .. "." .. e.id
        local over = in_list and my >= y and my < y + ROW_H
        -- The tip is asked when the row comes under the mouse or the keys, as the game asks its own.
        if over or focused == id then
          if not e.tip_hot then
            e.tip_hot = true
            local t = ask(e, "tip", chara)
            e.tip_now = type(t) == "string" and t ~= "" and t or nil
          end
        else
          e.tip_hot = false
        end
        local tip = e.tip_hot and e.tip_now and { header = e.label, text = e.tip_now, x = LIST_RIGHT + 2, y = y } or nil
        if e.row_cg and ui.icon_button(e.row_cg, { x = x0, y = y, w = w, h = ROW_H, id = id, label = e.label,
            tip = tip, disabled = not e.active }) then
          picked = e
        end
        if over and pressed and not e.active then denied = true end
      end
    end)
  end)
  ui.use(old)
  if not ok then logf("the MODS list: %s", tostring(err)) end
  if denied then call("効果音_エラー") end
  if picked then
    list_close()
    if not picked.removed then
      local ok2, err2 = pcall(picked.on_click, picked.handle)
      if not ok2 then logf("%s %s on_click: %s", picked.mod, picked.id, tostring(err2)) end
    end
  end
end

local function st_install()
  st.hooked = true
  rq.statuspage.on_open(function() st_make() end)
  rq.statuspage.on_update(function(chara) st_place(chara) end)
  rq.statuspage.on_close(function()
    list_close()
    mods_control(false)
    st.list.shown, st.list.rows = false, {}
    local changed = {}
    for _, e in ipairs(entries) do
      if e.group == "status" then
        if e.button then st_control(e, nil) end
        e.button, e.cell, e.active, e.placed, e.shown_now, e.icon_now, e.text_now, e.row =
          nil, nil, nil, false, false, nil, nil, nil
        if e.state ~= "hidden" then
          e.state = "hidden"
          if e.on_state then changed[#changed + 1] = e end
        end
      end
    end
    st.made, st.by_id, st.shown_face = false, {}, {}
    for _, e in ipairs(changed) do
      local ok, err = pcall(e.on_state, "hidden", nil, nil)
      if not ok then logf("%s %s on_state: %s", e.mod, e.id, tostring(err)) end
    end
  end)
  rq.on_frame(list_frame)
  -- T_Status::exec takes the id by reference, so the click is taken where checkSelect returns it;
  -- exec then does nothing for an id it does not know, and the loop keeps the cursor on it.
  hook("T_Status@checkSelect", { after = function(h)
    if h.result == ST_MODS_ID then
      m(ST_WIN, "T_Status@hideComment", -1)
      if not st.list.shown then return end
      call("効果音_クリック")
      -- Opened by the keys (Enter on MODS), the keys' cursor goes to the first row.
      local c = ST_CELLS[ST_MODS]
      local mx, my = rq.input.mouse()
      list_open(not (mx >= c[1] and mx < c[1] + c[3] and my >= c[2] and my < c[2] + c[4]))
      return
    end
    local e = st.by_id[h.result]
    if not e then return end
    -- An icon (a left cell) takes no click: no sound, and its tip stays.
    if e.spot == "left" then return end
    m(ST_WIN, "T_Status@hideComment", -1)
    if e.removed or not e.active then
      call("効果音_エラー")
      return
    end
    call("効果音_クリック")
    local ok, err = pcall(e.on_click, e.handle)
    if not ok then logf("%s %s on_click: %s", e.mod, e.id, tostring(err)) end
  end })
  local SPECIAL, REMOVE = 130001, 139001
  hook("ステータス_上矢印", { after = function(h)
    local id = h.args[1]
    if id == SPECIAL or id == REMOVE then
      local to = st_first()
      if to then h.result = to end
    elseif st_at(id - ST_BASE) then
      h.result = 100002
    end
  end })
  hook("ステータス_下矢印", { after = function(h)
    if not st_at(h.args[1] - ST_BASE) then return end
    h.result = rq.statuspage.mode() == "battle-result" and 100002 or SPECIAL
  end })
  -- Left goes to the cell on the left (cell 2), Right to the one on the right (cell 1). MODS stays.
  hook("ステータス_左矢印", { after = function(h)
    if h.args[1] == ST_MODS_ID and st.list.shown then h.result = ST_MODS_ID return end
    local e = st.by_id[h.args[1]]
    if e and e.spot == "title" then h.result = (e.cell == 1 and st_at(2)) or h.args[1] end
  end })
  hook("ステータス_右矢印", { after = function(h)
    if h.args[1] == ST_MODS_ID and st.list.shown then h.result = ST_MODS_ID return end
    local e = st.by_id[h.args[1]]
    if e and e.spot == "title" then h.result = (e.cell == 2 and st_at(1)) or h.args[1] end
  end })
  hook("T_Status@showComment", { after = function(h)
    local id = h.args[1]
    if id == ST_MODS_ID then
      -- MODS's tip: the labels of its rows.
      local L = st.list
      if not L.shown or L.open or #L.rows == 0 then return end
      local names = {}
      for i, e in ipairs(L.rows) do names[i] = e.label end
      local c = ST_CELLS[ST_MODS]
      call("ボタン説明_表示", id, "MODS", table.concat(names, "@"), c[1] + c[3], c[2], 500)
      pcall(rq.ain.set_global, "g_sStatus", "m_nCommentID", id)
      return
    end
    local e = st.by_id[id]
    if not e or e.removed then return end
    local tip = ask(e, "tip", rq.statuspage.chara())
    if type(tip) ~= "string" or tip == "" then return end
    local c = ST_CELLS[e.cell]
    -- The comment window starts a line at "@", as the game's own texts do.
    call("ボタン説明_表示", id, e.label, (tip:gsub("\n", "@")), c[1] + c[3], c[2], 500)
    pcall(rq.ain.set_global, "g_sStatus", "m_nCommentID", id)
  end })
end

-- ---- The map panel ("map", 2.32.0) ----
--
-- A quest's map has the panel g_sMapParts (T_MapParts) at the right; its buttons are one group,
-- m_sButton, made again for each area by T_MapParts::create. The panel has no free room, so a mod's
-- buttons are tabs on its left edge, on the 3D view's right edge between the area map (AREA DISPLAY,
-- CG 11371 at 695,11, 110x110) and the Magnum gauge (CG 11315 at 778,349): up to four of 40x44 at
-- x 768, from y 129, 47 apart.
-- Built on public calls only:
--   after T_MapParts@create    the shown entries as buttons of that group, ids 700101 to 700104
--                              (T_ButtonGroup::addButtonRect, its three sprites set to faces composed
--                              from the game's plain grey bar, CG 11009, and the icon). A button
--                              exists only while its tab is shown: T_MapParts::setShow shows the
--                              whole group, a hidden button too.
--   before T_MapParts@delete   forget them (the group deletes its buttons)
--   rq.on_frame                shown and enabled asked again every 200 ms, or at once after a set;
--                              a change in the shown tabs makes them again
--   before T_MapParts@exec     a click: T_Map::exec sends ids 700001 to 799999 there, and exec
--                              does nothing for an id it does not know; on_click runs there
--   after T_MapParts@showComment  the tip, in the game's comment window, left of the tabs (the
--                              panel's own buttons have none). The panel calls it on every update
--                              under the mouse and returns at once when that id is already shown:
--                              so does the tip
--   before T_Map@checkInput    the map takes input (every pass of its loop, in key mode too):
--                              agents see the tabs only then, not while the quest storage screen
--                              shows over the panel (the panel stays)
--   after マップ_上/下/左/右矢印   the keys: Left from AREA DISPLAY (which stays today) reaches the
--                              first tab, Up and Down move between the tabs, Right goes back
-- Inactive (status 1) is the face darkened; pressed is the icon moved 1 right and 1 down, as on the
-- status page.
-- Hidden (2.88.0, rq.gamebutton.hide): while a mod draws the tabs its own way, they are made as
-- before but hidden (setButtonShow false, again after T_MapParts@setShow and @resume, which show
-- the whole group), and are no agent controls: their ids, exec, the arrows and on_click stay.
local MP_GRID = { "g_sMapParts", "m_sButton" }
local MP_WIN = { "g_sMapParts" }
local MP_BASE = 700100
local MP_X, MP_Y, MP_W, MP_H, MP_STEP, MP_MAX = 768, 129, 40, 44, 47, 4
local MP_FACE = { cg = 11009, src = { 0, 0, 228, 30 }, edge = { 6, 6, 6, 6 } }
local MP_AREA_ON, MP_AREA_OFF = 700002, 700001

local mp = {
  hooked = false,
  made = false,    -- the panel exists (after create, until delete)
  by_id = {},      -- button id -> entry
  faces = {},      -- icon -> { normal, inactive, pressed }
  nfaces = 0,
  sig = nil,       -- the shown tabs and their icons, as made
  next_ask = 0,    -- rq.time_ms() of the next ask
  dirty = false,   -- ask at the next frame
  input_at = -1000, -- rq.time_ms() of the map's last checkInput
  listed = false,  -- the tabs are agent controls now
  tip_was = nil,   -- the panel's comment id before showComment
  hiders = {},     -- mod id -> true: the mods that hide the tabs (2.88.0)
}

local function mp_hidden()
  return next(mp.hiders) ~= nil
end

local function mp_faces(icon)
  local f = mp.faces[icon]
  if f then return f end
  mp.nfaces = mp.nfaces + 1
  local base = rq.uikit.layers(MP_FACE, 0, 0, MP_W, MP_H)
  local w, h = rq.hud.cg_size(icon)
  local il
  if w and w > 0 and h > 0 then
    local s = math.min(1, (MP_W - 8) / w, (MP_H - 10) / h)
    local fw, fh = math.max(1, math.floor(w * s + 0.5)), math.max(1, math.floor(h * s + 0.5))
    il = { x = (MP_W - fw) // 2, y = (MP_H - fh) // 2, w = fw, h = fh }
  end
  local function face(state, d, dark)
    local layers = {}
    for _, l in ipairs(base) do layers[#layers + 1] = l end
    if il then layers[#layers + 1] = { cg = icon, x = il.x + d, y = il.y + d, w = il.w, h = il.h } end
    if dark then layers[#layers + 1] = { fill = { 0, 0, 0, 128 } } end
    return rq.image.compose(string.format("rq.gamebutton:map:%d:%d", mp.nfaces, state), layers,
      { w = MP_W, h = MP_H })
  end
  f = { face(0, 0, false), face(1, 0, true), face(2, 1, false) }
  mp.faces[icon] = f
  return f
end

local function mp_control(e, id)
  local name = e.mod .. "." .. e.id
  if id then
    pcall(rq.agent.control, name, { label = e.label, button = id })
  else
    pcall(rq.agent.control, name)
  end
end

local function mp_erase()
  for id, e in pairs(mp.by_id) do
    mp_control(e, nil)
    if mp.made then m(MP_GRID, "T_ButtonGroup@eraseButton", id) end
    e.button, e.cell = nil, nil
  end
  mp.by_id, mp.sig = {}, nil
end

-- The z of the panel's buttons: AREA DISPLAY's (T_MapParts::create set the group's z before ours).
local function mp_z()
  local idx = m(MP_GRID, "T_ButtonGroup@getButtonIndex", MP_AREA_OFF)
  if not idx or idx < 0 then return nil end
  return m({ "g_sMapParts", "m_sButton", "m_asButton", idx }, "T_Button@getZ")
end

local function mp_add(e, cell)
  local id = MP_BASE + cell
  local f = mp_faces(e.icon)
  m(MP_GRID, "T_ButtonGroup@addButtonRect", id, MP_W, MP_H, MP_W, MP_H, MP_W, MP_H)
  local idx = m(MP_GRID, "T_ButtonGroup@getButtonIndex", id)
  if not idx or idx < 0 then return false end
  for state = 0, 2 do
    m({ "g_sMapParts", "m_sButton", "m_asButton", idx, "m_aspButton", state, "m_spBase" },
      "T_TextSprite@setCg", f[state + 1])
  end
  -- The game's frames (ＣＧ_システムボタン作成): yellow, red under the cursor while inactive.
  m(MP_GRID, "T_ButtonGroup@setButtonFrame", id, 0, -1, -1, 216, 255, 0, 102, MIN_INT, MIN_INT, 0)
  m(MP_GRID, "T_ButtonGroup@setButtonFrame", id, 1, -1, -1, 255, 0, 0, 128, MIN_INT, MIN_INT, 0)
  m(MP_GRID, "T_ButtonGroup@setButtonFrame", id, 2, -1, -1, 216, 255, 0, 102, MIN_INT, MIN_INT, 0)
  local z = mp_z()
  if z and z > 0 then m(MP_GRID, "T_ButtonGroup@setButtonZ", id, z) end
  m(MP_GRID, "T_ButtonGroup@setButtonPos", id, MP_X, MP_Y + MP_STEP * (cell - 1))
  m(MP_GRID, "T_ButtonGroup@setButtonSoundClick", id, 0)
  m(MP_GRID, "T_ButtonGroup@setButtonShow", id, not mp_hidden() and call("マップ部品_表示中") == true)
  m(MP_GRID, "T_ButtonGroup@setButtonActive", id, e.active)
  e.button, e.cell = id, cell
  mp.by_id[id] = e
  if mp.listed then mp_control(e, id) end
  return true
end

-- Asks every entry; makes the tabs again when the shown ones or their icons changed, else sets
-- enabled on the ones there.
local function mp_place()
  if not mp.made then return end
  local list, sig = {}, {}
  for _, e in ipairs(entries) do
    if e.group == "map" then
      e.shown_now = false
      if not e.removed then
        local shown, bad = ask(e, "shown")
        if shown == nil and not bad then shown = true end
        e.shown_now = shown == true
        if e.shown_now then
          if #list < MP_MAX then
            list[#list + 1] = e
            sig[#sig + 1] = e.mod .. "." .. e.id .. ":" .. tostring(e.icon)
          elseif not e.warned then
            e.warned = true
            logf("%s %s: no room left for a tab on the map (up to %d)", e.mod, e.id, MP_MAX)
          end
        end
      end
    end
  end
  sig = table.concat(sig, "\n")
  if sig ~= mp.sig then
    -- Not while the panel is suspended (a fight): a button made then would not be.
    if call("マップ部品_サスペンド状態") == true then return end
    mp_erase()
    for cell, e in ipairs(list) do
      e.active = is_enabled(e)
      if not mp_add(e, cell) then logf("%s %s: the tab was not made", e.mod, e.id) end
    end
    mp.sig = sig
    return
  end
  for id, e in pairs(mp.by_id) do
    local active = is_enabled(e)
    if active ~= e.active then
      e.active = active
      m(MP_GRID, "T_ButtonGroup@setButtonActive", id, active)
    end
  end
end

-- The tabs that take the keys, top to bottom.
local function mp_keys()
  local out = {}
  for cell = 1, MP_MAX do
    local e = mp.by_id[MP_BASE + cell]
    if e and e.active then out[#out + 1] = e.button end
  end
  return out
end

local function mp_install()
  mp.hooked = true
  hook("T_MapParts@delete", { before = function()
    for _, e in pairs(mp.by_id) do
      mp_control(e, nil)
      e.button, e.cell = nil, nil
    end
    mp.made, mp.by_id, mp.sig, mp.listed = false, {}, nil, false
  end })
  hook("T_MapParts@create", { after = function()
    mp.made, mp.by_id, mp.sig = true, {}, nil
    mp_place()
  end })
  -- The panel shows its whole group, the tabs too: hidden again while a mod hides them (2.88.0).
  local function keep_hidden()
    if not mp.made or not mp_hidden() then return end
    for id in pairs(mp.by_id) do m(MP_GRID, "T_ButtonGroup@setButtonShow", id, false) end
  end
  hook("T_MapParts@setShow", { after = keep_hidden })
  hook("T_MapParts@resume", { after = keep_hidden })
  hook("T_Map@checkInput", { before = function() mp.input_at = rq.time_ms() end })
  rq.on_frame(function()
    if not mp.made then return end
    local now = rq.time_ms()
    local live = now - mp.input_at < 300 and not mp_hidden()
    if live ~= mp.listed then
      mp.listed = live
      for id, e in pairs(mp.by_id) do mp_control(e, live and id or nil) end
    end
    if not mp.dirty and now < mp.next_ask then return end
    mp.dirty, mp.next_ask = false, now + 200
    mp_place()
  end)
  hook("T_MapParts@exec", { before = function(h)
    local e = mp.by_id[h.args[1]]
    if not e then return end
    m(MP_WIN, "T_MapParts@hideComment", -1)
    if e.removed or not e.active then
      call("効果音_エラー")
      return
    end
    call("効果音_クリック")
    local ok, err = pcall(e.on_click, e.handle)
    if not ok then logf("%s %s on_click: %s", e.mod, e.id, tostring(err)) end
  end })
  hook("T_MapParts@showComment", { before = function()
    mp.tip_was = rq.ain.global("g_sMapParts", "m_nCommentID")
  end, after = function(h)
    local id = h.args[1]
    local e = mp.by_id[id]
    if not e or e.removed or mp.tip_was == id then return end
    local tip = ask(e, "tip")
    if type(tip) ~= "string" or tip == "" then return end
    local y = MP_Y + MP_STEP * (e.cell - 1)
    -- The comment window starts a line at "@", as the game's own texts do. It goes left of the
    -- tab: the game puts it at the screen's right edge, over the panel, when it does not fit.
    call("ボタン説明_表示", id, e.label, (tip:gsub("\n", "@")), 0, y, 500)
    local w = call("説明_幅")
    if type(w) == "number" and w > 0 then call("説明_位置設定", math.max(0, MP_X - w - 2), y) end
  end })
  local function area() return call("マップ部品_エリア表示中") == true and MP_AREA_ON or MP_AREA_OFF end
  local function step(from, d)
    local list = mp_keys()
    for i, id in ipairs(list) do
      if id == from then return list[i + d] or from end
    end
    return from
  end
  hook("マップ_左矢印", { after = function(h)
    local id = h.args[1]
    if mp.by_id[id] then
      h.result = id
    elseif (id == MP_AREA_ON or id == MP_AREA_OFF) and not mp_hidden() then
      local first = mp_keys()[1]
      if first then h.result = first end
    end
  end })
  hook("マップ_右矢印", { after = function(h)
    if mp.by_id[h.args[1]] then h.result = area() end
  end })
  hook("マップ_上矢印", { after = function(h)
    local id = h.args[1]
    if mp.by_id[id] then h.result = step(id, -1) end
  end })
  hook("マップ_下矢印", { after = function(h)
    local id = h.args[1]
    if mp.by_id[id] then h.result = step(id, 1) end
  end })
end

-- ---- The town ("town", 2.81.0) ----
--
-- A mod's place in the town, in the castle's column: while Rance Castle is shut (ランス城_オープン確認
-- false when the hub is made) the first shown entry is that column, a button of the hub itself; the
-- other shown entries, and all of them while the castle is open, are buttons of the kit at the
-- column's foot, drawn by uikit_town.lua (priv.town_buttons and priv.town_click below), whose
-- rq.on_frame runs before the mods' so a mod's page covers them.
--   after T_Town@create       the hub's buttons are made (T_Town::create, at each showing of the
--                             hub): while the castle is shut the game made the castle's button
--                             600011 (key F1) inactive; it gets the entry's faces through
--                             rq.ain.method on its sprites (T_ButtonSprite: state 0's base under the
--                             hub's picture, state 1's the inactive look, state 0's frame the look
--                             under the mouse) and is made active, or not, by enabled
--   before T_Town@delete      forget it
--   before T_Town@exec        600011 only (`only`, checked in C): the entry's click; the game's exec,
--                             which would leave the hub for the castle, is skipped and answers
--                             false, so the hub's loop goes on. The button played the click itself
--   before T_Town@checkInput  the hub takes input (each pass of its loop): the kit's buttons and the
--                             agents' control only then, not under the SYSTEM menu or a dialog
--   after T_Shop@create, T_Quest@create, T_Party@create   the screen made its town tabs
--                             (街マップ_タブ作成, which leaves out 600011 while the castle is not
--                             open to the player): the first shown entry's tab is added in the
--                             castle's place, 256 × 45 at 0,8, F1, as _街マップ_タブ作成 makes one
--   after T_Shop@run, T_Quest@run, T_Party@run   the tab clicked: the screen answers 600011 (the
--                             castle), made 600001 (the hub); on_click runs once the hub takes input
--   rq.on_frame               shown and enabled asked every 200 ms while the hub shows, or at once
--                             after a set; a change in the column's entry or its look makes it again
-- While the hub shows a town of a mod's own (rq.town, town.lua: priv.town_own), the group places
-- nothing: no column, no buttons of the kit, no tab on the other screens.
local TW_ID, TW_KEY, TW_HUB = 600011, 112, 600001
local TW_TOWN = { "g_sTown", "m_sButton" }
local TW_W, TW_H = 256, 588
local TW_MAX = 4                     -- the kit's buttons at the column's foot
local TW_BX, TW_BY, TW_BW, TW_BH, TW_BSTEP = 4, 537, 248, 45, 49
local TW_SCREENS = {
  { name = "frostbuy", create = "T_Shop@create", run = "T_Shop@run", path = { "g_sShop", "m_sButton" } },
  { name = "quests", create = "T_Quest@create", run = "T_Quest@run", path = { "g_sQuest", "m_sButton2" } },
  { name = "party-edit", create = "T_Party@create", run = "T_Party@run", path = { "g_sParty", "m_sButton" } },
}
-- The hub's picture of the four columns (11001), the same under the mouse (11002, a yellow line
-- inside the frame and the picture lit) and greyed (11003); the castle's bright tab (11005).
local TW_CG, TW_CG_LIT, TW_CG_GREY, TW_CG_TAB = 11001, 11002, 11003, 11005
local TW_TEXT = { 236, 232, 176 }
local TW_OUTLINE = { 58, 53, 24 }
-- The other screens' backgrounds lay this over the hub's top rows (11011, 11101: 0,47,33 at 179).
local TW_DIM = { 0, 47, 33, 179 }

local tw = {
  hooked = false,
  made = false,      -- the hub exists (after T_Town@create, until delete)
  shut = false,      -- the castle was shut when the hub was made
  column = nil,      -- the entry that is the castle's column now
  active = false,    -- that column is active
  idx = nil,         -- its index in the hub's button group
  sig = nil,         -- the column's entry and look, as made
  restore = nil,     -- the castle's own faces, to put back
  input_at = -1000,  -- rq.time_ms() of the hub's last checkInput
  listed = false,    -- the column is an agents' control now
  next_ask = 0,
  dirty = false,
  tabs = {},         -- screen name -> the entry whose tab is there now
  pending = nil,     -- an entry whose tab was clicked on another screen
  faces = {},        -- look key -> faces
  nfaces = 0,
}

local function tw_path(base, ...)
  local p = {}
  for i, v in ipairs(base) do p[i] = v end
  for _, v in ipairs({ ... }) do p[#p + 1] = v end
  return p
end

-- A town of a mod's own shows in the game's hub's place (rq.town).
local function tw_own()
  return priv.town_own ~= nil and priv.town_own() == true
end

-- call gives nil for a false answer, as for a failure: the castle is open only on a true one.
local function tw_shut()
  return call("ランス城_オープン確認") ~= true
end

-- The town tabs' text (the kit's town tabs, FitText2 as the game fits its tabs): from 26 down by 2
-- to 14 at spacing 0.95, then closer down to 0.5.
local function tw_label(label, x, y, w, h)
  local room = w - 2 * 34
  local style = { font = "game", face = 258, bold = true, size = 26, spacing = 0.95 }
  while style.size > 14 and rq.hud.text_width(label, style) > room do style.size = style.size - 2 end
  if rq.hud.text_width(label, style) > room then
    local lo, hi = 10, 19
    while hi - lo > 1 do
      local mid = (lo + hi) // 2
      style.spacing = mid / 20
      if rq.hud.text_width(label, style) <= room then lo = mid else hi = mid end
    end
    style.spacing = lo / 20
  end
  return { text = label, font = "game", face = 258, bold = true, size = style.size, spacing = style.spacing,
    color = TW_TEXT, outline = TW_OUTLINE, x = x, y = y, w = w, h = h, align = "center", valign = "center" }
end

-- The column, 256 × 588, from the hub's picture `base`: the mod's picture under the frame's left,
-- right and top strips (the frame and the title plate), or the castle's own column with its picture
-- darkened; the castle's name covered with the plate's plain middle, the label on it.
local function tw_column(e, base, lit)
  local L = {}
  if e.picture then
    L[#L + 1] = { cg = e.picture, x = 0, y = 0, w = TW_W, h = TW_H }
    if lit then L[#L + 1] = { fill = { 255, 255, 96, 24 }, x = 8, y = 56, w = 240, h = 532 } end
    L[#L + 1] = { cg = base, src = { 0, 0, 8, TW_H }, x = 0, y = 0 }
    L[#L + 1] = { cg = base, src = { 248, 0, 8, TW_H }, x = 248, y = 0 }
    L[#L + 1] = { cg = base, src = { 8, 0, 240, 56 }, x = 8, y = 0 }
  else
    L[#L + 1] = { cg = base, src = { 0, 0, TW_W, TW_H } }
    L[#L + 1] = { fill = { 10, 18, 12, lit and 236 or 246 }, x = 8, y = 56, w = 240, h = 532 }
  end
  L[#L + 1] = { cg = base, src = { 40, 8, 4, 45 }, x = 38, y = 8, w = 180, h = 45 }
  L[#L + 1] = tw_label(e.label, 4, 8, 248, 45)
  return L
end

-- An entry's faces, kept by its label and picture: the column (normal, inactive, under the mouse),
-- the tab on the other screens (its plate dimmed as their backgrounds dim it, and bright under the
-- mouse, drawn 4 right as the game draws its tab frames).
local function tw_faces(e)
  local key = e.label .. "\0" .. tostring(e.picture)
  local f = tw.faces[key]
  if f then return f end
  tw.nfaces = tw.nfaces + 1
  local n = tw.nfaces
  local function face(name, layers, w, h)
    return rq.image.compose(string.format("rq.gamebutton:town:%d:%s", n, name), layers, { w = w, h = h })
  end
  local normal = tw_column(e, TW_CG, false)
  local grey = tw_column(e, TW_CG_GREY, false)
  grey[#grey + 1] = { fill = { 24, 24, 24, 120 } }
  local plate = {
    { cg = TW_CG, src = { 0, 8, TW_W, 45 } },
    { cg = TW_CG, src = { 40, 8, 4, 45 }, x = 38, y = 0, w = 180, h = 45 },
    tw_label(e.label, 4, 0, 248, 45),
    { fill = TW_DIM },
  }
  local bright = {
    { cg = TW_CG_TAB },
    { cg = TW_CG_TAB, src = { 36, 0, 4, 45 }, x = 34, y = 0, w = 180, h = 45 },
    tw_label(e.label, 0, 0, 248, 45),
  }
  f = { key = key, normal = face("normal", normal, TW_W, TW_H), grey = face("grey", grey, TW_W, TW_H),
    lit = face("lit", tw_column(e, TW_CG_LIT, true), TW_W, TW_H),
    tab = face("tab", plate, TW_W, 45), tab_lit = face("tab-lit", bright, 248, 45) }
  tw.faces[key] = f
  return f
end

-- The castle's own faces, to put back when no entry is the column any more: state 0 see-through
-- over the hub's picture, the greyed and the lit cuts.
local function tw_restore_faces()
  if tw.restore then return tw.restore end
  tw.restore = {
    normal = rq.image.compose("rq.gamebutton:town:castle:normal", { { fill = { 0, 0, 0, 0 }, mode = "copy" } },
      { w = TW_W, h = TW_H }),
    grey = rq.image.compose("rq.gamebutton:town:castle:grey", { { cg = TW_CG_GREY, src = { 0, 0, TW_W, TW_H } } },
      { w = TW_W, h = TW_H }),
    lit = rq.image.compose("rq.gamebutton:town:castle:lit", { { cg = TW_CG_LIT, src = { 0, 0, TW_W, TW_H } } },
      { w = TW_W, h = TW_H }),
  }
  return tw.restore
end

local function tw_name(e) return e.mod .. "." .. e.id end

local function tw_control(e, on)
  if on then
    pcall(rq.agent.control, tw_name(e), { label = e.label, button = TW_ID })
  else
    pcall(rq.agent.control, tw_name(e))
  end
end

-- The shown entries, in the order they were added.
local function tw_shown()
  local list = {}
  for _, e in ipairs(entries) do
    if e.group == "town" then
      e.shown_now = false
      if not e.removed then
        local shown, bad = ask(e, "shown")
        if shown == nil and not bad then shown = true end
        e.shown_now = shown == true
        if e.shown_now then list[#list + 1] = e end
      end
    end
  end
  return list
end

-- The faces set on the hub's button 600011.
local function tw_set_faces(normal, grey, lit)
  local idx = m(TW_TOWN, "T_ButtonGroup@getButtonIndex", TW_ID)
  if not idx or idx < 0 then return false end
  tw.idx = idx
  local function sp(state, field) return { "g_sTown", "m_sButton", "m_asButton", idx, "m_aspButton", state, field } end
  m(sp(0, "m_spBase"), "T_TextSprite@setCg", normal)
  m(sp(1, "m_spBase"), "T_TextSprite@setCg", grey)
  m(sp(0, "m_spFrame"), "T_TextSprite@setCg", lit)
  -- A sprite given a CG starts again at 0,0 and z 0: the button's place, z and show again.
  m(TW_TOWN, "T_ButtonGroup@setButtonPos", TW_ID, 0, 0)
  m(TW_TOWN, "T_ButtonGroup@setButtonZ", TW_ID, 2)
  m(TW_TOWN, "T_ButtonGroup@setButtonShow", TW_ID, true)
  return true
end

-- Asks the entries; makes the column again when its entry or look changed, else sets enabled.
local function tw_place()
  if not tw.made then return end
  local list = tw_shown()
  local e = tw.shut and not tw_own() and list[1] or nil
  local sig = e and (tw_name(e) .. "\0" .. e.label .. "\0" .. tostring(e.picture)) or nil
  if sig ~= tw.sig then
    if tw.column and tw.listed then tw_control(tw.column, false) end
    if e then
      local f = tw_faces(e)
      if tw_set_faces(f.normal, f.grey, f.lit) then
        tw.column, tw.active = e, is_enabled(e)
        m(TW_TOWN, "T_ButtonGroup@setButtonActive", TW_ID, tw.active)
        if tw.listed then tw_control(e, true) end
      else
        logf("%s %s: the castle's column was not found on the hub", e.mod, e.id)
        tw.column = nil
      end
    elseif tw.column then
      -- No entry any more: the castle's own look, shut.
      local r = tw_restore_faces()
      tw_set_faces(r.normal, r.grey, r.lit)
      m(TW_TOWN, "T_ButtonGroup@setButtonActive", TW_ID, false)
      tw.column = nil
    end
    tw.sig = sig
    return
  end
  if tw.column then
    local active = is_enabled(tw.column)
    if active ~= tw.active then
      tw.active = active
      m(TW_TOWN, "T_ButtonGroup@setButtonActive", TW_ID, active)
    end
  end
end

local function tw_click(e)
  if e.removed then return end
  local ok, err = pcall(e.on_click, e.handle)
  if not ok then logf("%s %s on_click: %s", e.mod, e.id, tostring(err)) end
end

-- The kit's buttons at the column's foot (uikit_town.lua draws them): nil unless the hub takes
-- input. Each { e, id, label, enabled, tip, x, y, w, h }, from the bottom up.
function priv.town_buttons()
  if not tw.made or rq.time_ms() - tw.input_at >= 300 or tw_own() then return nil end
  local out = {}
  for _, e in ipairs(entries) do
    if e.group == "town" and not e.removed and e.shown_now and e ~= tw.column then
      if #out >= TW_MAX then
        if not e.warned then
          e.warned = true
          logf("%s %s: no room left for a button on the castle's column (up to %d)", e.mod, e.id, TW_MAX)
        end
      else
        local i = #out
        out[i + 1] = { e = e, id = e.mod .. "-" .. e.id, label = e.label, enabled = is_enabled(e),
          tip = type(e.tip) == "string" and e.tip or nil, x = TW_BX, y = TW_BY - TW_BSTEP * i, w = TW_BW, h = TW_BH }
      end
    end
  end
  return out[1] and out or nil
end

function priv.town_click(e) tw_click(e) end

local function tw_tab(s)
  tw.tabs[s.name] = nil
  if not tw_shut() or tw_own() then return end
  local e = tw_shown()[1]
  if not e then return end
  local path = s.path
  -- The screen made its town tabs (the Party screen only in its town modes), and no castle's tab.
  local other
  for id = 600012, 600014 do
    local i = m(path, "T_ButtonGroup@getButtonIndex", id)
    if i and i >= 0 then
      other = i
      break
    end
  end
  if not other then return end
  local own = m(path, "T_ButtonGroup@getButtonIndex", TW_ID)
  if own and own >= 0 then return end
  local f = tw_faces(e)
  m(path, "T_ButtonGroup@addButtonRect", TW_ID, TW_W, 45, -1, -1, -1, -1)
  local idx = m(path, "T_ButtonGroup@getButtonIndex", TW_ID)
  if not idx or idx < 0 then
    logf("%s %s: the tab was not made on %s", e.mod, e.id, s.name)
    return
  end
  m(tw_path(path, "m_asButton", idx, "m_aspButton", 0, "m_spBase"), "T_TextSprite@setCg", f.tab)
  m(path, "T_ButtonGroup@setButtonFrameCg", TW_ID, 0, f.tab_lit, 4, 0, 0)
  local z = m(tw_path(path, "m_asButton", other), "T_Button@getZ")
  if z and z > 0 then m(path, "T_ButtonGroup@setButtonZ", TW_ID, z) end
  m(path, "T_ButtonGroup@setButtonPos", TW_ID, 0, 8)
  m(path, "T_ButtonGroup@setButtonKey", TW_ID, TW_KEY)
  m(path, "T_ButtonGroup@setButtonShow", TW_ID, true)
  m(path, "T_ButtonGroup@setButtonActive", TW_ID, is_enabled(e))
  tw.tabs[s.name] = e
  tw_control(e, true)
end

local function tw_install()
  tw.hooked = true
  hook("T_Town@create", { after = function()
    tw.made, tw.shut, tw.column, tw.sig, tw.listed = true, tw_shut(), nil, nil, false
    tw_place()
  end })
  hook("T_Town@delete", { before = function()
    if tw.column and tw.listed then tw_control(tw.column, false) end
    tw.made, tw.column, tw.sig, tw.listed = false, nil, nil, false
  end })
  hook("T_Town@exec", { only = { [1] = TW_ID }, before = function(h)
    local e = tw.column
    if not e then return end
    h.skip = true
    h.result = false
    if e.removed or not tw.active then
      call("効果音_エラー")
      return
    end
    tw_click(e)
  end })
  hook("T_Town@checkInput", { before = function() tw.input_at = rq.time_ms() end })
  for _, s in ipairs(TW_SCREENS) do
    hook(s.create, { after = function() tw_tab(s) end })
    hook(s.run, { after = function(h)
      local e = tw.tabs[s.name]
      if not e then return end
      tw.tabs[s.name] = nil
      tw_control(e, false)
      if h.result == TW_ID then
        h.result = TW_HUB
        tw.pending = e
      end
    end })
  end
  -- The first entry added while the hub shows (a mod's call from a job or a callback): the hub's
  -- buttons are there already, made before the hooks. At a mod's load the game does not run yet.
  local ok, idx = pcall(method, TW_TOWN, "T_ButtonGroup@getButtonIndex", TW_ID)
  if ok and math.type(idx) == "integer" and idx >= 0 then
    tw.made, tw.shut = true, tw_shut()
  end
  rq.on_frame(function()
    if not tw.made then return end
    local now = rq.time_ms()
    local live = now - tw.input_at < 300
    if live ~= tw.listed then
      tw.listed = live
      if tw.column then tw_control(tw.column, live) end
    end
    if live and tw.pending then
      local e = tw.pending
      tw.pending = nil
      tw_click(e)
    end
    if not tw.dirty and now < tw.next_ask then return end
    tw.dirty, tw.next_ask = false, now + 200
    tw_place()
  end)
end

local function check_text(v, what, where)
  if type(v) ~= "string" or v == "" then error(where .. ": " .. what .. " must be a non-empty string", 3) end
end

function gamebutton.add(spec)
  if type(spec) ~= "table" then error("rq.gamebutton.add: spec must be a table", 2) end
  local group = spec.group or "system-menu"
  if not GROUPS[group] then error("rq.gamebutton.add: unknown group " .. tostring(group), 2) end
  check_text(spec.id, "id", "rq.gamebutton.add")
  check_text(spec.label, "label", "rq.gamebutton.add")
  -- "status" (2.58.0): spot "title" (the default, buttons) or "left" (icons, with no on_click).
  local spot = nil
  if group == "status" then
    spot = spec.spot == nil and "title" or spec.spot
    if not ST_SPOTS[spot] then error("rq.gamebutton.add: spot must be \"title\" or \"left\"", 2) end
  elseif spec.spot ~= nil then
    error("rq.gamebutton.add: spot is for the \"status\" group only", 2)
  end
  if spot == "left" then
    if spec.on_click ~= nil then
      error("rq.gamebutton.add: a \"left\" entry is an icon, with no on_click", 2)
    end
  elseif type(spec.on_click) ~= "function" then
    error("rq.gamebutton.add: on_click must be a function", 2)
  end
  if spec.enabled ~= nil and type(spec.enabled) ~= "boolean" and type(spec.enabled) ~= "function" then
    error("rq.gamebutton.add: enabled must be a boolean or a function", 2)
  end
  -- "status"'s title spot (2.59.0): list, text and on_state.
  if spec.list ~= nil and spot ~= "title" then
    error("rq.gamebutton.add: list is for the \"status\" group's title spot only", 2)
  end
  if spec.list ~= nil and type(spec.list) ~= "boolean" then
    error("rq.gamebutton.add: list must be true, false or nil", 2)
  end
  if spec.text ~= nil then
    if spot ~= "title" then error("rq.gamebutton.add: text is for the \"status\" group's title spot only", 2) end
    if type(spec.text) ~= "string" and type(spec.text) ~= "function" then
      error("rq.gamebutton.add: text must be a string or a function", 2)
    end
  end
  if spec.on_state ~= nil then
    if group ~= "status" then error("rq.gamebutton.add: on_state is for the \"status\" group only", 2) end
    if type(spec.on_state) ~= "function" then error("rq.gamebutton.add: on_state must be a function", 2) end
  end
  if group == "status" or group == "map" then
    local icon_ok = math.type(spec.icon) == "integer" and spec.icon > 0
    if group == "status" and type(spec.icon) == "function" then icon_ok = true end
    -- An entry that asks for the list may have a text instead (2.59.0).
    local text_only = spec.icon == nil and spec.list == true and spec.text ~= nil
    if not icon_ok and not text_only then
      error("rq.gamebutton.add: a \"" .. group .. "\" entry needs icon, a CG number"
        .. (group == "status" and " or a function (or, with list = true, a text)" or ""), 2)
    end
    if spec.tip ~= nil and type(spec.tip) ~= "string" and type(spec.tip) ~= "function" then
      error("rq.gamebutton.add: tip must be a string or a function", 2)
    end
    if spec.shown ~= nil and type(spec.shown) ~= "boolean" and type(spec.shown) ~= "function" then
      error("rq.gamebutton.add: shown must be a boolean or a function", 2)
    end
  elseif spec.tip ~= nil and type(spec.tip) ~= "string" then
    error("rq.gamebutton.add: tip must be a string", 2)
  end
  -- "town" (2.81.0): shown and picture.
  if group == "town" then
    if spec.shown ~= nil and type(spec.shown) ~= "boolean" and type(spec.shown) ~= "function" then
      error("rq.gamebutton.add: shown must be a boolean or a function", 2)
    end
    if spec.picture ~= nil and spec.picture ~= false
      and not (math.type(spec.picture) == "integer" and spec.picture > 0) then
      error("rq.gamebutton.add: picture must be a CG number", 2)
    end
  elseif spec.picture ~= nil then
    error("rq.gamebutton.add: picture is for the \"town\" group only", 2)
  end
  local mod = rq.mod and rq.mod.id and rq.mod.id() or "?"
  for _, e in ipairs(entries) do
    if not e.removed and e.mod == mod and e.id == spec.id then
      error("rq.gamebutton.add: this mod already has an entry " .. spec.id, 2)
    end
  end
  local e = { group = group, mod = mod or "?", id = spec.id, label = spec.label, tip = spec.tip,
    enabled = spec.enabled, on_click = spec.on_click, icon = spec.icon, shown = spec.shown, spot = spot,
    list = spec.list, text = spec.text, on_state = spec.on_state,
    state = group == "status" and "hidden" or nil, picture = spec.picture or nil }
  local handle = {}
  function handle.id() return e.mod .. "." .. e.id end
  -- "status" (2.59.0): where it is on the page's last draw.
  function handle.state()
    if group ~= "status" then return nil end
    if e.removed then return "hidden" end
    return e.state or "hidden"
  end
  function handle.set(opts)
    if type(opts) ~= "table" then error("rq.gamebutton handle set: opts must be a table", 2) end
    if opts.label ~= nil then check_text(opts.label, "label", "rq.gamebutton handle set"); e.label = opts.label end
    -- skill-window: a label, a tip or enabled shows from the next build of the list.
    if opts.tip ~= nil then
      if type(opts.tip) ~= "string" and not ((group == "status" or group == "map") and type(opts.tip) == "function") then
        error("rq.gamebutton handle set: tip must be a string", 2)
      end
      e.tip = opts.tip ~= "" and opts.tip or nil
    end
    if group == "status" or group == "map" then
      if opts.icon ~= nil then
        local icon_ok = math.type(opts.icon) == "integer" and opts.icon > 0
        if group == "status" and type(opts.icon) == "function" then icon_ok = true end
        if not icon_ok then
          error("rq.gamebutton handle set: icon must be a CG number"
            .. (group == "status" and " or a function" or ""), 2)
        end
        e.icon = opts.icon
        e.warned_icon = nil
      end
      if opts.text ~= nil then
        if spot ~= "title" then error("rq.gamebutton handle set: text is for the \"status\" group's title spot only", 2) end
        if type(opts.text) ~= "string" and type(opts.text) ~= "function" then
          error("rq.gamebutton handle set: text must be a string or a function", 2)
        end
        local text = opts.text ~= "" and opts.text or nil
        if text == nil and e.icon == nil then
          error("rq.gamebutton handle set: an entry with no icon needs its text", 2)
        end
        e.text = text
      end
      if opts.shown ~= nil then
        if type(opts.shown) ~= "boolean" and type(opts.shown) ~= "function" then
          error("rq.gamebutton handle set: shown must be a boolean or a function", 2)
        end
        e.shown = opts.shown
      end
    end
    -- "town" (2.81.0): shown and picture (false: none).
    if group == "town" then
      if opts.shown ~= nil then
        if type(opts.shown) ~= "boolean" and type(opts.shown) ~= "function" then
          error("rq.gamebutton handle set: shown must be a boolean or a function", 2)
        end
        e.shown = opts.shown
      end
      if opts.picture ~= nil then
        if opts.picture ~= false and not (math.type(opts.picture) == "integer" and opts.picture > 0) then
          error("rq.gamebutton handle set: picture must be a CG number or false", 2)
        end
        e.picture = opts.picture or nil
      end
    elseif opts.picture ~= nil then
      error("rq.gamebutton handle set: picture is for the \"town\" group only", 2)
    end
    if opts.enabled ~= nil then
      if type(opts.enabled) ~= "boolean" and type(opts.enabled) ~= "function" then
        error("rq.gamebutton handle set: enabled must be a boolean or a function", 2)
      end
      e.enabled = opts.enabled
    end
    -- status: at once while the page is open. map: at the next frame.
    if group == "status" and st.made then st_place(rq.statuspage.chara()) end
    if group == "map" then mp.dirty = true end
    -- town: the column at the next frame; the kit's buttons at once.
    if group == "town" then tw.dirty = true end
  end
  function handle.remove()
    if e.removed then return end
    e.removed = true
    if group == "system-menu" then
      if #live("system-menu") == 0 then uncompose() end
    elseif group == "status" then
      if e.button then st_control(e, nil) end
      if st.made then st_place(rq.statuspage.chara()) end
    elseif group == "map" then
      mp.dirty = true
    elseif group == "town" then
      tw.dirty = true
    else
      if e.button then
        sw_control(e, nil)
        m(SW_GRID, "T_ButtonGroup@setButtonShow", e.button, false)
        m(SW_GRID, "T_ButtonGroup@setButtonActive", e.button, false)
      end
      e.placed = false
    end
  end
  e.handle = handle
  entries[#entries + 1] = e
  if group == "system-menu" then
    compose()
    if not hooked then install() end
  elseif group == "status" then
    if not st.hooked then st_install() end
    if st.made then st_place(rq.statuspage.chara()) end
  elseif group == "map" then
    if not mp.hooked then mp_install() end
    mp.dirty = true
  elseif group == "town" then
    if not tw.hooked then tw_install() end
    tw.dirty = true
  elseif not sw.hooked then
    sw_install()
  end
  return handle
end

-- Hides a group's buttons on the game's screen while the calling mod shows them its own way
-- (2.88.0): only "map". Each mod's ask; hidden while any mod asks.
function gamebutton.hide(group, hidden)
  if group ~= "map" then
    error("rq.gamebutton.hide: only the \"map\" group's tabs can be hidden", 2)
  end
  if type(hidden) ~= "boolean" then error("rq.gamebutton.hide: hidden must be true or false", 2) end
  local mod = rq.mod and rq.mod.id and rq.mod.id() or "?"
  local was = mp_hidden()
  mp.hiders[mod] = hidden or nil
  local now = mp_hidden()
  if now == was then return end
  logf("%s %s the map's tabs", mod, now and "hides" or "shows")
  if not mp.made then return end
  local shown = not now and call("マップ部品_表示中") == true
  for id, e in pairs(mp.by_id) do
    m(MP_GRID, "T_ButtonGroup@setButtonShow", id, shown)
    if now then mp_control(e, nil) end
  end
  if now then mp.listed = false end
end

-- The groups and their entries, for agents and the Lab.
function gamebutton.groups()
  local list = {}
  for _, e in ipairs(live("system-menu")) do
    list[#list + 1] = { id = e.mod .. "." .. e.id, mod = e.mod, label = e.label, enabled = is_enabled(e) }
  end
  local mode = 0
  pcall(function() mode = g("g_sSystemMenu", "m_nMode") end)
  local skill = {}
  for _, e in ipairs(live("skill-window")) do
    skill[#skill + 1] = { id = e.mod .. "." .. e.id, mod = e.mod, label = e.label, enabled = is_enabled(e),
      placed = e.placed == true, button = e.button, x = e.cell and SW_CELLS[e.cell][1],
      y = e.cell and SW_CELLS[e.cell][2] }
  end
  local status = {}
  local L = st.list
  for _, e in ipairs(live("status")) do
    local on = e.placed or e.row ~= nil
    status[#status + 1] = { id = e.mod .. "." .. e.id, mod = e.mod, label = e.label,
      enabled = on and e.active == true or (not on and is_enabled(e, rq.statuspage.chara())),
      shown = e.shown_now == true, placed = e.placed == true, button = e.button,
      x = e.cell and ST_CELLS[e.cell][1] or (e.row and LIST_RIGHT - L.w),
      y = e.cell and ST_CELLS[e.cell][2] or (e.row and LIST_Y + ROW_H * (e.row - 1)), spot = e.spot,
      icon = e.icon_now, state = e.state or "hidden", list = e.list, row = e.row, text = e.text_now }
  end
  -- The status page's MODS list (until 2.69.0 a second local `list`, which hid the menu's entries).
  local mods_list = { shown = L.shown == true, open = L.open == true, rows = {} }
  if L.shown then
    local c = ST_CELLS[ST_MODS]
    mods_list.button, mods_list.x, mods_list.y, mods_list.width = ST_MODS_ID, c[1], c[2], L.w
    for i, e in ipairs(L.rows) do mods_list.rows[i] = e.mod .. "." .. e.id end
  end
  local map = {}
  for _, e in ipairs(live("map")) do
    local tip = ask(e, "tip")
    map[#map + 1] = { id = e.mod .. "." .. e.id, mod = e.mod, label = e.label,
      enabled = e.button and e.active == true or (not e.button and is_enabled(e)),
      shown = e.shown_now == true, placed = e.button ~= nil, button = e.button,
      x = e.cell and MP_X, y = e.cell and (MP_Y + MP_STEP * (e.cell - 1)),
      icon = e.icon, tip = type(tip) == "string" and tip ~= "" and tip or nil }
  end
  -- town (2.81.0): the column, or a button of the kit at its foot drawn on the last update (the hub
  -- takes input and no page of the kit or travel map covers it).
  local town = {}
  local kit_buttons = {}
  for e, b in pairs(priv.town_drawn or {}) do kit_buttons[e] = b end
  for _, e in ipairs(live("town")) do
    local b = kit_buttons[e]
    local col = tw.made and tw.column == e
    town[#town + 1] = { id = e.mod .. "." .. e.id, mod = e.mod, label = e.label,
      enabled = col and tw.active or (not col and is_enabled(e)), shown = e.shown_now == true,
      placed = col or b ~= nil, button = col and TW_ID or nil, x = col and 0 or (b and b.x),
      y = col and 0 or (b and b.y) }
  end
  return {
    { name = "system-menu", open = mode > 0, row = #list > 0, entries = list },
    { name = "skill-window", open = sw_open(), entries = skill },
    { name = "status", open = rq.statuspage.chara() ~= nil, entries = status, list = mods_list },
    { name = "map", open = mp.made, entries = map, hidden = mp_hidden() },
    { name = "town", open = tw.made, castle = tw.made and not tw.shut, entries = town },
  }
end
