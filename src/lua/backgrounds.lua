-- Fight backgrounds of a mod's own: rq.battle.background (loader 2.76.0).
--
-- The game's table of fight backgrounds (g_sBattleBackInfo.m_asList: m_nNo, m_szName,
-- m_nPixelColorR, m_nPixelColorG, m_nPixelColorB, m_nAlpha, m_nDrawFilter, m_szComment) is filled
-- from Data\BattleBackground.acx when the game starts (T_BattleBackInfoManager@loadAcx: 41 rows,
-- numbers 1 to 102), is in no save, and is searched row by row, by number (戦闘背景_データ名) and by
-- folder (戦闘背景_番号). A fight's number is ◆戦闘背景番号, which a save keeps; the fight loads its
-- 3D background as Data\PolyData\BG\<the row's folder> (CBattleMode::SetMap), and the game fights on
-- bgA_00_douk for a number with no row (戦闘背景_名前). The row's colour is the layer the game lays
-- over the fight's 3D view (T_BattleBackground::setColor: normal with the alpha as its blend rate,
-- additive or multiply by m_nDrawFilter).
--
-- A glTF file of the mod's folder, read and checked at the call (priv.model_file_stage, as
-- rq.monster.model's file, then priv.model_file_background's checks as a background), becomes a row
-- after the game's, its number from the id (20000 to 29999, the id's FNV-1a), its folder
-- "*g<number>\<stem>", which the model registry builds from the file. The fight's plugin is kept
-- between fights on one folder (３Ｄ戦闘_初期化 resumes it while g_szBattleBackName names that
-- folder), so a background called again empties that name: the next fight makes the plugin again.
--
-- Its light: CBattleMode::Create runs CreateLight (CreateLightInfo: one directional light and the
-- global ambient, the same for every background) before SetMap, and RealtimeSettingUpdate runs it
-- again when Config's 3D settings change during a fight; a hook after CreateLightInfo gives the
-- light and the ambient of the background the fight loads (Create's argument, else the folder the
-- fight holds). The TapirEngine draws its 3D unlit whatever the light, so the same hook marks the
-- fight's plugin lit (priv.plugin_lit: the engine lights its lit meshes by that light and ambient)
-- for a background with a light or an ambient, and unmarks it after. Its fog: the game sets its
-- scattering's numbers after the background's load (SetDefaultLightScatteringParam) and never turns
-- the fog on; a hook after it, and after RealtimeSettingUpdate, turns on the background's linear
-- fog. These hooks are placed by the first background that sets a light, an ambient or a fog. `replace` points a game row at the mod's
-- background (its folder and colour), the game's own put back when no background replaces it.

local rq, priv = ...
local hook, g, set, method = rq.ain.hook, rq.ain.global, rq.ain.set_global, rq.ain.method
local battle = rq.battle

local BG_LO, BG_HI = 20000, 29999
local FIELDS = { id = true, file = true, light = true, ambient = true, fog = true, color = true, replace = true }
local MODES = { normal = 0, add = 1, multiply = 2 }
local COLOR_FIELDS = { "m_nPixelColorR", "m_nPixelColorG", "m_nPixelColorB", "m_nAlpha", "m_nDrawFilter" }
local PLUGIN = { "g_sBattleMode", "m_Plugin" }
local GIRLS_ROOM = 102   -- omr01a, the girls' room's background, not a fight's

local function int(v)
  return math.type(v) == "integer"
end

local function gint(...)
  local ok, v = pcall(g, ...)
  if ok and int(v) then return v end
  return 0
end

local function gstr(...)
  local ok, v = pcall(g, ...)
  if ok and type(v) == "string" then return v end
  return ""
end

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or "?"
end

local by_id, by_no, by_name = {}, {}, {}
local replaced = {}   -- a game number -> the background drawn in its place
local orig = {}       -- a game number -> its row as the game loaded it, while a background replaces it
local game_rows       -- the game's rows in the table, before the mods' (nil: not counted)
local hooked, light_hooked = false, false

local function bg_number(id)
  local h = 2166136261
  for i = 1, #id do h = ((h ~ id:byte(i)) * 16777619) & 0xffffffff end
  return BG_LO + h % (BG_HI - BG_LO + 1)
end

-- The row's colour fields for a background: its layer, or none.
local function color_row(c)
  if not c then return { 0, 0, 0, 0, 0 } end
  return { c[1], c[2], c[3], c.alpha or 255, MODES[c.mode or "multiply"] }
end

local function set_row(at, name, colors)
  set("g_sBattleBackInfo", "m_asList", at, "m_szName", name)
  for i, f in ipairs(COLOR_FIELDS) do set("g_sBattleBackInfo", "m_asList", at, f, colors[i]) end
