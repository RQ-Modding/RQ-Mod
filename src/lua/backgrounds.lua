-- Fight backgrounds of a mod's own: rq.battle.background (loader 2.76.0).
--
-- The game's table of fight backgrounds (g_sBattleBackInfo.m_asList: m_nNo, m_szName,
-- m_nPixelColorR, m_nPixelColorG, m_nPixelColorB, m_nAlpha, m_nDrawFilter, m_szComment) is filled
-- from Data\BattleBackground.acx when the game starts (T_BattleBackInfoManager@loadAcx: 41 rows,
-- numbers 1 to 102), is in no save, and is searched row by row, by number (戦闘背景_データ名) and by
-- folder (戦闘背景_番号). A fight's number is ◆戦闘背景番号, which a save keeps; the fight loads its
-- 3D background as Data\PolyData\BG\<the row's folder> (CBattleMode::SetMap), and the game fights on
-- bgA_00_douk for a number with no row (戦闘背景_名前).
--
-- A glTF file of the mod's folder, read and checked at the call (priv.model_file_stage, as
-- rq.monster.model's file), becomes a row after the game's, its number from the id (20000 to
-- 29999, the id's FNV-1a), its folder "*g<number>\<stem>", which the model registry builds from the
-- file (priv.model_file_background). The fight's plugin is kept between fights on one folder
-- (３Ｄ戦闘_初期化 resumes it while g_szBattleBackName names that folder), so a background called
-- again empties that name: the next fight makes the plugin again and loads the new file.

local rq, priv = ...
local hook, g, set = rq.ain.hook, rq.ain.global, rq.ain.set_global
local battle = rq.battle

local BG_LO, BG_HI = 20000, 29999
local FIELDS = { id = true, file = true }

local function int(v)
  return math.type(v) == "integer"
end

local function gint(...)
  local ok, v = pcall(g, ...)
  if ok and int(v) then return v end
  return 0
end

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or "?"
end

local by_id, by_no = {}, {}
local game_rows   -- the game's rows in the table, before the mods' (nil: not counted)
local hooked = false

local function bg_number(id)
  local h = 2166136261
  for i = 1, #id do h = ((h ~ id:byte(i)) * 16777619) & 0xffffffff end
  return BG_LO + h % (BG_HI - BG_LO + 1)
end

-- Writes the mods' rows after the game's, all of them again (a background called again changes its
-- row). False when the game has not loaded its table yet (a background called from init.lua: the
-- hook on loadAcx writes them then).
local function write_rows()
  local ok, n = pcall(rq.ain.global_len, "g_sBattleBackInfo", "m_asList")
  if not ok or not int(n) or n == 0 then return false end
  if not game_rows or game_rows > n then game_rows = n end
  local list = {}
  for _, b in pairs(by_id) do list[#list + 1] = b end
  table.sort(list, function(a, b) return a.no < b.no end)
  local done, err = pcall(function()
    for i = 0, game_rows - 1 do
      local no = gint("g_sBattleBackInfo", "m_asList", i, "m_nNo")
      if by_no[no] then
        logf("rq.battle.background: the game's table of fight backgrounds has a row numbered %d, %s's number", no,
          by_no[no].id)
      end
    end
    rq.ain.set_global_len("g_sBattleBackInfo", "m_asList", game_rows + #list)
    for i, b in ipairs(list) do
      local at = game_rows + i - 1
      set("g_sBattleBackInfo", "m_asList", at, "m_nNo", b.no)
      set("g_sBattleBackInfo", "m_asList", at, "m_szName", b.name)
      for _, f in ipairs({ "m_nPixelColorR", "m_nPixelColorG", "m_nPixelColorB", "m_nAlpha", "m_nDrawFilter" }) do
        set("g_sBattleBackInfo", "m_asList", at, f, 0)
      end
      -- the label: an id the game's text cannot hold stays empty
      pcall(set, "g_sBattleBackInfo", "m_asList", at, "m_szComment", b.id)
    end
  end)
  if not done then logf("rq.battle.background: the table of fight backgrounds: %s", tostring(err)) end
  return done
end

local function hook_rows()
  if hooked then return end
  hooked = true
  hook("T_BattleBackInfoManager@loadAcx", { after = function()
    game_rows = nil
    write_rows()
  end })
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
  local mod = mod_id()
  local old = by_id[id]
  if old and old.mod ~= mod then error(string.format("%s: made by %s", who, old.mod), 2) end
  local no = bg_number(id)
  local other = by_no[no]
  if other and other.id ~= id then
    error(string.format('%s: the ids "%s" (%s) and "%s" share a number; rename one', who, other.id, other.mod, id), 2)
  end
  -- The file is read and checked now: a refused one changes nothing.
  local got, ferr = priv.model_file_stage(file, who)
  if not got then error(ferr, 2) end
  local name, info = priv.model_file_background(no, who, got.notes)
  if not name then
    priv.model_file_unstage()
    error(who .. ": the background cannot be made", 2)
  end
  local b = old or { id = id, no = no, mod = mod }
  local was = b.name
  b.file, b.name, b.info = file, name, info
  by_id[id], by_no[no] = b, b
  -- A fight's plugin kept on the old file is made again at the next fight on it.
  if was then
    local ok, last = pcall(g, "g_szBattleBackName")
    if ok and (last == was or last == name) then pcall(set, "g_szBattleBackName", "") end
  end
  hook_rows()
  local written = write_rows()
  logf("rq.battle.background: %s is fight background %d (%s)%s", id, no, name,
    written and "" or "; its row waits for the game's table")
  return no
end

-- The game's rows with the mods' among them: a mod's row has its id, mod, file and triangles.
local game_list = battle.backgrounds
function battle.backgrounds()
  local out = game_list()
  for _, r in ipairs(out) do
    local b = by_no[r.no]
    if b and r.name == b.name then
      r.id, r.mod, r.file, r.triangles = b.id, b.mod, b.file, b.info.triangles
    end
  end
  return out
end

-- A mod's background's number by its id, or nil: rq.battle.start's background (basics.lua) and a
-- quest map's (quests.lua).
priv.background_of = function(id)
  local b = by_id[id]
  return b and b.no or nil
end
