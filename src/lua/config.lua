-- rq.config (loader 1.8.0): a Mods tab in the game's Config screen. Each mod that calls
-- rq.config.page gets a row in its list; the row's page is drawn with rq.uikit.
--
-- How it fits in the game: Config's seven tabs are buttons 100001-100007 and each tab is a
-- class whose run() returns the next mode. The Mods tab is button 100009 (made by the engine
-- in コンフィグ共通_作成 once a page exists). Clicking it makes コンフィグ共通_処理 return 9;
-- the tab's run() then returns 7 with the Mods flag on, and Other 2 (T_ConfigEtc2) is made on
-- a blank page with no checkboxes, so the game keeps its own tabs, buttons, keys and sounds.
-- rq.config.settings (2.35.0) builds a page from a list of rows and keeps its values in the
-- mod's store; as_mod (modloader_roster.c) files those store calls under the mod.
-- Other 2 itself shows the engine's own settings as the 3D tab shows its own (2.68.0), with or
-- without mods: the window's magnification filter, the 3D at the window's size and Discord Rich
-- Presence, and the gamepad (2.84.0), which filter, sharp, discord and gamepad (modloader_config.c)
-- read and set.
-- RQ MOD's own page (2.85.0, src/lua/updates.lua) is first in the list and always there, so the Mods
-- tab is there with no mod page too: given through the loader's private table (config_engine_page).
local rq, set_tab, set_mods, as_mod, filter, sharp, discord, gamepad, priv = ...
local ui = rq.uikit
local hook = rq.ain.hook

local config = {}

local pages = {} -- in the order they were added
local by_id = {}
local current = 1
local installed = false
local mods = false    -- the next Other 2 is the Mods page
local building = false
local open = false    -- the Mods page is on screen
local hidden = false  -- a game dialog is over it
-- The keys (2.12.0): the tab whose page shows (100009 for Mods), whether the kit has the cursor,
-- and arrows still down after it gave the cursor back.
local cur_tab = nil
local kit_keys = false
local let_go = false
local RING = { 100001, 100002, 100003, 100004, 100005, 100006, 100007, 100009 }
local LIST_ROW = "list:rq.config.pages."
local ARROWS = { "up", "down", "left", "right" }

-- The kit takes the keys' cursor: the game's stays on id, turned off, and the kit's starts on target.
local function take_keys(id, target)
  pcall(rq.ain.call, "コンフィグ_選択設定", id, false)
  ui.focus(target)
  kit_keys = true
end

-- And gives it back, onto the game's button id. The arrow stays hidden from the game until it is
-- let go.
local function give_keys(id)
  kit_keys, let_go = false, true
  ui.focus(nil)
  pcall(rq.ain.call, "コンフィグ_選択設定", id, true)
end

local TABS = { "T_ConfigMessage", "T_ConfigSound", "T_ConfigWindow", "T_Config3D",
  "T_ConfigConfirm", "T_ConfigEtc", "T_ConfigEtc2" }
local BASES = { 40001, 40002, 40003, 40004, 40005, 40006, 40007 }
local OTHER2 = 40007

-- The page under the tabs: 12..1011 by 85..679, rows of one color each.
local PAGE = { x = 12, y = 85, w = 1000, h = 595 }
local LIST = { x = 24, y = 97, w = 220, h = 571 }
local BODY = { x = 262, y = 97, w = 738, h = 571 }

-- The strip under the tabs ends at 853 (Other 2 ends at 852): carry its frame to 973 for the
-- Mods tab, copying a column from the middle and then the right end.
local function strip(cg)
  return {
    { cg = cg },
    { cg = cg, src = { 500, 38, 1, 44 }, x = 852, y = 38, w = 120, h = 44, mode = "copy" },
    { cg = cg, src = { 852, 38, 2, 44 }, x = 972, y = 38, mode = "copy" },
  }
end

-- Other 2's picture (2.68.0): the 3D tab's three boxes copied from its picture (CG 40004), for the
-- engine's settings drawn in them (below). The settings box is narrowed to 300..569 by its two
-- halves (its inside is one color), clear of the game's "Connect to network", which ends at 267.
-- With the Mods tab, the strip under the tabs is carried to it too.
local CG_3D = 40004
local stripped = false