end

-- Writes the mods' rows after the game's, all of them again (a background called again changes its
-- row), and the game's rows a background replaces (the game's own back on the others). False when
-- the game has not loaded its table yet (a background called from init.lua: the hook on loadAcx
-- writes them then), nil when a write failed (logged).
local function write_rows()
  local ok, n = pcall(rq.ain.global_len, "g_sBattleBackInfo", "m_asList")
  if not ok or not int(n) or n == 0 then return false end
  if not game_rows or game_rows > n then game_rows = n end
  local list = {}
  for _, b in pairs(by_id) do list[#list + 1] = b end
  table.sort(list, function(a, b) return a.no < b.no end)
  local done, err = pcall(function()
    local found = {}
    for i = 0, game_rows - 1 do
      local no = gint("g_sBattleBackInfo", "m_asList", i, "m_nNo")
      found[no] = true
      if by_no[no] then
        logf("rq.battle.background: the game's table of fight backgrounds has a row numbered %d, %s's number", no,
          by_no[no].id)
      end
      local b = replaced[no]
      if b then
        if not orig[no] then
          local r = { name = gstr("g_sBattleBackInfo", "m_asList", i, "m_szName"), colors = {} }
          for k, f in ipairs(COLOR_FIELDS) do r.colors[k] = gint("g_sBattleBackInfo", "m_asList", i, f) end
          orig[no] = r
        end
        set_row(i, b.name, color_row(b.color))
      elseif orig[no] then
        set_row(i, orig[no].name, orig[no].colors)
        orig[no] = nil
      end
    end
    for no, b in pairs(replaced) do
      if not found[no] then
        logf("rq.battle.background: %s: replace: the game has no fight background %d; nothing replaced", b.id, no)
      end
    end
    rq.ain.set_global_len("g_sBattleBackInfo", "m_asList", game_rows + #list)
    for i, b in ipairs(list) do
      local at = game_rows + i - 1
      set("g_sBattleBackInfo", "m_asList", at, "m_nNo", b.no)
      set_row(at, b.name, color_row(b.color))
      -- the label: an id the game's text cannot hold stays empty
      pcall(set, "g_sBattleBackInfo", "m_asList", at, "m_szComment", b.id)
    end
  end)
  if not done then
    logf("rq.battle.background: the table of fight backgrounds: %s", tostring(err))
    return nil
  end
  return true
end

local function hook_rows()
  if hooked then return end
  hooked = true
  hook("T_BattleBackInfoManager@loadAcx", { after = function()
    game_rows, orig = nil, {}
    write_rows()
  end })
end

-- ---- The light and the fog of a mod's background, at the fight's moments ----

local pending   -- the folder CBattleMode::Create is making the fight on, while it runs

local function fight_bg(name)
  return by_name[name or ""]
end

local function apply_light(b)
  local ok, err = pcall(function()
    if b.light then
      local d, c = b.light.dir, b.light.color
      local at = { "g_sBattleMode", "m_aDirLightInfo", 0 }
      if d then method(at, "SDirLight@SetVector", d[1] + 0.0, d[2] + 0.0, d[3] + 0.0) end
      if c then method(at, "SDirLight@SetDiffuse", c[1] + 0.0, c[2] + 0.0, c[3] + 0.0) end
    end
    if b.ambient then
      local a = b.ambient
      method(PLUGIN, "CReignPlugin@SetGlobalAmbient", a[1] + 0.0, a[2] + 0.0, a[3] + 0.0)
    end
  end)
  if not ok then logf("rq.battle.background %s: its light: %s", b.id, tostring(err)) end
end

local function apply_fog(b)
  if b.fog == nil then return end
  local ok, err = pcall(function()
    if b.fog == false then
      method(PLUGIN, "CReignPlugin@SetFogMode", 0)
      return
    end
    local f = b.fog
    method(PLUGIN, "CReignPlugin@SetFogType", 1)
    method(PLUGIN, "CReignPlugin@SetFogNear", f.near + 0.0)
    method(PLUGIN, "CReignPlugin@SetFogFar", f.far + 0.0)
    method(PLUGIN, "CReignPlugin@SetFogColor", f.color[1] + 0.0, f.color[2] + 0.0, f.color[3] + 0.0)
    method(PLUGIN, "CReignPlugin@SetFogMode", 1)
  end)
  if not ok then logf("rq.battle.background %s: its fog: %s", b.id, tostring(err)) end
end

-- The fight's plugin lit by its light while on; nothing asked of the engine while no plugin was lit.
local lit_on = false
local function set_lit(on, b)
  if not on and not lit_on then return end
  local ok, n = pcall(method, PLUGIN, "CReignPlugin@GetPlugin")
  if not ok or not int(n) then
    logf("rq.battle.background: the fight's plugin: %s", tostring(n))
    return
  end
  local option = priv.plugin_lit(n, on)
  lit_on = on
  if on and option <= 0 then
    logf("rq.battle.background %s: its light: the fight's plugin draws with its lighting off (%d)", b.id, option)
  end
end

local function hook_light()
  if light_hooked then return end
  light_hooked = true
  hook("CBattleMode@Create", {
    before = function(h) pending = h.args[1] end,
    after = function() pending = nil end,
  })
  hook("CBattleMode@CreateLightInfo", { after = function()
    local b = fight_bg(pending or gstr("g_sBattleMode", "m_MapName"))
    if b then apply_light(b) end
    set_lit(b ~= nil and (b.light ~= nil or b.ambient ~= nil), b)
  end })
  hook("CBattleMode@SetDefaultLightScatteringParam", { after = function()
    local b = fight_bg(gstr("g_sBattleMode", "m_MapName"))
    if b then apply_fog(b) end
  end })
  hook("CBattleMode@RealtimeSettingUpdate", { after = function()
    local b = fight_bg(gstr("g_sBattleMode", "m_MapName"))
    if b then apply_fog(b) end
  end })
end

-- ---- The call ----

local function number(v, lo, hi)
  return type(v) == "number" and v == v and v >= lo and v <= hi
end

local function triple(v, lo, hi)
  if type(v) ~= "table" or #v ~= 3 then return false end
  for k in pairs(v) do
    if not int(k) or k < 1 or k > 3 then return false end
  end
  for i = 1, 3 do
    if not number(v[i], lo, hi) then return false end
  end
  return true
end

-- The fields' checks: nil, or the error's text.
local function check_fields(def, who)
  local l = def.light
  if l ~= nil then
    if type(l) ~= "table" then return who .. ": light must be a table" end
    for k in pairs(l) do
      if k ~= "dir" and k ~= "color" then return who .. ": light: no field " .. tostring(k) end
    end
    if l.dir ~= nil then
      if not triple(l.dir, -100, 100) then
        return who .. ": light.dir must be three numbers from -100 to 100, { x, y, z }"
      end
      if l.dir[1] == 0 and l.dir[2] == 0 and l.dir[3] == 0 then
        return who .. ": light.dir must not be { 0, 0, 0 }: it is the way the light shines"
      end
    end
    if l.color ~= nil and not triple(l.color, 0, 4) then
      return who .. ": light.color must be three numbers from 0 to 4, { r, g, b }"
    end
  end
  if def.ambient ~= nil and not triple(def.ambient, 0, 4) then
    return who .. ": ambient must be three numbers from 0 to 4, { r, g, b }"
  end
  local f = def.fog
  if f ~= nil and f ~= false then
    if type(f) ~= "table" then return who .. ": fog must be a table or false" end
    for k in pairs(f) do
      if k ~= "near" and k ~= "far" and k ~= "color" then return who .. ": fog: no field " .. tostring(k) end
    end
    if not number(f.near, 0, 1000) then return who .. ": fog.near must be a number from 0 to 1000 (metres)" end
    if not number(f.far, 0, 1000) or f.far <= f.near then
      return who .. ": fog.far must be a number above fog.near, at most 1000 (metres)"
    end
    if not triple(f.color, 0, 1) then return who .. ": fog.color must be three numbers from 0 to 1, { r, g, b }" end
  end
  local c = def.color
  if c ~= nil then
    if type(c) ~= "table" then return who .. ": color must be a table" end
    for k in pairs(c) do
      if not (int(k) and k >= 1 and k <= 3) and k ~= "mode" and k ~= "alpha" then
        return who .. ": color: no field " .. tostring(k)
      end
    end
    for i = 1, 3 do
      if not int(c[i]) or c[i] < 0 or c[i] > 255 then
        return who .. ": color must be three whole numbers from 0 to 255, { r, g, b, mode = ... }"
      end
    end
    local mode = c.mode == nil and "multiply" or c.mode
    if MODES[mode] == nil then
      return who .. ': color.mode must be "multiply", "add" or "normal"'
    end
    if mode == "normal" then
      if not int(c.alpha) or c.alpha < 0 or c.alpha > 255 then
        return who .. ': color.alpha must be a whole number from 0 to 255 with mode "normal"'
      end
    elseif c.alpha ~= nil then
      return who .. ': color.alpha is for mode "normal" alone'
    end
  end
  local r = def.replace
  if r ~= nil then
    if not int(r) or r < 1 or r >= BG_LO then
      return who .. ": replace must be the number of one of the game's fight backgrounds (rq.battle.backgrounds)"
    end
    if r == GIRLS_ROOM then return who .. ": replace: 102 is the girls' room's background, not a fight's" end
    local ok, name = pcall(rq.ain.call, "戦闘背景_データ名", r)
    if game_rows and (not ok or type(name) ~= "string" or name == "") then
      return who .. ": replace: the game has no fight background " .. r
    end
  end
  return nil
end

function battle.background(def)
  if type(def) ~= "table" then error("rq.battle.background: expected a table", 2) end
  local id = def.id
  if type(id) ~= "string" or id == "" or #id > 64 then
    error("rq.battle.background: the id must be a text of 1 to 64 bytes", 2)
  end
  local who = "rq.battle.background: " .. id
  for k in pairs(def) do
    if not FIELDS[k] then error(who .. ": no field " .. tostring(k), 2) end
  end
  local file = def.file
  if type(file) ~= "string" or file == "" then error(who .. ": file must be a text", 2) end
  local bad = check_fields(def, who)
  if bad then error(bad, 2) end
  local mod = mod_id()
  local old = by_id[id]
  if old and old.mod ~= mod then error(string.format("%s: made by %s", who, old.mod), 2) end
  local no = bg_number(id)
  local other = by_no[no]
  if other and other.id ~= id then
    error(string.format('%s: the ids "%s" (%s) and "%s" share a number; rename one', who, other.id, other.mod, id), 2)
  end
  local taken = def.replace and replaced[def.replace]
  if taken and taken.id ~= id then
    error(string.format("%s: replace: game background %d is replaced by %s (%s) already", who, def.replace, taken.id,
      taken.mod), 2)
  end
  -- The file is read and checked now: a refused one changes nothing.
  local got, ferr = priv.model_file_stage(file, who)
  if not got then error(ferr, 2) end
  local name, info = priv.model_file_background(no, who, got.notes)
  if not name then
    priv.model_file_unstage()
    error(type(info) == "string" and info or who .. ": the background cannot be made", 2)
  end
  local b = old or { id = id, no = no, mod = mod }
  local was = b.name
  if b.replace and replaced[b.replace] == b then replaced[b.replace] = nil end
  if was then by_name[was] = nil end
  b.file, b.name, b.info = file, name, info
  b.light, b.ambient, b.fog, b.color, b.replace = def.light, def.ambient, def.fog, def.color, def.replace
  by_id[id], by_no[no], by_name[name] = b, b, b
  if b.replace then replaced[b.replace] = b end
  -- A fight's plugin kept on the old file, light or fog is made again at the next fight on it.
  local ok, last = pcall(g, "g_szBattleBackName")
  if ok and was and (last == was or last == name) then pcall(set, "g_szBattleBackName", "") end
  hook_rows()
  if b.light or b.ambient or b.fog ~= nil then hook_light() end
  local written = write_rows()
  logf("rq.battle.background: %s is fight background %d (%s)%s%s", id, no, name,
    b.replace and (", in the place of the game's " .. b.replace) or "",
    written and "" or written == false and "; its row waits for the game's table" or "; its row not written")
  return no
end

-- The game's rows with the mods' among them: a mod's row has its id, mod, file, triangles and the
-- game number it replaces; a game row a mod's background replaces names it.
local game_list = battle.backgrounds
function battle.backgrounds()
  local out = game_list()
  for _, r in ipairs(out) do
    local b = by_no[r.no]
    if b and r.name == b.name then
      r.id, r.mod, r.file, r.triangles, r.replace = b.id, b.mod, b.file, b.info.triangles, b.replace
    elseif replaced[r.no] then
      r.replaced_by = replaced[r.no].id
    end
  end
  return out
end

-- A mod's background's number by its id, or nil: rq.battle.start's background (basics.lua) and a
-- quest map's (quests.lua).
priv.background_of = function(id)
  local b = by_id[id]
  if b then return b.no end
  -- a game background's folder while a mod's background replaces it (its row names the mod's now)
  for no, r in pairs(orig) do
    if r.name == id then return no end
  end
  return nil
end

-- A fight on a number of a mod's range that no row has (its mod not loaded now, or its id renamed),
-- which the game fights on bgA_00_douk (戦闘背景_名前): a line in the log, once a number. One look
-- at each fight's start; placed at the loader's start, as such a number comes from a save.
local told = {}
hook("戦闘背景_名前", { after = function(h)
  local no = gint("◆戦闘背景番号")
  if no < BG_LO or no > BG_HI or by_no[no] or told[no] then return end
  told[no] = true
  logf("rq.battle.background: a fight on background %d, which no mod makes now (its mod is not loaded, or its id"
    .. " changed): fought on the game's %s", no, tostring(h.result))
end })