local function other2_cg()
  local l = stripped and strip(OTHER2) or { { cg = OTHER2 } }
  l[#l + 1] = { cg = CG_3D, src = { 270, 110, 135, 450 }, x = 300, y = 110, mode = "copy" }
  l[#l + 1] = { cg = CG_3D, src = { 435, 110, 135, 450 }, x = 435, y = 110, mode = "copy" }
  l[#l + 1] = { cg = CG_3D, src = { 579, 110, 300, 160 }, x = 579, y = 110, mode = "copy" }
  l[#l + 1] = { cg = CG_3D, src = { 579, 290, 400, 270 }, x = 579, y = 290, mode = "copy" }
  return l
end

-- The sound tab's picture (2.82.0) with a Voices row under Beep Voices, and "Mute when the window is
-- inactive" a row lower (below, the sound tab's Voices row). The band under Beep Voices is cleared
-- from a column of the page at the same rows (its stripes and its gradient run across, never
-- along); Beep Voices' bar and Mute box are copied 50 px down, where the slider and the check mark
-- are drawn, and its texts 48 px down, as the page's stripes repeat every 6 px.
local SOUND = 40002
local function sound_cg()
  local l = stripped and strip(SOUND) or { { cg = SOUND } }
  local parts = {
    { { 900, 338, 1, 122 }, 40, 338, 760, 122 }, -- the band, clear
    { { 105, 312, 54, 22 }, 62, 360 },   -- "Voices", out of "Beep Voices"
    { { 279, 314, 31, 16 }, 279, 362 },  -- Low
    { { 319, 314, 202, 17 }, 319, 364 }, -- the bar
    { { 527, 313, 35, 21 }, 527, 361 },  -- High
    { { 641, 306, 28, 28 }, 641, 356 },  -- the Mute box
    { { 681, 312, 44, 18 }, 681, 360 },  -- Mute
    { { 71, 366, 28, 28 }, 71, 416 },    -- the inactive box
    { { 110, 372, 530, 23 }, 110, 420 }, -- its text
  }
  for _, p in ipairs(parts) do
    l[#l + 1] = { cg = SOUND, src = p[1], x = p[2], y = p[3], w = p[4], h = p[5], mode = "copy" }
  end
  return l
end

local function blank_page()
  local l = strip(OTHER2)
  l[#l + 1] = { cg = OTHER2, src = { 950, PAGE.y, 1, PAGE.h }, x = PAGE.x, y = PAGE.y,
    w = PAGE.w, h = PAGE.h, mode = "copy" }
  return l
end

-- The tab in its three looks, from Other 2's (its label cut away) and the kit's tab text.
local function tab_cg(state, cg)
  local t = ui.themes.config.tab_text[state]
  local l = ui.layers({ cg = cg, src = { 0, 0, 120, 40 }, edge = { 6, 0, 6, 0 }, mid = { 8, 1 } }, 0, 0, 120, 40)
  l[#l + 1] = { text = "Mods", x = 0, y = 0, w = 120, h = 40, align = "center", valign = "center",
    size = t.size, color = { t.r, t.g, t.b }, edge = false, bold = true }
  return rq.image.compose("rq.config.tab." .. state, l, { w = 120, h = 40 })
end

local function install()
  installed = true
  if not set_tab(tab_cg("normal", 40061), tab_cg("hover", 40062), tab_cg("current", 40063)) then
    rq.log("config: this game has no Config tabs; pages stay hidden")
    return
  end
  stripped = true
  for _, cg in ipairs(BASES) do
    rq.image.compose(cg, cg == OTHER2 and other2_cg() or cg == SOUND and sound_cg() or strip(cg))
  end

  hook("コンフィグ共通_処理", {
    before = function(h)
      local id = h.args[1]
      if id == 100009 then
        h.skip, h.result = true, 9
      elseif open and (id == 100012 or id == 100013) then
        hidden = true -- the game asks before it goes to the title or quits
      end
    end,
    after = function() hidden = false end,
  })
  for i, cls in ipairs(TABS) do
    hook(cls .. "@create", { before = function() cur_tab = 100000 + i end })
    hook(cls .. "@run", {
      after = function(h)
        if h.result == 9 then
          mods, h.result = true, 7
        else
          mods = false
        end
      end,
    })
  end
  hook("T_ConfigEtc2@create", {
    before = function()
      -- Also when off: going to the title skips delete, so the flag may still be on.
      set_mods(mods)
      if not mods then return end
      cur_tab = 100009
      building = true
      rq.image.compose(OTHER2, blank_page())
    end,
    after = function()
      if not building then return end
      building = false
      rq.image.compose(OTHER2, other2_cg())
      -- Going to the title does not come back to コンフィグ共通_処理's after.
      open, hidden = true, false
      local p = pages[current]
      if p and p.on_open then pcall(p.on_open) end
    end,
  })
  hook("T_ConfigEtc2@delete", {
    before = function()
      if open and not building then
        open = false
        set_mods(false)
        local p = pages[current]
        if p and p.on_close then pcall(p.on_close) end
      end
    end,
  })
  hook("T_ConfigEtc2@createCheckBox", {
    before = function(h)
      if building then h.skip, h.result = true, true end
    end,
  })
  hook("T_ConfigEtc2@setValue", {
    before = function(h)
      if building or open then h.skip = true end
    end,
  })
  -- The tab row's Left and Right reach the Mods tab (2.12.0): the game's go round 100001 to
  -- 100007 only, skipping the open tab (コンフィグ共通_左矢印 / 右矢印).
  local function ring_step(id, d)
    local at
    for i, v in ipairs(RING) do if v == id then at = i end end
    if not at then return nil end
    for k = 1, #RING do
      local v = RING[(at - 1 + d * k) % #RING + 1]
      if v ~= cur_tab then return v end
    end
  end
  hook("コンフィグ共通_右矢印", { after = function(h)
    local r = ring_step(h.args[1], 1)
    if r then h.result = r end
  end })
  hook("コンフィグ共通_左矢印", { after = function(h)
    local r = ring_step(h.args[1], -1)
    if r then h.result = r end
  end })
  -- On the Mods page, Down from a tab or the top buttons gives the cursor to the page's list (the
  -- blank Other 2 page has nothing to go to): the game's cursor stays and is turned off, the kit's
  -- starts. Other 2's checkboxes are made under the blank page; the game's cursor never goes there.
  local function hand_in(h)
    local id = h.args[1]
    h.skip, h.result = true, id
    take_keys(id, LIST_ROW .. current)
  end
  local function on_page() return open and not hidden and #pages > 0 end
  local function checkbox(id) return id > 200000 end
  hook("T_ConfigEtc2@moveDown", { before = function(h)
    local id = h.args[1]
    if on_page() and (id >= 100001 and id <= 100013 or checkbox(id)) then hand_in(h) end
  end })
  hook("T_ConfigEtc2@moveUp", { before = function(h)
    if on_page() and checkbox(h.args[1]) then h.skip, h.result = true, 100009 end
  end })
  for _, m in ipairs({ "moveLeft", "moveRight" }) do
    hook("T_ConfigEtc2@" .. m, { before = function(h)
      if on_page() and checkbox(h.args[1]) then hand_in(h) end
    end })
  end
  -- The page's first place for the game's cursor (T_ConfigEtc2::run starts there, and its arrows
  -- fall back to it) is the Mods tab, not a hidden checkbox.
  for _, m in ipairs({ "getFirstCheckBox", "getLastCheckBox" }) do
    hook("T_ConfigEtc2@" .. m, { before = function(h)
      if (mods or open) and #pages > 0 then h.skip, h.result = true, 100009 end
    end })
  end
  -- Other 2 greys out its own tab; on the Mods page it is the Mods tab that is current.
  hook("T_ButtonGroup@setButtonActive", {
    before = function(h)
      if building and h.args[1] == 100007 and h.args[2] == false then h.args[1] = 100009 end
    end,
  })
end

local function draw_page()
  local names = {}
  for i, p in ipairs(pages) do names[i] = p.title end
  local pick, changed = ui.list(names, current, { id = "rq.config.pages", x = LIST.x, y = LIST.y,
    w = LIST.w, h = LIST.h })
  if changed and pick and pick ~= current then
    local old = pages[current]
    if old and old.on_close then pcall(old.on_close) end
    current = pick
    local new = pages[current]
    if new and new.on_open then pcall(new.on_open) end
  end
  local p = pages[current]
  if not p then return end
  ui.label(p.title, { x = BODY.x, y = BODY.y, size = 22 })
  local box = { x = BODY.x, y = BODY.y + 40, w = BODY.w, h = BODY.h - 40 }
  local ok, err = pcall(ui.col, { x = box.x, y = box.y, w = box.w, gap = 12 }, function()
    p.draw(ui, box)
  end)
  if not ok then
    if p.err ~= err then
      p.err = err
      rq.log("config page " .. p.id .. ": " .. tostring(err))
    end
    ui.label(tostring(err), { x = box.x, y = box.y + box.h - 60, w = box.w, size = 14, color = { 255, 140, 120 } })
  end
end

-- Up past the page's top widget gives the cursor back to the tab row, on the Mods tab.
local function hand_back(dir)
  if dir == "up" then give_keys(100009) end
end

-- ---- Other 2's settings, shown as the 3D tab shows its own (2.68.0) ----
-- The 3D tab (T_Config3D) shows its settings in three boxes painted in its picture (CG 40004): the
-- settings at the left, the values of the one picked at the top right and its comment under them,
-- in the game's font 258 at size 20, a row every 20 pixels, red under the mouse and blue when
-- picked; a setting is picked by a click, the mouse over it only marks it. Other 2 shows the
-- engine's own settings the same way: the window's magnification filter
-- (2.65.2, FSR 1 since 2.68.0), the 3D at the window's size (2.67.0), Discord Rich Presence
-- (before 2.68.0 rows of checkboxes under the game's own two, Discord's a third checkbox the engine
-- wrote into the game's code), the gamepad (2.84.0) and the language (2.90.0). The boxes are copied from the 3D tab's picture into Other 2's (CG
-- 40007, other2_cg above); the rows are the kit's lists, so the keys and agents reach them.
-- filter, sharp, discord and gamepad (modloader_config.c) read and set each setting; a comment may be
-- a function, read as the setting is drawn. The engine's own, so
-- its hooks are placed when the game starts.
local SETTINGS = {
  {
    id = "magnification", text = "Magnification",
    comment = "How the game's 1024 by 768 picture is enlarged for a larger window, the full screen "
      .. "or a monitor scaled above 100%. Also in the title bar's menu.",
    get = function() return filter() end,
    set = function(v) filter(v) end,
    values = {
      { id = "standard", text = "Standard (bilinear)",
        about = "The game's own: smooth, a little soft. The Window tab's Standard." },
      { id = "bicubic", text = "Bicubic", about = "Sharper than Standard. The Window tab's Bicubic." },
      { id = "nearest", text = "Nearest (pixel)",
        about = "Square pixels, no smoothing. Even only at whole sizes: 2X, 3X." },
      { id = "lanczos", text = "Lanczos", about = "Sharp and smooth, with a light halo on hard edges." },
      { id = "xbrz", text = "xBRZ",
        about = "Rounds the stairs of edges, as for pixel art. Best when the window is larger." },
      { id = "fsr", text = "FSR 1 (AMD)",
        about = "AMD's FidelityFX Super Resolution 1: enlarges along the edges, then sharpens. "
          .. "Crisp lines and text." },
    },
  },
  {
    id = "sharp-3d", text = "Drawn at the Window's Size",
    comment = "What is drawn at the window's own pixels when it is larger than the game's 1024 by "
      .. "768 (a larger window, the full screen, a monitor scaled above 100%). The rest is enlarged "
      .. "by the Magnification. Also in the title bar's menu.",
    get = function() return sharp() end,
    set = function(v) sharp(v) end,
    values = {
      { id = "off", text = "Disabled",
        about = "The whole picture is drawn at 1024 by 768, then enlarged." },
      { id = "3d", text = "3D Only",
        about = "Fights and quest maps are drawn at the window's pixels: sharper models." },
      { id = "all", text = "Everything",
        about = "The text, the menus, the pictures and the 3D are drawn at the window's pixels: "
          .. "letters from the game's font at twice its size, each picture enlarged on its own." },
    },
  },
  {
    id = "discord", text = "Discord Rich Presence",
    comment = "Shows on your Discord profile that you are playing Rance Quest: getting ready, or "
      .. "exploring a quest and for how long. Needs the Discord app open on this PC.",
    get = function() return discord() and "on" or "off" end,
    set = function(v) discord(v == "on") end,
    values = {
      { id = "off", text = "Disabled", about = "Nothing is shown on Discord." },
      { id = "on", text = "Enabled", about = "Shown while the game runs." },
    },
  },
  {
    id = "gamepad", text = "Gamepad",
    comment = function()
      local i = rq.pad.info()
      return "Plays the game with a gamepad: A is OK, B cancels, X hides the message window, Y "
        .. "skips, LB and RB page the backlog and lists, Back opens the back scene, Start opens "
        .. "Config, the triggers turn the wheel. "
        .. (i.connected and ("Connected: " .. i.name .. ".") or "No gamepad connected.")
    end,
    get = function() return gamepad() and "on" or "off" end,
    set = function(v) gamepad(v == "on") end,
    values = {
      { id = "off", text = "Disabled", about = "The game reads no gamepad." },
      { id = "on", text = "Enabled",
        about = "The first gamepad connected plays, beside the keys and the mouse." },
    },
  },
  {
    -- 2.90.0: English and each language a mod's pack gives (rq.lang), by its own name.
    id = "language", text = "Language",
    comment = "The language of the game's text: its scenes, menus, items, skills and quests. "
      .. "Words drawn into pictures stay in English. More languages come as mods, in RQ "
      .. "Manager's list.",
    get = function() return rq.lang.current() end,
    set = function(v) rq.lang.set(v) end,
    values = {},
    fill = function(s)
      if s.filled then return end
      s.filled = true
      local ok, rows = pcall(rq.lang.list)
      if not ok then rows = { { code = "en", name = "English" } } end
      for i, row in ipairs(rows) do
        local about = row.code == "en" and "The game's own text."
          or row.credits or ("From the mod " .. tostring(row.mod) .. ".")
        s.values[i] = { id = row.code, text = row.name, about = about }
      end
    end,
  },
}
-- The rows inside the boxes (other2_cg's): the settings box narrowed to 300..569, the values box
-- and the comment box as the 3D tab's. The rows start 4 pixels inside a box, the text 2 more.
local SET_LIST = { id = "setting", x = 301, y = 111, w = 268, h = 446 }
local VALUE_LIST = { x = 580, y = 111, w = 298, h = 156 }
local COMMENT = { x = 585, y = 296, w = 388, line = 20, lines = 13 }
-- The 3D tab's texts (T_Config3D's fonts): white with a dark outline, blue with a white outline
-- when picked, red with a grey one under the mouse; the comment white with none.
local ROW_STYLE = { font = "game", face = 258, size = 20, spacing = 2, outline = { 64, 64, 96 } }
local ROW_PICKED = { r = 0, g = 0, b = 255, outline = { 255, 255, 255 } }
local ROW_HOVER = { r = 255, g = 0, b = 0, outline = { 128, 128, 128 } }
local COMMENT_STYLE = { font = "game", face = 258, size = 20 }

local mag_open = false   -- Other 2 shows as itself, not as the Mods page
local mag_hidden = false -- the game's dialog, or a checkbox's own action, is over it
local picked = 1         -- the setting whose values show (the 3D tab starts on its first too)
local keys_on            -- the setting row the cursor (the mouse's or the keys') was on at the last frame
local refocus            -- a value row for the keys' cursor at the next frame, once its list is drawn
local block_theme

local function mag_shown()
  return mag_open and not mag_hidden
end

-- The value of a setting in use, as its values' index; nil when it cannot be read.
local function value_index(s)
  local ok, v = pcall(s.get)
  if not ok then return nil end
  for i, x in ipairs(s.values) do
    if x.id == v then return i end
  end
end

-- The row of a list under the keys' cursor, as "<list id>.<row>".
local function focused_row(list_id)
  local f = ui.focused()
  if type(f) ~= "string" then return nil end
  local n = f:match("^" .. list_id:gsub("%-", "%%-") .. "%.(%d+)$")
  return n and tonumber(n)
end

-- The value row under the mouse, else under the keys' cursor.
local function hovered_value(s, n)
  local mx, my = rq.input.mouse()
  local x, y = VALUE_LIST.x + 3, VALUE_LIST.y + 3
  if mx and mx >= x and mx < VALUE_LIST.x + VALUE_LIST.w - 3 and my >= y then
    local i = (my - y) // 20 + 1
    if i >= 1 and i <= n then return i end
  end
  return focused_row(s.id)
end

-- Text cut into lines between words, as wide as the comment box.
local function wrap(text, out)
  local line = ""
  for word in text:gmatch("%S+") do
    local try = line == "" and word or (line .. " " .. word)
    if line ~= "" and rq.hud.text_width(try, COMMENT_STYLE) > COMMENT.w then
      out[#out + 1] = line
      line = word
    else
      line = try
    end
  end
  if line ~= "" then out[#out + 1] = line end
end

local function draw_block()
  for _, s in ipairs(SETTINGS) do
    if s.fill then s.fill(s) end
  end
  local names = {}
  for i, s in ipairs(SETTINGS) do names[i] = { text = s.text, id = s.id } end
  -- As the 3D tab: the mouse over a setting marks it (red), a click picks it (blue) and shows its
  -- values. The keys' cursor on a setting marks it too; Enter picks it, and Right picks it and goes
  -- into its values, on the value in use. Right from a setting not picked lands in the values shown
  -- (those of the picked one, the nearest box), so that setting is picked here and the cursor put on
  -- its own values at the next frame, once they are drawn.
  if refocus then
    ui.focus(refocus)
    refocus = nil
  end
  local k = focused_row(SET_LIST.id)
  if not k and keys_on and keys_on ~= picked and SETTINGS[keys_on] and focused_row(SETTINGS[picked].id) then
    local mx, my = rq.input.mouse()
    local over = mx and mx >= VALUE_LIST.x and mx < VALUE_LIST.x + VALUE_LIST.w
      and my >= VALUE_LIST.y and my < VALUE_LIST.y + VALUE_LIST.h
    if not over then
      picked = keys_on
      refocus = SETTINGS[picked].id .. "." .. (value_index(SETTINGS[picked]) or 1)
    end
  end
  keys_on = k
  local p, changed = ui.list(names, picked, { id = SET_LIST.id, x = SET_LIST.x, y = SET_LIST.y,
    w = SET_LIST.w, h = SET_LIST.h, row_h = 20, block = false, bar = false, inset = 2 })
  if changed and p then picked = p end
  local s = SETTINGS[picked]
  local cur = value_index(s)
  local texts = {}
  for i, v in ipairs(s.values) do texts[i] = { text = v.text, id = v.id } end
  local i, c = ui.list(texts, cur, { id = s.id, x = VALUE_LIST.x, y = VALUE_LIST.y, w = VALUE_LIST.w,
    h = VALUE_LIST.h, row_h = 20, block = false, bar = false, inset = 2 })
  if c and i and i ~= cur then
    local v = s.values[i]
    local ok, err = pcall(s.set, v.id)
    rq.log("config: " .. s.id .. " " .. (ok and v.id or tostring(err)))
    if ok then cur = i end
  end
  local lines = {}
  local comment = s.comment
  if type(comment) == "function" then
    local ok, text = pcall(comment)
    comment = ok and text or ""
  end
  wrap(comment, lines)
  local about = s.values[hovered_value(s, #s.values) or cur or 0]
  if about and about.about then
    lines[#lines + 1] = ""
    wrap(about.about, lines)
  end
  for n, line in ipairs(lines) do
    if n > COMMENT.lines then break end
    if line ~= "" then
      rq.hud.text(COMMENT.x, COMMENT.y + (n - 1) * COMMENT.line, line, COMMENT_STYLE)
    end
  end
end

local function draw_magnification()
  if not block_theme then
    block_theme = ui.copy_theme(ui.themes.config)
    block_theme.list_text = ROW_STYLE
    block_theme.list_current = ROW_PICKED
    block_theme.list_hover = ROW_HOVER
    -- The 3D tab's rows make no sound under the mouse.
    block_theme.sound = { click = ui.themes.config.sound and ui.themes.config.sound.click }
  end
  local was = ui.theme
  ui.use(block_theme)
  local drawn, err = pcall(draw_block)
  ui.use(was)
  if not drawn then error(err, 0) end
end

-- The game's checkbox that Up and Left from the boxes go back to: Other 2's last.
local function last_check()
  local ok, id = pcall(rq.ain.method, { "g_sConfig", "m_sConfigEtc2" }, "T_ConfigEtc2@getLastCheckBox")
  if ok and math.type(id) == "integer" and id > 210000 then return id end
  return 210002
end

-- Up from the top row and Left from the settings: the last checkbox. Down from the last row: Return
-- to game, as Down from the last checkbox went before.
local function mag_edge(dir)
  if dir == "up" or dir == "left" then
    give_keys(last_check())
  elseif dir == "down" then
    give_keys(100011)
  end
end

local function mag_install()
  rq.image.compose(OTHER2, other2_cg())
  hook("T_ConfigEtc2@create", { after = function()
    mag_open, mag_hidden = not mods, false
    if mag_open then picked, keys_on, refocus = 1, nil, nil end
  end })
  hook("T_ConfigEtc2@delete", { before = function()
    mag_open = false
  end })
  -- Returning to the title or quitting asks first, and going to the title leaves Config without
  -- Other 2's delete or this after: the rows stay hidden there until Other 2 is made again. A
  -- checkbox's action can ask too (Connect to network).
  hook("コンフィグ共通_処理", {
    before = function(h)
      local id = h.args[1]
      if mag_open and (id == 100012 or id == 100013) then mag_hidden = true end
    end,
    after = function() mag_hidden = false end,
  })
  hook("T_ConfigEtc2@execCheckBox", {
    before = function() if mag_open then mag_hidden = true end end,
    after = function() mag_hidden = false end,
  })
  -- Down from the last checkbox (the game goes on to Return to game) gives the kit's cursor the
  -- setting picked.
  hook("T_ConfigEtc2@getNextCheckBox", { after = function(h)
    if mag_shown() and h.result == 100011 then
      local id = h.args[1]
      h.result = id
      take_keys(id, SET_LIST.id .. "." .. picked)
    end
  end })
  -- Up from the buttons at the bottom (the game goes to the last checkbox) gives it too.
  hook("T_ConfigEtc2@moveUp", { before = function(h)
    local id = h.args[1]
    if mag_shown() and id >= 100011 and id <= 100013 then
      h.skip, h.result = true, id
      take_keys(id, SET_LIST.id .. "." .. picked)
    end
  end })
  -- The Window tab ticks Standard for every filter but Bicubic, and keeps the ticked one from being
  -- clicked (T_ConfigWindow::setValue). With one of the engine's other filters neither is ticked,
  -- and both can be clicked.
  hook("T_ConfigWindow@setValue", { after = function()
    local ok, cur = pcall(filter)
    if not ok or cur == "standard" or cur == "bicubic" then return end
    for i = 4, 5 do
      pcall(rq.ain.method, { "g_sConfig", "m_sConfigWindow", "m_aspCheck", i }, "T_Sprite@setShow", 0)
      pcall(rq.ain.method, { "g_sConfig", "m_sConfigWindow", "m_sButton" }, "T_ButtonGroup@setButtonActive",
        210001 + i, true)
    end
  end })
end

do
  local ok, err = pcall(mag_install)
  if not ok then rq.log("config: no settings on Other 2: " .. tostring(err)) end
end

-- ---- The sound tab's Voices row (2.82.0) ----
-- Rance Quest voices nothing: its sound tab (T_ConfigSound) has five sliders, for the mixer groups
-- 0, 1, 2, 4 and 5 (Master, BGM, Sound Effects, Jingles, Beep Voices), and none for Voice (3), which
-- its ini sets at 100. A mod's voiced lines play there (rq.SceneTextOpts.voice), so the tab gets a
-- sixth row of the game's own under Beep Voices: its arrays grown by a slider (index 5) and a box
-- (index 6, after "Mute when the window is inactive", index 5, made a row lower), and the tab's own
-- functions told of them by hooks: the ids (slider 230006, Default 210006, Mute 220007), the group,
-- the values, the box's click and the arrow keys' order (down the sliders, the Defaults and the
-- boxes to Voices, then the inactive box; across the row as on the others). Its picture: sound_cg.
local SND = { "g_sConfig", "m_sConfigSound" }
local V_SLIDER, V_DEFAULT, V_CHECK = 230006, 210006, 220007

local function snd(name, ...)
  return rq.ain.method(SND, "T_ConfigSound@" .. name, ...)
end

local made = false -- the Voices row exists on the tab shown

local function voices_install()
  rq.image.compose(SOUND, sound_cg())
  local function grow()
    rq.ain.set_global_len("g_sConfig", "m_sConfigSound", "m_asSlider", 6)
    rq.ain.set_global_len("g_sConfig", "m_sConfigSound", "m_aspCheck", 7)
  end
  hook("T_ConfigSound@create", { before = function()
    made = false
    local ok, err = pcall(grow)
    if not ok then rq.log("config: no Voices row: " .. tostring(err)) end
  end })
  -- The inactive box a row lower; after it (the tab's last box), the Voices row, before the tab's
  -- buttons are shown and its keys made.
  hook("T_ConfigSound@createCheckBox", {
    before = function(h) if h.args[1] == 5 then h.args[3] = 415 end end,
    after = function(h)
      if h.args[1] ~= 5 then return end
      made = true -- the ids it asks for while it makes the row
      local ok, err = pcall(function()
        snd("createSlider", 5, 320, 365, 15001)
        snd("createCheckBox", 6, 640, 355, 40046)
      end)
      if not ok then
        made = false
        rq.log("config: no Voices row: " .. tostring(err))
      end
    end,
  })
  local function after_map(fn, map)
    hook("T_ConfigSound@" .. fn, { after = function(h)
      local v = made and map[h.args[1]]
      if v then h.result = v end
    end })
  end
  after_map("getSliderID", { [5] = V_SLIDER })
  after_map("getSliderIndex", { [V_SLIDER] = 5 })
  after_map("getDefaultID", { [5] = V_DEFAULT })
  after_map("getDefaultIndex", { [V_DEFAULT] = 5 })
  after_map("getCheckID", { [6] = V_CHECK })
  after_map("getCheckIndex", { [V_CHECK] = 6 })
  after_map("getGroupNumber", { [5] = 3 })
  after_map("getNextSlider", { [230005] = V_SLIDER })
  after_map("getNextDefault", { [210005] = V_DEFAULT })
  after_map("getNextCheckBox", { [220005] = V_CHECK, [V_CHECK] = 220006 })
  after_map("getPrevCheckBox", { [V_CHECK] = 220005 })
  hook("T_ConfigSound@getLastSlider", { after = function(h) if made then h.result = V_SLIDER end end })
  hook("T_ConfigSound@getLastDefault", { after = function(h) if made then h.result = V_DEFAULT end end })
  local function before_map(fn, map)
    hook("T_ConfigSound@" .. fn, { before = function(h)
      local v = made and map[h.args[1]]
      if v then h.skip, h.result = true, v end
    end })
  end
  before_map("moveLeft", { [V_SLIDER] = V_CHECK, [V_CHECK] = V_DEFAULT })
  before_map("moveRight", { [V_DEFAULT] = V_CHECK, [V_CHECK] = V_SLIDER })
  hook("T_ConfigSound@setValue", { after = function()
    if not made then return end
    pcall(function()
      snd("setSliderValue", 5, snd("getVolume", 5))
      rq.ain.method({ "g_sConfig", "m_sConfigSound", "m_aspCheck", 6 }, "T_Sprite@setShow",
        snd("getMute", 5) and 1 or 0)
    end)
  end })
  hook("T_ConfigSound@execCheckBox", { before = function(h)
    if h.args[1] ~= 6 or not made then return end
    h.skip, h.result = true, false
    pcall(function()
      snd("setMute", 5, not snd("getMute", 5))
      snd("setValue")
    end)
  end })
end

do
  local ok, err = pcall(voices_install)
  if not ok then rq.log("config: no Voices row: " .. tostring(err)) end
end

-- A first run's 3D settings (2.66.2). With no 3D level saved (３Ｄ設定レベル, 1 to 5) and no
-- 3DSetting.asd, the game saves its level 3: no anti-aliasing, bilinear filtering. RQ MOD saves
-- its highest level, 4 (4X anti-aliasing, high shadows), with 16X anisotropic filtering in place of
-- the level's 4X, as the 3D tab's own custom level (5). A level or a file the player has is never
-- changed; the 3D tab changes any of it.
local first_3d = false

local function first_3d_install()
  hook("３Ｄ設定_レベル保存", {
    before = function(h)
      if h.args[1] ~= 3 then return end
      local ok, level = pcall(rq.ain.call, "３Ｄ設定レベル")
      if ok and math.type(level) == "integer" and level >= 1 and level <= 5 then return end
      first_3d = true
      h.args[1] = 4
    end,
    after = function(h)
      if not first_3d then return end
      first_3d = false
      pcall(rq.ain.call, "３Ｄ設定レベル設定", 5)
      h.result = 5
      rq.log("config: a first run's 3D settings: the highest level with 16x anisotropic filtering")
    end,
  })
  hook("CReignSetting@SetTextureFilterMode", {
    before = function(h)
      if first_3d and h.args[1] == 2 then h.args[1] = 4 end
    end,
  })
end

do
  local ok, err = pcall(first_3d_install)
  if not ok then rq.log("config: no first-run 3D settings: " .. tostring(err)) end
end

rq.on_frame(function()
  if open and not hidden and #pages > 0 then
    draw_page()
    -- The kit has the cursor while one of its widgets is under it: given by Down, or by the mouse.
    if ui.focused() ~= nil then kit_keys = true elseif kit_keys and not let_go then kit_keys = false end
    if kit_keys then ui.keys({ edge = hand_back }) end
  elseif mag_shown() then
    draw_magnification()
    if ui.focused() ~= nil then kit_keys = true elseif kit_keys and not let_go then kit_keys = false end
    if kit_keys then ui.keys({ edge = mag_edge }) end
  else
    kit_keys = false
  end
  if let_go then
    local down = false
    for _, k in ipairs(ARROWS) do if rq.input.key(rq.input.code(k)) then down = true end end
    if down then rq.hud.block_keys(ARROWS) else let_go = false end
  end
end)

---rq.config.page{ id, title, draw = function(ui, box) end, on_open, on_close }
function config.page(t)
  if type(t) ~= "table" or type(t.draw) ~= "function" then
    error("rq.config.page: needs a table with draw = function(ui, box)", 2)
  end
  local id = t.id or t.title
  if id == nil then error("rq.config.page: needs an id or a title", 2) end
  id = tostring(id)
  local p = by_id[id]
  if p and p.engine then error("rq.config.page: the id \"" .. id .. "\" is RQ MOD's own page", 2) end
  if not p then
    p = { id = id }
    by_id[id] = p
    pages[#pages + 1] = p
  end
  p.title = tostring(t.title or id)
  p.draw, p.on_open, p.on_close, p.err = t.draw, t.on_open, t.on_close, nil
  if not installed then install() end
  return id
end

-- RQ MOD's own pages (2.85.0): before every mod's, in the order given, so the first shows when the
-- Mods tab opens.
local engine_pages = 0
function priv.config_engine_page(t)
  local p = { id = t.id, title = t.title, draw = t.draw, on_open = t.on_open, on_close = t.on_close,
    engine = true }
  engine_pages = engine_pages + 1
  table.insert(pages, engine_pages, p)
  by_id[p.id] = p
  if not installed then install() end
end

---The Mods page is on screen.
function config.is_open()
  return open and not hidden
end

---The page shown, and the list of page ids.
function config.pages()
  local ids = {}
  for i, p in ipairs(pages) do ids[i] = p.id end
  return pages[current] and pages[current].id, ids
end

---Show this page next time (or now, when the Mods page is open).
function config.show(id)
  for i, p in ipairs(pages) do
    if p.id == id then
      if i ~= current and open then
        local old = pages[current]
        if old.on_close then pcall(old.on_close) end
        if p.on_open then pcall(p.on_open) end
      end
      current = i
      return true
    end
  end
  return false
end

-- ---- rq.config.settings (2.35.0): a page built from a list of rows ----
-- The values live in the mod's own store (rq.store.global, rq.store or rq.savedata), under each
-- row's key, so a mod that drew its page by hand keeps its players' settings when it switches.
-- The page is drawn here, where no mod is on the stack, so every store call goes through as_mod.

local KINDS = { checkbox = true, stepper = true, slider = true, choice = true, input = true,
  label = true, space = true }
local STORES = {
  global = function() return rq.store.global end,
  profile = function() return rq.store end,
  save = function() return rq.savedata end,
}
local NOTE = { dim = true, size = 15 }

local function fail(what, level)
  error("rq.config.settings: " .. what, (level or 1) + 1)
end

local function whole(v)
  if math.type(v) == "integer" then return v end
  if math.type(v) == "float" and v == math.floor(v) and v >= -2^53 and v <= 2^53 then return math.tointeger(v) end
end

-- The stored value made right for the row, or nil when it is not one the row can take.
local function fit(row, v)
  local k = row.kind
  if k == "checkbox" then
    if type(v) == "boolean" then return v end
  elseif k == "stepper" then
    v = whole(v)
    if v and v >= row.min and v <= row.max then return v end
  elseif k == "slider" then
    if type(v) == "number" and v == v and v >= row.min and v <= row.max then return v end
  elseif k == "choice" then
    for i = 1, #row.options do
      if row.values then
        if row.values[i] == v then return v end
      elseif whole(v) == i then
        return i
      end
    end
  elseif k == "input" then
    if type(v) == "string" and #v <= row.max and not v:find("\0", 1, true) then return v end
  end
end

local function describe(row)
  local k = row.kind
  if k == "checkbox" then return "true or false" end
  if k == "stepper" then return "a whole number from " .. row.min .. " to " .. row.max end
  if k == "slider" then return "a number from " .. row.min .. " to " .. row.max end
  if k == "choice" then
    if row.values then return "one of the row's values" end
    return "a whole number from 1 to " .. #row.options
  end
  return "a text of at most " .. row.max .. " bytes"
end

-- recommend = { min, max } and warn (2.44.0): the range a mod advises, inside min to max, and the
-- text the question shows when the player leaves it.
local function check_recommend(row, r, at)
  if r.warn ~= nil and type(r.warn) ~= "string" then fail(at .. ": warn is a text", 4) end
  if r.recommend == nil then
    if r.warn ~= nil then fail(at .. ": warn needs recommend", 4) end
    return
  end
  local rc = r.recommend
  local a, b = type(rc) == "table" and rc[1], type(rc) == "table" and rc[2]
  if type(a) ~= "number" or type(b) ~= "number" or b < a then
    fail(at .. ": recommend is { min, max }, two numbers, max not below min", 4)
  end
  if a < row.min or b > row.max then
    fail(at .. ": recommend lies inside the row's min and max", 4)
  end
  if row.kind == "stepper" and (not whole(a) or not whole(b)) then
    fail(at .. ": a stepper's recommend is two whole numbers", 4)
  end
  row.recommend, row.warn = { a, b }, r.warn
end

local function check_rows(rows)
  if type(rows) ~= "table" or #rows == 0 then fail("rows is a list of rows", 3) end
  local out, by_key = {}, {}
  for i, r in ipairs(rows) do
    local at = "row " .. i
    if type(r) ~= "table" then fail(at .. " is not a table", 3) end
    local kind = r.kind
    if not KINDS[kind] then
      fail(at .. ": kind is checkbox, stepper, slider, choice, input, label or space", 3)
    end
    local row = { kind = kind, label = r.label, tip = r.tip, note = r.note, disabled = r.disabled,
      w = r.w, id = r.id }
    if r.label ~= nil and type(r.label) ~= "string" then fail(at .. ": label is a string", 3) end
    if r.disabled ~= nil and type(r.disabled) ~= "boolean" and type(r.disabled) ~= "function" then
      fail(at .. ": disabled is true, false or a function", 3)
    end
    if r.note ~= nil and type(r.note) ~= "string" and type(r.note) ~= "table" then
      fail(at .. ": note is a text or a list of texts", 3)
    end
    if r.w ~= nil and math.type(r.w) ~= "integer" then fail(at .. ": w is a whole number of pixels", 3) end
    if kind == "label" then
      if type(r.text) ~= "string" then fail(at .. ": a label row needs text", 3) end
      row.text, row.dim, row.size, row.color = r.text, r.dim, r.size, r.color
    elseif kind == "space" then
      row.h = r.h or 8
      if math.type(row.h) ~= "integer" then fail(at .. ": h is a whole number of pixels", 3) end
    else
      if type(r.key) ~= "string" or r.key == "" then fail(at .. ": a " .. kind .. " row needs a key", 3) end
      if by_key[r.key] then fail(at .. ": the key " .. r.key .. " is used twice", 3) end
      row.key = r.key
      if kind == "stepper" then
        row.min, row.max = whole(r.min or 0), whole(r.max or 999999)
        row.step, row.big = r.step, r.big
        if not row.min or not row.max or row.max < row.min then
          fail(at .. ": min and max are whole numbers, max not below min", 3)
        end
        row.default = r.default == nil and row.min or r.default
        check_recommend(row, r, at)
      elseif kind == "slider" then
        row.min, row.max, row.step = r.min or 0, r.max or 1, r.step
        row.low, row.high = r.low, r.high
        if type(row.min) ~= "number" or type(row.max) ~= "number" or row.max < row.min then
          fail(at .. ": min and max are numbers, max not below min", 3)
        end
        if row.step ~= nil and (type(row.step) ~= "number" or row.step <= 0) then
          fail(at .. ": step is a number above 0", 3)
        end
        row.default = r.default == nil and row.min or r.default
        -- The value beside the track (2.44.0), as `format` writes it; value = false hides it.
        if r.format ~= nil and (type(r.format) ~= "string" or not pcall(string.format, r.format, 1.5)) then
          fail(at .. ": format is a string.format pattern for one number, such as \"%.1f\"", 3)
        end
        if r.value ~= nil and type(r.value) ~= "boolean" then fail(at .. ": value is true or false", 3) end
        row.format, row.show_value = r.format or "%g", r.value ~= false
        check_recommend(row, r, at)
      elseif kind == "choice" then
        if type(r.options) ~= "table" or #r.options == 0 then fail(at .. ": options is a list of texts", 3) end
        for j, o in ipairs(r.options) do
          if type(o) ~= "string" then fail(at .. ": option " .. j .. " is not a text", 3) end
        end
        if r.values ~= nil and (type(r.values) ~= "table" or #r.values ~= #r.options) then
          fail(at .. ": values has one value for each option", 3)
        end
        row.options, row.values, row.dir, row.gap, row.tips = r.options, r.values, r.dir or "row", r.gap, r.tips
        row.default = r.default
        if row.default == nil then row.default = row.values and row.values[1] or 1 end
      elseif kind == "input" then
        row.max = r.max or 40
        if math.type(row.max) ~= "integer" or row.max < 1 or row.max > 255 then
          fail(at .. ": max is a whole number from 1 to 255", 3)
        end
        row.placeholder = r.placeholder
        row.default = r.default == nil and "" or r.default
      else
        -- Not `r.default == nil and false or r.default`: with false in the middle that gives nil.
        row.default = r.default
        if row.default == nil then row.default = false end
      end
      local d = fit(row, row.default)
      if d == nil then fail(at .. ": the default of " .. row.key .. " is not " .. describe(row), 3) end
      row.default = d
      by_key[row.key] = row
    end
    out[i] = row
  end
  return out, by_key
end

local function mod_name(id)
  local ok, list = pcall(rq.saves.current_mods)
  if ok and type(list) == "table" then
    for _, m in ipairs(list) do
      if m.id == id and type(m.name) == "string" and m.name ~= "" then return m.name end
    end
  end
  return id
end

local function row_disabled(row, blocked)
  if blocked then return true end
  local d = row.disabled
  if type(d) == "function" then
    local ok, r = pcall(d)
    return ok and r and true or false
  end
  return d and true or false
end

local function notes(row)
  local n = row.note
  if type(n) == "string" then
    ui.label(n, NOTE)
  elseif type(n) == "table" then
    for _, line in ipairs(n) do ui.label(tostring(line), NOTE) end
  end
end

---rq.config.settings{ id, title, keep, rows, reset, label_w, draw, on_open, on_close }: a page
---from a list of rows, and an object with get, set, on_change and reset. 2.35.0. A slider shows its
---value (format), and a slider or stepper may have recommend and warn (2.44.0).
function config.settings(t)
  if type(t) ~= "table" then fail("expected a table with rows", 2) end
  local mod = rq.mod and rq.mod.id and rq.mod.id()
  if not mod then fail("call it from a mod's code", 2) end
  local keep = t.keep or "global"
  if not STORES[keep] then fail('keep is "global", "profile" or "save"', 2) end
  if t.draw ~= nil and type(t.draw) ~= "function" then fail("draw is a function(ui, box)", 2) end
  if t.title ~= nil and type(t.title) ~= "string" then fail("title is a string", 2) end
  if t.label_w ~= nil and math.type(t.label_w) ~= "integer" then fail("label_w is a whole number of pixels", 2) end
  local rows, by_key = check_rows(t.rows)
  local listeners = {}
  local label_w = t.label_w

  local function store_get(key)
    return as_mod(mod, function() return STORES[keep]().get(key) end)
  end
  local function store_set(key, v)
    as_mod(mod, function() STORES[keep]().set(key, v) end)
  end
  local function row_of(key, level)
    local row = type(key) == "string" and by_key[key]
    if not row then fail("no row has the key " .. tostring(key), level + 1) end
    return row
  end
  local function value(row)
    local v = fit(row, store_get(row.key))
    if v == nil then return row.default end
    return v
  end
  local function changed(key, new, old)
    for _, l in ipairs(listeners) do
      if l.fn then
        local ok, err = pcall(l.fn, key, new, old)
        if not ok then rq.log("config settings " .. mod .. ": on_change: " .. tostring(err)) end
      end
    end
  end
  local function write(row, v)
    local old = value(row)
    store_set(row.key, v)
    if old ~= v then changed(row.key, v, old) end
  end

  local s = {}
  function s.get(key)
    return value(row_of(key, 2))
  end
  function s.set(key, v)
    local row = row_of(key, 2)
    local ok = fit(row, v)
    if ok == nil then fail(key .. " is " .. describe(row), 2) end
    write(row, ok)
  end
  function s.on_change(fn)
    if type(fn) ~= "function" then fail("on_change takes a function", 2) end
    local l = { fn = fn }
    listeners[#listeners + 1] = l
    return function()
      l.fn = nil
      for i, x in ipairs(listeners) do
        if x == l then
          table.remove(listeners, i)
          break
        end
      end
    end
  end
  function s.reset()
    for _, row in ipairs(rows) do
      if row.key then
        local old = value(row)
        store_set(row.key, nil)
        if old ~= row.default then changed(row.key, row.default, old) end
      end
    end
  end

  -- A slider's value while its knob is held: drawn, and written at the release (2.44.0), so a drag
  -- writes the store once and the question comes once.
  local pending = {}
  local asking = false

  local function fmt_value(row, v)
    if row.kind == "slider" then return string.format(row.format, v) end
    return tostring(v)
  end

  -- The recommended range as the mod wrote it: 15 to 35, 17.5 to 40.
  local function range_text(row)
    return "Recommended: " .. string.format("%g", row.recommend[1]) .. " to " .. string.format("%g", row.recommend[2])
  end

  -- Whether the range fits on the row's line, after the control: the label column, the control
  -- (a stepper's two buttons, a slider's value) and the text, with the row's gaps.
  local function range_inline(row, box_w)
    local cw
    if row.kind == "slider" then
      cw = (row.w or 200) + (row.show_value and 82 or 0)
    else
      local maxlen = math.max(#tostring(row.max), #tostring(row.min))
      cw = 68 + (row.w or math.max(64, rq.hud.text_width(string.rep("8", maxlen), ui.theme.label) + 24))
    end
    local used = (row.label and (label_w or 0) + 12 or 0) + cw + 12
    local style = {}
    for k, x in pairs(ui.theme.label) do style[k] = x end
    style.size = NOTE.size
    return used + rq.hud.text_width(range_text(row), style) <= box_w
  end

  -- -1 under the recommended range, 1 over it, 0 inside (or no range).
  local function side(row, v)
    local rc = row.recommend
    if not rc then return 0 end
    if v < rc[1] then return -1 end
    if v > rc[2] then return 1 end
    return 0
  end

  -- The value to write when the player sets nv on the page: leaving the recommended range asks with
  -- the game's Yes / No, and No puts the value at the range's nearest end. Moving within the outside
  -- part does not ask again. A question that cannot show counts as No.
  local function settle(row, old, nv)
    local s = side(row, nv)
    if s == 0 or s == side(row, old) or asking then return nv end
    local rc = row.recommend
    local edge = s < 0 and rc[1] or rc[2]
    -- The buttons say the rest ("Keep 239", "Back to 150"): the text stays in the window's first box.
    local lines = { (row.label or row.key) .. ": " .. fmt_value(row, nv) .. ". " .. range_text(row) .. "." }
    if row.warn then lines[#lines + 1] = row.warn end
    asking = true
    local ok, yes = pcall(rq.ui.confirm, table.concat(lines, "\n"),
      { yes = "Keep " .. fmt_value(row, nv), no = "Back to " .. fmt_value(row, edge), cursor = "no" })
    asking = false
    if not ok then rq.log("config settings " .. mod .. ": the question: " .. tostring(yes)) end
    if ok and yes == true then return nv end
    return edge
  end

  local function draw_row(row, blocked, box_w)
    local kind = row.kind
    if kind == "label" then
      ui.label(row.text, { dim = row.dim, size = row.size, color = row.color })
      return
    elseif kind == "space" then
      ui.space(0, row.h)
      return
    end
    local dis = row_disabled(row, blocked)
    local id = row.id ~= nil and row.id or row.key
    local v = value(row)
    local inline = row.recommend and range_inline(row, box_w)
    if kind == "checkbox" then
      local nv, c = ui.checkbox(v, row.label, { id = id, disabled = dis, tip = row.tip, w = row.w })
      if c and not dis then write(row, nv) end
    else
      ui.row({ gap = 12, align = "center", h = 34 }, function()
        if row.label then ui.label(row.label, { w = label_w, dim = dis }) end
        local nv, c
        if kind == "stepper" then
          nv, c = ui.stepper(v, { id = id, min = row.min, max = row.max, step = row.step, big = row.big,
            w = row.w, disabled = dis, tip = row.tip })
        elseif kind == "slider" then
          local shown = pending[row.key]
          if shown == nil then shown = v end
          local held
          nv, c, held = ui.slider(shown, { id = id, min = row.min, max = row.max, step = row.step, low = row.low,
            high = row.high, label = row.label, w = row.w, disabled = dis, tip = row.tip, band = row.recommend })
          if held and not dis then
            pending[row.key] = nv
            c = false
          elseif pending[row.key] ~= nil then
            -- The release: the drag's last value is the change.
            nv, c = pending[row.key], pending[row.key] ~= v
            pending[row.key] = nil
          end
          if row.show_value then
            ui.label(fmt_value(row, nv), { w = 70, dim = dis })
          end
        elseif kind == "choice" then
          local index = v
          if row.values then
            for i, x in ipairs(row.values) do
              if x == v then index = i end
            end
          end
          local i
          i, c = ui.choice(row.options, index, { id = id, dir = row.dir, gap = row.gap, disabled = dis,
            tips = row.tips })
          if c and i then nv = row.values and row.values[i] or i end
        else
          nv, c = ui.input(v, { id = id, max = row.max, w = row.w, placeholder = row.placeholder,
            disabled = dis, tip = row.tip })
        end
        if row.recommend and inline then ui.label(range_text(row), NOTE) end
        if c and not dis then
          local ok = fit(row, nv)
          if ok ~= nil and row.recommend then ok = fit(row, settle(row, v, ok)) end
          if ok ~= nil then write(row, ok) end
        end
      end)
    end
    if row.recommend and not inline then ui.label(range_text(row) .. ".", NOTE) end
    notes(row)
  end

  local page_id = t.id ~= nil and tostring(t.id) or mod
  config.page({
    id = page_id,
    title = t.title or mod_name(mod),
    on_open = t.on_open,
    on_close = t.on_close,
    draw = function(_, box)
      if not label_w then
        label_w = 0
        for _, row in ipairs(rows) do
          if row.label and row.kind ~= "checkbox" then
            label_w = math.max(label_w, rq.hud.text_width(row.label, ui.theme.label) + 16)
          end
        end
        label_w = math.min(math.max(label_w, 120), 420)
      end
      local blocked = keep == "save" and rq.world.current() == nil
      if blocked then ui.label("Load a save to change these.", { dim = true }) end
      for _, row in ipairs(rows) do draw_row(row, blocked, box.w) end
      if t.reset ~= false then
        ui.space(0, 4)
        if ui.button("Reset", { id = "reset", disabled = blocked,
            tip = "Puts every setting on this page back to its default." }) then
          s.reset()
        end
      end
      if t.draw then t.draw(ui, box) end
    end,
  })
  s.id = page_id
  return s
end

return config
