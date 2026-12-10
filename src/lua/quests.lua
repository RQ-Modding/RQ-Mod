-- Quests and map objects (loader 2.39.0):
--   rq.quests.get, edit                  a quest's data as the quest list shows it; a mod's patch on it
--   rq.quests.run, set_run               the counters, bonuses and rules of the quest being played
--   rq.dungeon.objects, remove           the objects on the current map
--   rq.dungeon.place                     also the game's trap, placed enemy and escape device, and a
--                                        mod's own object ("custom")
--   rq.dungeon.on_object, looks          a mod's own object: its callback, the props it can look like
--   rq.dungeon.traps, set_traps, on_trap the trap kinds' weights, and a trap stepped on
-- Loader 2.41.0:
--   rq.quests.define, no                 a mod's own quest with no map: a number from 303 to 500 in
--                                        the save, its data, its script (run) and how it opens
--   the quest calls take a defined quest's id; get's text_id and main; the callbacks' ctx.id
-- Loader 2.42.0:
--   rq.quests.define's map              areas on the game's 4 by 4 grid, each a stock room of one
--                                        of its tilesets or one of its fixed maps, set up as its
--                                        quest scripts set theirs; get's map; set_run's progress
-- Loader 2.73.0:
--   rq.dungeon.look                      a look of a mod's own from a glTF file: a row of the
--                                        game's object table, its idle and its touch
-- Loader 2.74.0:
--   rq.dungeon.room, rooms               a room of a mod's own from a glTF file with a walk mesh: a
--                                        row of the game's map table, its start, exits and spots;
--                                        a quest map's area on it by its id; objects at a cell on
--                                        the walk mesh's floor
--   links, stairs, rq.dungeon.go         ways between a quest map's areas off the grid
--   rq.QuestMap.floors                   a quest map of several floors of 16 areas, the floors
--                                        the game does not hold kept beside the save
--
-- Built on public calls (rq.ain.call, global, set_global, global_len, set_global_len, method, hook
-- and stack), and the model registry's private calls for a look's file.
--   Ｑ[no]                    a quest: 名前, 説明文[1..5], 発生場所, 特殊な条件, 状態, 種類, 難易度,
--                             参加回数, クリア回数, 取得名声値, 参加条件Ａ/Ｂ/Ｃ[1..3], メイン, キット,
--                             チェック (a mod's quest's mark: "rq:" and its id)
--   Ｑ初期化(no)              the entry as new (the game's own reset of 1 to 301)
--   Ｑ状態(no, 1)             opens a locked quest, adding it to the victory screen's new quests
--   クエスト処理／基本(8, …)  kit 0's script at the quest's start: a mod's quest runs its run there
--   ワールド切り替え処理      the world transfer, which resets quests 1 to 301 only
--   Ｑ起動時登録              writes every quest's data (the start, after a load, a world transfer)
--   Ｑ特殊な条件の処理        the story's special conditions, each time the quest menu opens
--   ◆クエスト…               the run's counters; ◆クエストボーナス有無, ◆クエストボーナス and
--                             ◆クエストボーナス最大 [1 feats, 2 level-ups, 3 placed enemies]
--   Ｍ[◆ＢＭＡＰ].maptt, maptz, maptv, mapnn [xx][yy]   a cell's object: code, number, rank, flag;
--                             xx = x + 1, yy = 50 - z in rq.dungeon.grid's cells
--   ＭＤ固定                  writes a cell and places its prop; the game calls it again for every
--                             cell when the party enters an area it visited
--   イベント処理              a map event: the cell's number, the object removed
--   クエスト処理(9, no, 4)    the quest's handling of map event `no`
--   トラップ処理, トラップ確定, RAND(100)   a trap: the kind drawn, then the disarm roll
--   クエスト処理(7, area)     an area entered (ＱＭ登録): the quest's settings, ＭＡＰ読み込み (on the
--                             dispatcher: ＱＭ登録 runs inside the hook on 基本's moments 8 and 9)
--   ＭＡＰ読み込み            the area's room (drawn from the tileset's stock rooms by the exits, or
--                             the one kept in Ｑ[no].Ｍ固有番号記憶), its exits and counted objects
--   発生ＭＸ/ＭＹ/ＭＰ, 広域…  the room's spots (mapd), 1 free, 2 taken; ＭＤランダム takes them
--   クエスト処理／基本(9, …, fg)  the map's moments; 割り込み２(fg) the game's own answer
--   Ｔマップ割り込み          the map hands over to the quest's script (a fight, a touch, the menu)
--   g_sObjectInfo.m_asInfo    the object table: m_nNo, m_szName (the model under Data\PolyData\Etc),
--                             m_nEnterFlag, m_nState (0 still, 2 looping), m_nBegin, m_nEnd,
--                             m_nLoopBegin, m_nLoopEnd (frames of one motion named as the model)
--   g_sMapObject              the map's 3D objects by the map's cells (ＴＸ＞ＭＸ, ＴＹ＞ＭＹ):
--                             setMotionState (1 once), setMotionFrame
--   g_sMapBackup              the suspend save's copy of the map, which Resume makes again
--                             (T_MapBackup@restore): m_sObjectData.m_anNo[cell], each cell's prop
--   g_sMapInfo.m_asInfo       the map table: m_nNo, m_szName (the model under Data\PolyData\Map),
--                             m_nX, m_nY, m_nDir, m_szName2 (the debug map's label)
--   mapd                      a room's start, exits, wide spots and spots, which ＭＡＰ読み込み gives
--                             each of the game's rooms in code (one call with zeros, then its row)
--   ◆ＭＡＰ番号               the room ＭＡＰ読み込み loads, set before its mapd calls
local rq, priv = ...
local call, hook, g, set = rq.ain.call, rq.ain.hook, rq.ain.global, rq.ain.set_global
local quests, dungeon = rq.quests, rq.dungeon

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

local function yes(v)
  return v == true or v == 1
end

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or "?"
end

-- Characters, as the game counts them (字数制限 cuts by characters).
local function chars(s)
  return utf8.len(s)
end

local function quest_now()
  local ok, q = pcall(quests.current)
  return ok and int(q) and q > 0 and q or 0
end

-- A list of handlers with the mod that added each; add returns the remover.
local function handlers()
  local list = {}
  local function add(fn)
    local h = { fn = fn, mod = mod_id() }
    list[#list + 1] = h
    return function()
      for i, x in ipairs(list) do
        if x == h then table.remove(list, i) return end
      end
    end
  end
  return list, add
end

-- The mods' load order (rq.mod.list), for patches made by several mods.
local function load_rank()
  local rank = {}
  local ok, ids = pcall(rq.mod.list)
  if ok and type(ids) == "table" then
    for i, id in ipairs(ids) do rank[id] = i end
  end
  return rank
end

-- A mod's quest's map (2.42.0), in the section at the end of the file.
local map_view, norm_map, map_objects, map_moment

-- The function that called `name`, from the AIN stack (the hooked function may be on it).
local function caller_of(name)
  local ok, st = pcall(rq.ain.stack, 6)
  if not ok or type(st) ~= "table" then return nil end
  for _, n in ipairs(st) do
    if n ~= name then return n end
  end
  return nil
end

-- ======================================================================================
-- rq.quests.get and edit
-- ======================================================================================

local LINES, SLOTS = 5, 3
local KIND_NAME = { [0] = "quest", [2] = "fights", [3] = "menu" }
local COND = { party_max = 1, member = 2, own = 3, member_level = 4, item = 5, special = 6 }
local NAME_MAX, PLACE_MAX, SPECIAL_MAX = 40, 100, 50

local function quest_count()
  local ok, n = pcall(rq.ain.global_len, "Ｑ")
  return ok and int(n) and n or 0
end

local function has_quest(no)
  return int(no) and no >= 1 and no < quest_count() and gstr("Ｑ", no, "名前") ~= ""
end

-- The game's quests are in Ｑ once a game is started or loaded (empty at the title).
local function data_ready()
  local ok, list = pcall(quests)
  return ok and type(list) == "table" and #list > 0
end

-- ---- A mod's quests (2.41.0): numbers 303 to 500, each marked in Ｑ[n].チェック ----
-- The mark is "rq:<id>" for a quest in the list, "rq<state>:<id>" for one whose mod is gone (its
-- state kept there, the quest at state 0). The game never touches 302 to 500, nor チェック.

local FIRST_NO, LAST_NO = 303, 500
local defs, def_list = {}, {} -- id -> the definition; the ids in the order they were defined
local no_cache = {}           -- id -> its number in the loaded save

local function parse_mark(s)
  local st, id = s:match("^rq(%d?):(.+)$")
  if not id then return nil end
  return id, st ~= "" and tonumber(st) or nil
end

local function mod_no(no)
  return int(no) and no >= FIRST_NO and no <= LAST_NO and no < quest_count()
end

-- The id marked on a number (nil for the game's quests), and the state a hidden mark keeps.
local function id_at(no)
  if not mod_no(no) then return nil end
  return parse_mark(gstr("Ｑ", no, "チェック"))
end

local function scan()
  no_cache = {}
  for n = FIRST_NO, math.min(LAST_NO, quest_count() - 1) do
    local id = id_at(n)
    if id and not no_cache[id] then no_cache[id] = n end
  end
end

-- An id's number in the loaded save, or nil. The marks are read at each registration of the
-- game's quests (a new game, a load, a world transfer), so a miss there is a miss.
local function no_of(id)
  local n = no_cache[id]
  if not n then return nil end
  if id_at(n) == id then return n end
  scan()
  return no_cache[id]
end

-- A number or a quest's id as its number; an error names the call.
local function resolve(v, name)
  if type(v) ~= "string" then return v end
  local n = no_of(v)
  if n then return n end
  if defs[v] then
    error(name .. ": quest " .. v .. " has no number: " ..
      (data_ready() and "no free number from 303 to 500 in this save" or "no save is loaded"), 3)
  end
  error(name .. ": no quest " .. v, 3)
end

-- The fields a patch writes, as the game holds them.
local function read_raw(no)
  local d = {
    name = gstr("Ｑ", no, "名前"),
    place = gstr("Ｑ", no, "発生場所"),
    special = gstr("Ｑ", no, "特殊な条件"),
    difficulty = gint("Ｑ", no, "難易度"),
    desc = {},
    conds = {},
  }
  for i = 1, LINES do d.desc[i] = gstr("Ｑ", no, "説明文", i) end
  for i = 1, SLOTS do
    d.conds[i] = { gint("Ｑ", no, "参加条件Ａ", i), gint("Ｑ", no, "参加条件Ｂ", i), gint("Ｑ", no, "参加条件Ｃ", i) }
  end
  return d
end

local COND_FIELD = { "参加条件Ａ", "参加条件Ｂ", "参加条件Ｃ" }

local function write_raw(no, d)
  local cur = read_raw(no)
  if cur.name ~= d.name then set("Ｑ", no, "名前", d.name) end
  if cur.place ~= d.place then set("Ｑ", no, "発生場所", d.place) end
  if cur.special ~= d.special then set("Ｑ", no, "特殊な条件", d.special) end
  if cur.difficulty ~= d.difficulty then set("Ｑ", no, "難易度", d.difficulty) end
  for i = 1, LINES do
    if cur.desc[i] ~= d.desc[i] then set("Ｑ", no, "説明文", i, d.desc[i]) end
  end
  for i = 1, SLOTS do
    for k = 1, 3 do
      if cur.conds[i][k] ~= d.conds[i][k] then set("Ｑ", no, COND_FIELD[k], i, d.conds[i][k]) end
    end
  end
end

local function copy_raw(d)
  local c = { name = d.name, place = d.place, special = d.special, difficulty = d.difficulty, desc = {}, conds = {} }
  for i = 1, LINES do c.desc[i] = d.desc[i] end
  for i = 1, SLOTS do c.conds[i] = { d.conds[i][1], d.conds[i][2], d.conds[i][3] } end
  return c
end

-- One condition slot as a table, with the quest list's text and whether it is met now.
local function cond_table(no, slot, a, b, c)
  local t
  if a == 1 then t = { kind = "party_max", count = b }
  elseif a == 2 then t = { kind = "member", chara = b }
  elseif a == 3 then t = { kind = "own", charas = { b, c } }
  elseif a == 4 then t = { kind = "member_level", chara = b, level = c }
  elseif a == 5 then t = { kind = "item", item = b }
  elseif a == 6 then t = { kind = "special" }
  else t = { kind = "other", code = a, b = b, c = c } end
  local ok, text = pcall(call, "クエスト_参加条件", no, slot)
  t.text = ok and type(text) == "string" and text or ""
  local okm, met = pcall(call, "クエスト_参加条件_有効", no, slot)
  t.met = okm and yes(met) or false
  return t
end

-- A patch's key: a game quest's number, or a mod's quest's id (its number differs between saves).
local patches = {} -- key -> { { mod, seq, patch }, ... }
local base = {}    -- number -> the game's own fields (read_raw), while a patch is on the quest
local seq = 0

local function key_of(no)
  local id = id_at(no)
  if id and defs[id] then return id end
  return no
end

local function key_no(key)
  if type(key) == "string" then return no_of(key) end
  return key
end

local function world_add()
  local w = gint("◆ワールド")
  return w >= 2 and (w - 1) * 2 or 0
end

-- A mod's quest's fields as its definition gives them, the world's addition on the difficulty
-- as Ｑ初期セット adds it to the game's (+2 per world after the first, when not 0).
local function def_raw(id)
  local d = copy_raw(defs[id].raw)
  if d.difficulty ~= 0 then d.difficulty = d.difficulty + world_add() end
  return d
end

local function ordered(key)
  local list = patches[key]
  if not list or #list == 0 then return nil end
  local rank = load_rank()
  local out = {}
  for i, p in ipairs(list) do out[i] = p end
  table.sort(out, function(x, y)
    local a, b = rank[x.mod] or math.huge, rank[y.mod] or math.huge
    if a ~= b then return a < b end
    return x.seq < y.seq
  end)
  return out
end

function quests.get(no)
  no = resolve(no, "rq.quests.get")
  if not int(no) or no <= 0 then error("rq.quests.get: expected a quest number or id", 2) end
  if not has_quest(no) then error("rq.quests.get: no quest " .. no, 2) end
  local d = read_raw(no)
  local desc, last = {}, 0
  for i = 1, LINES do
    desc[i] = d.desc[i]
    if d.desc[i] ~= "" then last = i end
  end
  for i = LINES, last + 1, -1 do desc[i] = nil end
  local conds, special = {}, ""
  if d.conds[1][1] ~= 0 then -- the game's rule: an empty first slot means no conditions
    for i = 1, SLOTS do
      local c = d.conds[i]
      if c[1] ~= 0 then
        conds[#conds + 1] = cond_table(no, i, c[1], c[2], c[3])
        if c[1] == 6 then special = d.special end
      end
    end
  end
  local kind = gint("Ｑ", no, "種類")
  local edited = {}
  for _, p in ipairs(ordered(key_of(no)) or {}) do edited[#edited + 1] = p.mod end
  local text_id = id_at(no)
  local def = text_id and defs[text_id]
  return {
    no = no,
    id = no, -- deprecated since 2.70.0: no is the number, and id names a mod's quest elsewhere
    map = def and def.map and map_view(def.map) or nil,
    text_id = text_id,
    main = gint("Ｑ", no, "メイン") == 1,
    name = d.name,
    description = desc,
    place = d.place,
    place_id = priv.place_of and priv.place_of(priv.quest_given_place(no)) and priv.quest_given_place(no) or nil,
    special = special,
    state = gint("Ｑ", no, "状態"),
    kind = KIND_NAME[kind] or "other",
    difficulty = d.difficulty,
    fame = gint("Ｑ", no, "取得名声値"),
    tries = gint("Ｑ", no, "参加回数"),
    clears = gint("Ｑ", no, "クリア回数"),
    conditions = conds,
    can_take = yes(call("クエスト_有効", no)),
    edited = edited,
  }
end

-- A condition table of a patch as the game's three numbers, or nil and why not.
local function cond_raw(c, where)
  if type(c) ~= "table" then return nil, where .. " must be a table" end
  local k = COND[c.kind]
  if not k then
    return nil, where .. ".kind must be party_max, member, own, member_level, item or special"
  end
  local allowed = { kind = true, text = true, met = true }
  local function whole(v, low, high)
    return int(v) and v >= low and (not high or v <= high)
  end
  local out
  if k == 1 then
    if not whole(c.count, 1, 5) then return nil, where .. ".count must be 1 to 5" end
    allowed.count, out = true, { 1, c.count, 0 }
  elseif k == 2 then
    if not whole(c.chara, 1) then return nil, where .. ".chara must be a character number" end
    allowed.chara, out = true, { 2, c.chara, 0 }
  elseif k == 3 then
    local cs = c.charas
    if type(cs) ~= "table" or not whole(cs[1], 1) or not whole(cs[2], 1) or #cs ~= 2 then
      return nil, where .. ".charas must be two character numbers"
    end
    allowed.charas, out = true, { 3, cs[1], cs[2] }
  elseif k == 4 then
    if not whole(c.chara, 1) then return nil, where .. ".chara must be a character number" end
    if not whole(c.level, 1) then return nil, where .. ".level must be a whole number, 1 or more" end
    allowed.chara, allowed.level, out = true, true, { 4, c.chara, c.level }
  elseif k == 5 then
    if not whole(c.item, 1) then return nil, where .. ".item must be an item number" end
    allowed.item, out = true, { 5, c.item, 0 }
  else
    if c.text ~= nil then
      if type(c.text) ~= "string" or not chars(c.text) or chars(c.text) > SPECIAL_MAX then
        return nil, where .. ".text must be a text of up to " .. SPECIAL_MAX .. " characters"
      end
    end
    out = { 6, 0, 0 }
  end
  for f in pairs(c) do
    if not allowed[f] then return nil, where .. " has no field " .. tostring(f) end
  end
  return out
end

local PATCH = { name = true, description = true, place = true, difficulty = true, conditions = true, condition = true }

local function check_patch(patch)
  for k in pairs(patch) do
    if not PATCH[k] then return "no field " .. tostring(k) end
  end
  local function text(v, max)
    return type(v) == "string" and chars(v) ~= nil and chars(v) <= max
  end
  if patch.name ~= nil and (not text(patch.name, NAME_MAX) or patch.name == "") then
    return "name must be a text of 1 to " .. NAME_MAX .. " characters"
  end
  if patch.place ~= nil and not text(patch.place, PLACE_MAX) then
    return "place must be a text of up to " .. PLACE_MAX .. " characters"
  end
  if patch.difficulty ~= nil and (not int(patch.difficulty) or patch.difficulty < 0 or patch.difficulty > 999) then
    return "difficulty must be a whole number from 0 to 999"
  end
  if patch.description ~= nil then
    local d = patch.description
    if type(d) ~= "table" or #d > LINES then return "description must be a list of up to " .. LINES .. " lines" end
    for i, line in pairs(d) do
      if not int(i) or i < 1 or i > LINES or type(line) ~= "string" or not chars(line) then
        return "description must be a list of up to " .. LINES .. " lines"
      end
      if line:find("\n", 1, true) then return "description: one line per entry, no line breaks" end
    end
  end
  if patch.conditions ~= nil then
    local cs = patch.conditions
    if type(cs) ~= "table" or #cs > SLOTS then return "conditions must be a list of up to " .. SLOTS end
    for i, c in pairs(cs) do
      if not int(i) or i < 1 or i > #cs then return "conditions must be a list of up to " .. SLOTS end
      local _, why = cond_raw(c, "conditions[" .. i .. "]")
      if why then return why end
    end
  end
  if patch.condition ~= nil then
    local c = patch.condition
    if type(c) ~= "table" then return "condition must be a table { text = ..., ok = function }" end
    if not text(c.text, SPECIAL_MAX) or c.text == "" then
      return "condition.text must be a text of 1 to " .. SPECIAL_MAX .. " characters"
    end
    if type(c.ok) ~= "function" then return "condition.ok must be a function" end
    for f in pairs(c) do
      if f ~= "text" and f ~= "ok" then return "condition has no field " .. tostring(f) end
    end
    if patch.conditions and #patch.conditions >= SLOTS then
      return "condition: no free condition slot (conditions holds " .. SLOTS .. ")"
    end
  end
  return nil
end

local function copy_patch(p)
  local c = {}
  for k, v in pairs(p) do
    if k == "description" then
      c[k] = {}
      for i, line in ipairs(v) do c[k][i] = line end
    elseif k == "conditions" then
      c[k] = {}
      for i, x in ipairs(v) do c[k][i] = cond_raw(x, "") end
    elseif k == "condition" then
      c[k] = { text = v.text, ok = v.ok }
    else
      c[k] = v
    end
  end
  return c
end

-- A mod's own condition is met: ok() returned a true value. An error counts as met.
local function custom_met(no, cond, mod, what)
  local ok, r = pcall(cond.ok, no)
  if not ok then
    logf("%s (%s): quest %d: condition.ok: %s", what, mod, no, tostring(r))
    return true
  end
  return r ~= nil and r ~= false
end

-- The fields under the patches: the game's own for its quests, the definition's for a mod's.
local function base_of(key, no)
  if type(key) == "string" then return def_raw(key) end
  if not base[key] then base[key] = read_raw(no) end
  return base[key]
end

-- The fields with every patch on top, in load order; a mod's quest's own condition first.
local function compose(key, no)
  local d = copy_raw(base_of(key, no))
  local list = ordered(key) or {}
  local given = type(key) == "string" and d.place ~= "" and d.place or nil
  for _, p in ipairs(list) do
    local patch = p.patch
    if patch.name then d.name = patch.name end
    if patch.place then d.place, given = patch.place, patch.place end
    if patch.difficulty then d.difficulty = patch.difficulty end
    if patch.description then
      for i = 1, LINES do d.desc[i] = patch.description[i] or "" end
    end
    if patch.conditions then
      for i = 1, SLOTS do
        local c = patch.conditions[i]
        d.conds[i] = c and { c[1], c[2], c[3] } or { 0, 0, 0 }
      end
    end
  end
  -- A "special" condition's text: the last patch that gave one.
  for _, p in ipairs(list) do
    if p.patch.special_text then d.special = p.patch.special_text end
  end
  local texts = {}
  local def = type(key) == "string" and defs[key]
  if def and def.condition and not custom_met(no, def.condition, def.mod, "rq.quests.define") then
    texts[#texts + 1] = def.condition.text
  end
  for _, p in ipairs(list) do
    local c = p.patch.condition
    if c and not custom_met(no, c, p.mod, "rq.quests.edit") then texts[#texts + 1] = c.text end
  end
  if #texts > 0 then
    local active, six = d.conds[1][1] ~= 0, nil
    if active then
      for i = 1, SLOTS do
        if d.conds[i][1] == 6 then six = i break end
      end
    end
    if six then
      if d.special ~= "" then table.insert(texts, 1, d.special) end
    else
      local free
      if not active then
        free = 1
        for i = 2, SLOTS do d.conds[i] = { 0, 0, 0 } end
      else
        for i = 2, SLOTS do
          if d.conds[i][1] == 0 then free = i break end
        end
      end
      if free then
        d.conds[free] = { 6, 0, 0 }
      else
        logf("rq.quests.edit: quest %d: no free condition slot for a mod's own condition", no)
        texts = {}
      end
    end
    if #texts > 0 then d.special = table.concat(texts, " / ") end
  end
  -- A place's id (rq.world.place, places.lua) shows the place's name; an id no place has yet, as
  -- given, until the place is made (priv.quest_places_changed).
  if given and priv.place_name then d.place = priv.place_name(given) or given end
  return d
end

-- The place a definition or a patch gave a quest (a place's id or a text), else nil.
function priv.quest_given_place(no)
  local key = key_of(no)
  local given = type(key) == "string" and defs[key].raw.place ~= "" and defs[key].raw.place or nil
  for _, p in ipairs(ordered(key) or {}) do
    if p.patch.place then given = p.patch.place end
  end
  return given
end

-- The quest's place for the list's filters: as given, else the game's text.
function priv.quest_place(no)
  return priv.quest_given_place(no) or gstr("Ｑ", no, "発生場所")
end

function priv.quest_id(no)
  return (id_at(no))
end

local function apply(key)
  local no = key_no(key)
  if not no or not has_quest(no) then return end
  local ok, err = pcall(function() write_raw(no, compose(key, no)) end)
  if not ok then logf("rq.quests.edit: quest %d: %s", no, tostring(err)) end
end

-- A place made or renamed: the quests given its id written again with its name.
function priv.quest_places_changed(id)
  for key, list in pairs(patches) do
    for _, p in ipairs(list) do
      if p.patch.place == id then apply(key) break end
    end
  end
  for _, qid in ipairs(def_list) do
    if defs[qid].raw.place == id then apply(qid) end
  end
end

local function unpatch(key)
  if type(key) == "string" then
    apply(key) -- the definition's own fields back
  elseif base[key] and has_quest(key) then
    local ok, err = pcall(write_raw, key, base[key])
    if not ok then logf("rq.quests.edit: quest %d: %s", key, tostring(err)) end
  end
  base[key] = nil
end

local function has_custom(key)
  local def = type(key) == "string" and defs[key]
  if def and def.condition then return true end
  for _, p in ipairs(patches[key] or {}) do
    if p.patch.condition then return true end
  end
  return false
end

-- The keys whose fields are written again: the patched quests and the mods' quests with a
-- condition of their own.
local function live_keys()
  local out, seen = {}, {}
  for key, list in pairs(patches) do
    if #list > 0 then out[#out + 1], seen[key] = key, true end
  end
  for _, id in ipairs(def_list) do
    if defs[id].condition and not seen[id] then out[#out + 1] = id end
  end
  return out
end

-- Before the game writes its data: its own values back, so it runs on them. After: read them
-- again and put the patches on top. A mod's quest's fields come from its definition, so they are
-- not read back.
local function edit_before()
  for no in pairs(base) do
    if has_quest(no) then pcall(write_raw, no, base[no]) end
  end
end

local function edit_after()
  for _, key in ipairs(live_keys()) do
    local no = key_no(key)
    if no and has_quest(no) then
      if type(key) ~= "string" then base[key] = read_raw(no) end
      apply(key)
    end
  end
end

local edit_hooked = false
local function install_edit()
  if edit_hooked then return end
  edit_hooked = true
  hook("Ｑ起動時登録", { before = edit_before, after = edit_after })
  hook("Ｑ特殊な条件の処理", { before = edit_before, after = edit_after })
end

-- The game's text put in another language while it runs (rq.lang.set): the game's own fields
-- under the patches back first, so they are put in the new language with the rest of what the
-- game holds, then read again with the patches on top (they were kept in the language before).
function priv.quests_unpatch() edit_before() end
function priv.quests_repatch() edit_after() end

function quests.edit(no, patch)
  local key
  if type(no) == "string" then
    if not defs[no] then error("rq.quests.edit: no quest " .. no, 2) end
    key = no
  elseif not int(no) or no <= 0 then
    error("rq.quests.edit: expected a quest number or id", 2)
  end
  if patch ~= nil and type(patch) ~= "table" then
    error("rq.quests.edit: the patch must be a table, or nil to remove it", 2)
  end
  local ready = data_ready()
  if not key then
    if ready and not has_quest(no) then error("rq.quests.edit: no quest " .. no, 2) end
    key = ready and key_of(no) or no
  end
  if patch then
    local why = check_patch(patch)
    if why then error("rq.quests.edit: quest " .. no .. ": " .. why, 2) end
  end
  local mod = mod_id()
  local list = patches[key] or {}
  patches[key] = list
  for i = #list, 1, -1 do
    if list[i].mod == mod then table.remove(list, i) end
  end
  if patch then
    seq = seq + 1
    local p = copy_patch(patch)
    if patch.conditions then
      for _, c in ipairs(patch.conditions) do
        if c.kind == "special" and c.text then p.special_text = c.text end
      end
    end
    list[#list + 1] = { mod = mod, seq = seq, patch = p }
    install_edit()
  end
  if not ready then return end
  if #list == 0 then
    patches[key] = nil
    unpatch(key)
  else
    apply(key)
  end
end

-- A mod's own condition is asked again at refresh and can_take.
local raw_refresh, raw_can_take = quests.refresh, quests.can_take

function quests.can_take(no)
  no = resolve(no, "rq.quests.can_take")
  if not int(no) or no <= 0 then error("rq.quests.can_take: expected a quest number or id", 2) end
  local key = key_of(no)
  if has_custom(key) then apply(key) end
  return raw_can_take(no)
end

function quests.refresh()
  for _, key in ipairs(live_keys()) do
    if has_custom(key) then apply(key) end
  end
  return raw_refresh()
end

-- ======================================================================================
-- rq.quests.define and no (2.41.0): a mod's own quest with no map
-- ======================================================================================

local DEF = { id = true, name = true, text = true, place = true, fights = true, main = true,
  difficulty = true, fame = true, conditions = true, condition = true, open = true, after = true,
  run = true, map = true }
local RESULT = { clear = 1, fail = 2, abandon = 3, escape = 4 }
local FAME_MAX = 9999999
local TITLE = "rq: the game went to the title"

local function lines_of(text)
  if type(text) == "string" then
    local out = {}
    for line in (text .. "\n"):gmatch("(.-)\n") do out[#out + 1] = line end
    return out
  end
  return text or {}
end

local function check_def(def)
  for k in pairs(def) do
    if not DEF[k] then return "no field " .. tostring(k) end
  end
  if def.name == nil then return "name is needed" end
  if def.text ~= nil and type(def.text) ~= "string" and type(def.text) ~= "table" then
    return "text must be a text or a list of up to " .. LINES .. " lines"
  end
  local why = check_patch({ name = def.name, description = lines_of(def.text), place = def.place,
    difficulty = def.difficulty, conditions = def.conditions, condition = def.condition })
  if why then return (why:gsub("^description", "text")) end
  for _, k in ipairs({ "fights", "main", "open" }) do
    if def[k] ~= nil and type(def[k]) ~= "boolean" then return k .. " must be true or false" end
  end
  if def.fame ~= nil and (not int(def.fame) or def.fame < 0 or def.fame > FAME_MAX) then
    return "fame must be a whole number from 0 to " .. FAME_MAX
  end
  local a = def.after
  if a ~= nil then
    if type(a) == "string" then
      if a == def.id then return "after cannot be the quest itself" end
    elseif not int(a) or a <= 0 then
      return "after must be a quest number or a quest's id"
    end
    if def.open then return "open and after: give one or the other" end
  end
  if def.map == nil then
    if type(def.run) ~= "function" then return "run must be a function" end
  else
    if def.run ~= nil and type(def.run) ~= "function" then return "run must be a function" end
    if def.fights then return "fights and map: a quest with a map has the map's mark" end
  end
  return nil
end

-- The state a quest starts at: open, after a cleared quest, or locked.
local function start_state(def)
  if def.open then return 1 end
  local a = def.after
  if a == nil then return 0 end
  local n = type(a) == "string" and no_of(a) or a
  if n and has_quest(n) and gint("Ｑ", n, "状態") == 2 then return 1 end
  return 0
end

-- The fields the list shows but edit does not write: the kind's marks, main or sub, the script's
-- kit, and the fame as Ｑ初期セット writes it (only while the quest has none and no clear).
local function write_def(id, no)
  local def = defs[id]
  if gstr("Ｑ", no, "名前") == "" then set("Ｑ", no, "名前", def.raw.name) end
  set("Ｑ", no, "種類", def.map and 0 or def.fights and 2 or 3)
  set("Ｑ", no, "メイン", def.main and 1 or 9)
  set("Ｑ", no, "キット", 0)
  if gint("Ｑ", no, "取得名声値") == 0 and gint("Ｑ", no, "クリア回数") == 0 then
    set("Ｑ", no, "取得名声値", def.fame)
  end
  apply(id)
end

local function free_no()
  for n = FIRST_NO, math.min(LAST_NO, quest_count() - 1) do
    if gstr("Ｑ", n, "チェック") == "" and gstr("Ｑ", n, "名前") == "" then return n end
  end
  return nil
end

local full_logged = {}

-- After each registration of the game's quests (a new game, a load, a world transfer): the marks
-- read, a gone mod's quests hidden, a returning one's state back, new ones numbered, every mod's
-- quest written.
local function register_all()
  if not data_ready() then return end
  scan()
  for id, n in pairs(no_cache) do
    local _, kept = id_at(n)
    if not defs[id] then
      if id:sub(1, 11) == "rqmod-play:" then
        -- rqmod-ctl playroom's quest, which no save should hold (lua/playroom.lua): freed
        call("Ｑ初期化", n)
        no_cache[id] = nil
        logf("rq.quests: quest %d (%s): a play's quest in this save; its number freed", n, id)
      elseif kept == nil then
        set("Ｑ", n, "チェック", "rq" .. gint("Ｑ", n, "状態") .. ":" .. id)
        set("Ｑ", n, "状態", 0)
        logf("rq.quests: quest %d (%s): no mod defines it; hidden until it is defined again", n, id)
      end
    elseif kept ~= nil then
      set("Ｑ", n, "状態", kept)
      set("Ｑ", n, "チェック", "rq:" .. id)
    end
  end
  local fresh = {}
  for _, id in ipairs(def_list) do
    if not no_cache[id] then
      local n = free_no()
      if n then
        call("Ｑ初期化", n)
        set("Ｑ", n, "チェック", "rq:" .. id)
        no_cache[id] = n
        fresh[#fresh + 1] = id
      elseif not full_logged[id] then
        full_logged[id] = true
        logf("rq.quests.define: %s left out: no free number from %d to %d in this save", id, FIRST_NO, LAST_NO)
      end
    end
  end
  for _, id in ipairs(def_list) do
    local n = no_cache[id]
    if n then
      local ok, err = pcall(write_def, id, n)
      if not ok then logf("rq.quests.define: %s: %s", id, tostring(err)) end
    end
  end
  -- After every number is known, so after can name a quest numbered in the same pass.
  for _, id in ipairs(fresh) do set("Ｑ", no_cache[id], "状態", start_state(defs[id])) end
end

-- The world transfer resets the game's quests 1 to 301; the mods' are reset here, after it: each
-- defined one as new (tries, clears, fame, its starting state), a gone mod's number freed.
local function transfer()
  if not data_ready() then return end
  scan()
  for id, n in pairs(no_cache) do
    call("Ｑ初期化", n)
    if defs[id] then
      set("Ｑ", n, "チェック", "rq:" .. id)
      local ok, err = pcall(write_def, id, n)
      if not ok then logf("rq.quests.define: %s: %s", id, tostring(err)) end
    else
      no_cache[id] = nil
    end
  end
  for _, id in ipairs(def_list) do
    local n = no_cache[id]
    if n then set("Ｑ", n, "状態", start_state(defs[id])) end
  end
end

-- Placed at the loader's start, before any mod's hook: a gone mod's quests are hidden even when no
-- loaded mod defines a quest, and edit's after-hook finds the mods' quests already written.
hook("Ｑ起動時登録", { after = register_all })
hook("ワールド切り替え処理", { after = transfer })

-- The script: kit 0's moment 8 for a mod's number, so rq.quests.on_event's start (on クエスト処理,
-- the dispatcher) runs first, as for a game quest. With a map (2.42.0) run is the prologue, and nil
-- goes on to the map.
local function run_quest(def, id, no)
  local q = { id = id, no = no, tries = gint("Ｑ", no, "参加回数"), clears = gint("Ｑ", no, "クリア回数") }
  q.first = q.clears == 0
  local ok, r = pcall(def.run, q)
  if not ok then
    if tostring(r):find(TITLE, 1, true) then error(r, 0) end
    logf("rq.quests.define (%s) %s: run: %s; the quest is given up", def.mod, id, tostring(r))
    return RESULT.abandon
  end
  if r == nil then return not def.map and RESULT.clear or nil end
  local code = RESULT[r]
  if not code then
    logf("rq.quests.define (%s) %s: run returned %s, not clear, fail, abandon or escape; the quest is given up",
      def.mod, id, tostring(r))
    return RESULT.abandon
  end
  return code
end

local run_hooked = false
local function hook_run()
  if run_hooked then return end
  run_hooked = true
  hook("クエスト処理／基本", { before = function(h)
    local moment = h.args[1]
    if moment ~= 8 and moment ~= 9 then return end
    local no = quest_now()
    local id = id_at(no)
    local def = id and defs[id]
    if not def then return end
    if def.map then
      h.skip, h.result = true, map_moment(def, id, no, moment, h.args[2], h.args[3], run_quest)
    elseif moment == 8 then
      h.skip, h.result = true, run_quest(def, id, no)
    end
  end })
  -- Moment 7 (an area entered) comes through ＱＭ登録 from inside moment 8 and 9, while the hook
  -- above runs: a hook's callbacks do not run for a nested call of the same function, so the area
  -- is answered on the dispatcher, whose hook has ended by then (its skip keeps 基本 out).
  hook("クエスト処理", { before = function(h)
    if h.args[1] ~= 7 then return end
    local no = quest_now()
    local id = id_at(no)
    local def = id and defs[id]
    if not def or not def.map then return end
    h.skip, h.result = true, map_moment(def, id, no, 7, h.args[2], h.args[3], run_quest)
  end })
end

-- after: opened when that quest is cleared, through the game's Ｑ状態(no, 1), so the victory
-- screen lists it with the game's new quests.
local raw_on_clear = quests.on_clear
local after_hooked = false
local function hook_after()
  if after_hooked then return end
  after_hooked = true
  raw_on_clear(function(ctx)
    for _, id in ipairs(def_list) do
      local a = defs[id].after
      if a ~= nil then
        local src = type(a) == "string" and no_of(a) or a
        local n = no_of(id)
        if src == ctx.quest and n and gint("Ｑ", n, "状態") == 0 then call("Ｑ状態", n, 1) end
      end
    end
  end)
end

function quests.define(def)
  if type(def) ~= "table" then error("rq.quests.define: expected a table", 2) end
  local id = def.id
  if type(id) ~= "string" or id == "" or #id > 64 then
    error("rq.quests.define: id must be a text of 1 to 64 bytes", 2)
  end
  local why = check_def(def)
  if why then error("rq.quests.define: " .. id .. ": " .. why, 2) end
  local map
  if def.map ~= nil then
    map, why = norm_map(def.map)
    if not map then error("rq.quests.define: " .. id .. ": map" .. why, 2) end
  end
  local mod = mod_id()
  local old = defs[id]
  if old and old.mod ~= mod then error("rq.quests.define: " .. id .. " is defined by " .. old.mod, 2) end
  if map then
    why = map_objects(map, mod, id)
    if why then error("rq.quests.define: " .. id .. ": map" .. why, 2) end
  end
  local raw = { name = def.name, place = def.place or "", special = "", difficulty = def.difficulty or 0,
    desc = {}, conds = {} }
  local text = lines_of(def.text)
  for i = 1, LINES do raw.desc[i] = text[i] or "" end
  for i = 1, SLOTS do
    local c = def.conditions and def.conditions[i]
    raw.conds[i] = c and cond_raw(c, "") or { 0, 0, 0 }
    if c and c.kind == "special" and c.text then raw.special = c.text end
  end
  defs[id] = {
    id = id, mod = mod, raw = raw, run = def.run, map = map,
    fights = def.fights == true, main = def.main == true, fame = def.fame or 0,
    open = def.open == true, after = def.after,
    condition = def.condition and { text = def.condition.text, ok = def.condition.ok } or nil,
  }
  if not old then def_list[#def_list + 1] = id end
  hook_run()
  if def.after ~= nil then hook_after() end
  if def.condition then install_edit() end
  if data_ready() then register_all() end
end

function quests.no(id)
  if type(id) ~= "string" then error("rq.quests.no: expected a quest's id", 2) end
  return no_of(id)
end

-- ---- The calls that take an id, and the callbacks' ctx.id ----

local function plain(msg)
  return (tostring(msg):gsub("^[%w_]+:%d+: ", ""))
end

local raw_state, raw_set_state, raw_unlock, raw_start =
  quests.state, quests.set_state, quests.unlock, quests.start

-- The C calls read the game's arrays: at a mod's top level (no VM yet) that is a crash pcall cannot
-- catch, so these say so first, as the loader's guard on the C calls does.
local function need_game(name)
  if not pcall(rq.ain.global, "◆金") then
    error(name .. ": the game is not running yet. Call it from rq.on_frame or a callback, not at the top level of a mod", 3)
  end
end

function quests.state(no)
  need_game("rq.quests.state")
  return raw_state(resolve(no, "rq.quests.state"))
end

function quests.set_state(no, state)
  need_game("rq.quests.set_state")
  no = resolve(no, "rq.quests.set_state")
  local ok, err = pcall(raw_set_state, no, state)
  if not ok then error(plain(err), 2) end
end

function quests.unlock(no)
  need_game("rq.quests.unlock")
  return raw_unlock(resolve(no, "rq.quests.unlock"))
end

function quests.start(no)
  no = resolve(no, "rq.quests.start")
  local ok, err = pcall(raw_start, no)
  if not ok then error(plain(err), 2) end
end

for _, name in ipairs({ "on_clear", "on_end", "on_take" }) do
  local raw = quests[name]
  if type(raw) == "function" then
    quests[name] = function(fn)
      if type(fn) ~= "function" then return raw(fn) end
      return raw(function(ctx)
        if type(ctx) == "table" and ctx.id == nil then ctx.id = (id_at(ctx.quest)) end
        return fn(ctx)
      end)
    end
  end
end

-- ======================================================================================
-- rq.quests.run and set_run
-- ======================================================================================

local BONUS = { feats = 1, level_ups = 2, enemies = 3 }
local BONUS_ORDER = { "feats", "level_ups", "enemies" }
local WARP = { north = "◆転移禁止／北", south = "◆転移禁止／南", east = "◆転移禁止／東", west = "◆転移禁止／西" }
local PARTY = { [0] = "normal", [1] = "none", [2] = "free" }
local PARTY_NO = { normal = 0, none = 1, free = 2 }
local EXP_BONUS_MAX = 50 -- ＥＸＰボーナス処理's cap

function quests.run()
  local q = quest_now()
  if q == 0 then return nil end
  local r = {
    quest = q,
    progress = gint("◆クエスト進行率"),
    fights = gint("◆クエスト戦闘回数"),
    fights_here = gint("◆クエスト戦闘回数／ＭＡＰ内"),
    enemies_beaten = gint("◆クエスト戦闘勝利回数／配置敵"),
    exp = gint("◆クエストＥＸＰ合計"),
    fame = gint("◆クエスト名声"),
    fee = gint("◆クエスト鑑定料"),
    gold_base = gint("◆クエストＧＯＬＤ"),
    exp_bonus = gint("◆クエストＥＸＰボーナス"),
    bonuses = {},
    party_change = PARTY[gint("◆クエストパーティ編成禁止")] or "normal",
    no_area_map = gint("◆クエストエリア表示禁止") == 1,
    no_warp = {},
  }
  for name, i in pairs(BONUS) do
    if gint("◆クエストボーナス有無", i) == 1 then
      r.bonuses[name] = { count = gint("◆クエストボーナス", i), max = gint("◆クエストボーナス最大", i) }
    end
  end
  for dir, gname in pairs(WARP) do r.no_warp[dir] = gint(gname) == 1 end
  return r
end

local RUN = { fame = true, exp_bonus = true, bonuses = true, party_change = true, no_area_map = true, no_warp = true,
  progress = true }

local function check_run(f)
  for k in pairs(f) do
    if not RUN[k] then return "no field " .. tostring(k) .. " to write" end
  end
  if f.progress ~= nil and (not int(f.progress) or f.progress < 0 or f.progress > 100) then
    return "progress must be a whole number from 0 to 100"
  end
  if f.fame ~= nil and (not int(f.fame) or f.fame < 0 or f.fame > 9999999) then
    return "fame must be a whole number from 0 to 9999999"
  end
  if f.exp_bonus ~= nil and (not int(f.exp_bonus) or f.exp_bonus < 0 or f.exp_bonus > EXP_BONUS_MAX) then
    return "exp_bonus must be a whole number from 0 to " .. EXP_BONUS_MAX
  end
  if f.bonuses ~= nil then
    if type(f.bonuses) ~= "table" then return "bonuses must be a table" end
    for k, b in pairs(f.bonuses) do
      if not BONUS[k] then return "bonuses: no bonus " .. tostring(k) .. " (feats, level_ups, enemies)" end
      if b ~= false then
        if type(b) ~= "table" then return "bonuses." .. k .. " must be { count, max } or false" end
        for f2, v in pairs(b) do
          if f2 ~= "count" and f2 ~= "max" then return "bonuses." .. k .. " has no field " .. tostring(f2) end
          if not int(v) or v < 0 or v > 99 then return "bonuses." .. k .. "." .. f2 .. " must be 0 to 99" end
        end
      end
    end
  end
  if f.party_change ~= nil and PARTY_NO[f.party_change] == nil then
    return "party_change must be normal, none or free"
  end
  if f.no_area_map ~= nil and type(f.no_area_map) ~= "boolean" then return "no_area_map must be true or false" end
  if f.no_warp ~= nil then
    if type(f.no_warp) ~= "table" then return "no_warp must be a table of north, south, east, west" end
    for k, v in pairs(f.no_warp) do
      if not WARP[k] then return "no_warp: no direction " .. tostring(k) end
      if type(v) ~= "boolean" then return "no_warp." .. k .. " must be true or false" end
    end
  end
  return nil
end

-- The flash the map shows when a bonus reaches its maximum (Ｔマップ割り込み).
local function bonus_flash(full)
  if full.level_ups and full.enemies then return "レベル＋１配置敵＋１" end
  if full.level_ups then return "レベル＋１" end
  if full.enemies then return "配置敵＋１" end
  if full.feats then return "冒険功績GET" end
  return nil
end

local function map_panel_up()
  return gint("g_sMapParts", "m_nMapNo") > 0
end

function quests.set_run(f)
  if type(f) ~= "table" then error("rq.quests.set_run: expected a table of fields", 2) end
  if quest_now() == 0 then error("rq.quests.set_run: not in a quest", 2) end
  local why = check_run(f)
  if why then error("rq.quests.set_run: " .. why, 2) end
  if f.fame ~= nil then set("◆クエスト名声", f.fame) end
  if f.exp_bonus ~= nil then set("◆クエストＥＸＰボーナス", f.exp_bonus) end
  -- The game's クエスト進行率書き換え only raises it; a mod's quest may also lower it.
  if f.progress ~= nil then set("◆クエスト進行率", f.progress) end
  local full = {}
  for _, name in ipairs(BONUS_ORDER) do
    local b = f.bonuses and f.bonuses[name]
    if b ~= nil then
      local i = BONUS[name]
      if b == false then
        set("◆クエストボーナス有無", i, 0)
      else
        local on = gint("◆クエストボーナス有無", i) == 1
        local old = on and gint("◆クエストボーナス", i) or 0
        local max = b.max or (on and gint("◆クエストボーナス最大", i) or 0)
        local count = b.count or old
        if count > max then count = max end
        set("◆クエストボーナス有無", i, 1)
        set("◆クエストボーナス最大", i, max)
        set("◆クエストボーナス", i, count)
        if max > 0 and count == max and old < max then full[name] = true end
      end
    end
  end
  if f.party_change ~= nil then set("◆クエストパーティ編成禁止", PARTY_NO[f.party_change]) end
  if f.no_area_map ~= nil then set("◆クエストエリア表示禁止", f.no_area_map and 1 or 0) end
  if f.no_warp then
    for dir, v in pairs(f.no_warp) do set(WARP[dir], v and 1 or 0) end
  end
  if map_panel_up() then
    local ok, err = pcall(call, "マップ部品_状態更新", 0, 0, 0)
    if not ok then logf("rq.quests.set_run: the quest panel: %s", tostring(err)) end
    local flash = bonus_flash(full)
    if flash and yes(call("マップ_表示中")) then
      ok, err = pcall(call, "効果_フラッシュ", flash, 0, 0, 9601)
      if not ok then logf("rq.quests.set_run: the flash: %s", tostring(err)) end
    end
  end
end

-- ======================================================================================
-- Map objects
-- ======================================================================================

local MAP = 50
local CODE_KIND = { [1] = "chest", [2] = "red-chest", [3] = "warp", [4] = "warp", [5] = "achievement",
  [6] = "trap", [8] = "event", [9] = "event", [10] = "event", [12] = "event", [13] = "spring",
  [15] = "escape", [16] = "enemy", [17] = "enemy", [18] = "event", [19] = "gold", [20] = "exp" }
local PLACE = { chest = 1, ["red-chest"] = 2, spring = 13, achievement = 5, exp = 20, gold = 19,
  trap = 6, enemy = 16, escape = 15 }
-- The game's props (Ｒ８置物配置 numbers), named from the Lab's pictures.
local LOOKS = {
  chest = 202, ["red-chest"] = 214, warp = 201, ["warp-2"] = 215, achievement = 210, trap = 206,
  enemy = 204, ["enemy-2"] = 205, spring = 203, escape = 217, gold = 213, exp = 212,
  event = 207, ["event-2"] = 216, ["event-3"] = 208, ["event-4"] = 218, hidden = 211,
}
local LOOK_NAME = {}
local GAME_LOOK = {}
for name, prop in pairs(LOOKS) do LOOK_NAME[prop], GAME_LOOK[name] = name, true end
local CUSTOM_CODE = 12          -- a silent map event: no jingle
local CUSTOM_BASE = 1000000000  -- a mod's object's number: CUSTOM_BASE + a hash of its id
local CUSTOM_SPAN = 1000000000
local KEEP = 100000             -- maptv = the look's prop, + KEEP when the object comes back

local function is_custom(n)
  return int(n) and n >= CUSTOM_BASE and n < CUSTOM_BASE + CUSTOM_SPAN
end

local function number_of(id)
  local h = 2166136261
  for i = 1, #id do h = ((h ~ id:byte(i)) * 16777619) & 0xffffffff end
  return CUSTOM_BASE + h % CUSTOM_SPAN
end

local known = {}   -- number -> id
local on_obj = {}  -- id -> { fn, mod }
-- A quest map's links, stairs and rq.dungeon.go (2.74.0), filled in the map's section at the end
-- of the file: object is true while a mod's object's function runs, want the move asked for,
-- stairs each stairs' id to its target.
local ways = { stairs = {} }

local function check_id(id, name)
  if type(id) ~= "string" or id == "" or #id > 64 then
    error(name .. ": the id must be a text of 1 to 64 bytes", 3)
  end
end

-- The id's number; an error when another id has the same one.
local function claim(id, name)
  local n = number_of(id)
  if known[n] and known[n] ~= id then
    error(string.format("%s: the ids %q and %q share a number; rename one", name, known[n], id), 3)
  end
  known[n] = id
  return n
end

local function cell(xx, yy)
  local bm = gint("◆ＢＭＡＰ")
  return gint("Ｍ", bm, "maptt", xx, yy), gint("Ｍ", bm, "maptz", xx, yy), gint("Ｍ", bm, "maptv", xx, yy)
end

-- Takes an object off a cell as ＭＤ消し does, without touching the game's undo (◆戻し…).
local function clear_cell(xx, yy)
  local bm = gint("◆ＢＭＡＰ")
  call("Ｒ８置物配置", xx, yy, 0, -1)
  for _, f in ipairs({ "maptt", "maptz", "maptv", "mapnn" }) do set("Ｍ", bm, f, xx, yy, 0) end
end

-- ---- A look of a mod's own (2.73.0): rq.dungeon.look ----
-- A glTF file of the mod's folder, read and checked at the call (priv.model_file_stage, as
-- rq.monster.model's file), becomes a row of the game's object table (g_sObjectInfo.m_asInfo,
-- which T_ObjectInfoManager@loadAcx fills from Data\MapObject.acx when the game starts; it is in no
-- save), after the game's rows (201 to 308), its number from the id. The row names the model the
-- registry builds from the file (model_file_look: the folder "*g<number>\<stem>" under the map
-- objects') and plays the file's idle and touch, put one after the other in one motion: frames 0 to
-- idle - 1 loop while it stands (state 2), and the touch plays from frame idle once when the party
-- steps on it (イベント処理, before the object is taken off). A number with no look (its mod gone)
-- reads as the event's row wherever the game looks it up.
local LOOK_LO, LOOK_HI = 10000, 19999
local LOOK_FIELDS = { id = true, file = true, like = true, motions = true, scale = true }
local look_by_id, look_by_no = {}, {}
local ghosts = {}     -- look numbers on the map with no look (its mod gone): rows drawn as the event
local game_rows       -- the game's rows in the object table, before the looks' (nil: not counted)
local looks_hooked, scale_hooked = false, false

local function look_number(id)
  local h = 2166136261
  for i = 1, #id do h = ((h ~ id:byte(i)) * 16777619) & 0xffffffff end
  return LOOK_LO + h % (LOOK_HI - LOOK_LO + 1)
end

local function is_look_no(n)
  return int(n) and n >= LOOK_LO and n <= LOOK_HI
end

-- A cell's look by its prop: a game look's name, a mod's look's id, "event" for a look whose mod
-- is gone (drawn as the event).
local function look_name(prop)
  return LOOK_NAME[prop] or (is_look_no(prop) and "event") or nil
end

local ROW_FIELDS = { "m_szName", "m_nEnterFlag", "m_nState", "m_nBegin", "m_nEnd", "m_nLoopBegin", "m_nLoopEnd",
  "m_nFPS" }

-- Writes the looks' rows after the game's, all of them again (a look called again changes its
-- row), and a row for each number in ghosts, a copy of the event's. False when the game has not
-- loaded its table yet (a look called from init.lua: the hook on loadAcx writes them then).
local function write_rows()
  local ok, n = pcall(rq.ain.global_len, "g_sObjectInfo", "m_asInfo")
  if not ok or not int(n) or n == 0 then return false end
  if not game_rows or game_rows > n then game_rows = n end
  local enter, event = {}, nil
  for i = 0, game_rows - 1 do
    local no = gint("g_sObjectInfo", "m_asInfo", i, "m_nNo")
    enter[no] = gint("g_sObjectInfo", "m_asInfo", i, "m_nEnterFlag")
    if no == LOOKS.event then
      event = {}
      for _, f in ipairs(ROW_FIELDS) do event[f] = g("g_sObjectInfo", "m_asInfo", i, f) end
    end
    if is_look_no(no) then logf("rq.dungeon.look: the game's object table has a row numbered %d, a look's number", no) end
  end
  local list = {}
  for _, l in pairs(look_by_id) do list[#list + 1] = l end
  if event then
    for no in pairs(ghosts) do
      if not look_by_no[no] then list[#list + 1] = { no = no, ghost = true } end
    end
  end
  table.sort(list, function(a, b) return a.no < b.no end)
  local done, err = pcall(function()
    rq.ain.set_global_len("g_sObjectInfo", "m_asInfo", game_rows + #list)
    for i, l in ipairs(list) do
      local at = game_rows + i - 1
      local row
      if l.ghost then
        row = { m_nNo = l.no }
        for f, v in pairs(event) do row[f] = v end
      else
        -- the motion's range: idle then touch; a motion of one frame ends at 1 (begin 0 and end 0
        -- is the game's still object, which plays none)
        local last = l.idle + l.touch - 1
        if l.idle + l.touch == 1 then last = 1 end
        if last < 0 then last = 0 end
        row = { m_nNo = l.no, m_szName = l.name, m_nEnterFlag = enter[LOOKS[l.like]] or 1,
          m_nState = l.idle > 0 and 2 or 0, m_nBegin = 0, m_nEnd = last, m_nLoopBegin = 0,
          m_nLoopEnd = l.idle > 0 and l.idle - 1 or 0, m_nFPS = 30 }
      end
      for f, v in pairs(row) do set("g_sObjectInfo", "m_asInfo", at, f, v) end
    end
  end)
  if not done then logf("rq.dungeon.look: the object table: %s", tostring(err)) end
  return done
end

local function hook_looks()
  if looks_hooked then return end
  looks_hooked = true
  hook("T_ObjectInfoManager@loadAcx", { after = function()
    game_rows = nil
    write_rows()
  end })
  -- The distance at which the party touches it: its like's (当り距離計算 gives some looks more).
  hook("当り距離計算", { before = function(h)
    local l = look_by_no[h.args[1]]
    if l then h.args[1] = LOOKS[l.like] end
  end })
end

-- A look's scale on the cell's size (置物データ_サイズ, 100 for 1), placed for the first look with
-- one: each object the map makes asks it once.
local function hook_scale()
  if scale_hooked then return end
  scale_hooked = true
  hook("置物データ_サイズ", { after = function(h)
    if not int(h.result) then return end
    local ok, no = pcall(call, "置物番号", h.args[1], h.args[2])
    local l = ok and look_by_no[no]
    if l and l.scale ~= 1 then h.result = math.floor(h.result * l.scale + 0.5) end
  end })
end

-- A look's number with no look (a save's object whose mod is gone) gets a row of its own, a copy
-- of the event's, before the game looks it up: the object is drawn and touched as the event. The
-- game finds rows by a search of the table, so no hook sits on its lookups (the map's load asks
-- once for each of its 2500 cells).
local function need_row(n)
  if not is_look_no(n) or look_by_no[n] or ghosts[n] then return end
  ghosts[n] = true
  logf("rq.dungeon.look: look %d is not made (its mod is not loaded): drawn as the event", n)
  hook_looks()
  write_rows()
end

-- Resume makes the map again from the suspend save's copy, with no ＭＤ固定: its cells are read
-- once there, before the objects are made.
hook("T_MapBackup@restore", { before = function()
  local t0 = rq.time_ms()
  local ok, err = pcall(function()
    for i = 0, 2499 do
      local n = g("g_sMapBackup", "m_sObjectData", "m_anNo", i)
      if n >= LOOK_LO and n <= LOOK_HI then need_row(n) end
    end
  end)
  if not ok then logf("rq.dungeon.look: the suspend save's map: %s", tostring(err)) end
  logf("rq.dungeon.look: the suspend save's map read in %d ms", rq.time_ms() - t0)
end })

-- The touch, on the cell's 3D object, before the game takes the object off (イベント処理's hook).
local function play_touch(xx, yy, prop)
  local l = look_by_no[prop]
  if not l or l.touch <= 0 then return end
  local ok, err = pcall(function()
    local mx, my = call("ＴＸ＞ＭＸ", xx), call("ＴＹ＞ＭＹ", yy)
    local objects = { "g_sMapObject" }
    if call("置物番号", mx, my) ~= l.no then return end
    rq.ain.method(objects, "T_MapObjectManager@setMotionState", mx, my, 1)
    rq.ain.method(objects, "T_MapObjectManager@setMotionFrame", mx, my, l.idle + 0.0)
    call("_W", math.ceil((l.touch - 1) * 1000 / 30))
  end)
  if not ok then logf("rq.dungeon.look %s: its touch: %s", l.id, tostring(err)) end
end

-- The file's animation for the idle and the touch (their places, 1 on): motions' names, else the
-- animation named "idle" or "touch" in any case, and for the idle the file's only animation when it
-- is not the touch. nil and the error's text for a name the file lacks.
local function pick_look_motions(who, file, got, motions)
  local names = got.animations
  local pick = {}
  for _, m in ipairs({ "idle", "touch" }) do
    local want = motions and motions[m]
    for i, name in ipairs(names) do
      if (want ~= nil and name == want) or (want == nil and name:lower() == m) then pick[m] = i break end
    end
    if want ~= nil and not pick[m] then
      return nil, string.format('%s: %s: motions.%s: the file has no animation "%s" (it has: %s)', who, file, m,
        want, #names > 0 and table.concat(names, ", ") or "none")
    end
  end
  if not pick.idle and not (motions and motions.idle) and #names == 1 and pick.touch ~= 1 then pick.idle = 1 end
  return pick
end

function dungeon.look(def)
  if type(def) ~= "table" then error("rq.dungeon.look: expected a table", 2) end
  local id = def.id
  if type(id) ~= "string" or id == "" or #id > 64 then error("rq.dungeon.look: the id must be a text of 1 to 64 bytes", 2) end
  local who = "rq.dungeon.look: " .. id
  for k in pairs(def) do
    if not LOOK_FIELDS[k] then error(who .. ": no field " .. tostring(k), 2) end
  end
  if GAME_LOOK[id] then error(who .. ": the id is one of the game's looks", 2) end
  local file = def.file
  if type(file) ~= "string" or file == "" then error(who .. ": file must be a text", 2) end
  local like = def.like
  if like == nil then like = "event" end
  if not GAME_LOOK[like] or like == "hidden" then
    error(who .. ": like must be one of the game's looks, not hidden (" .. tostring(like) .. ")", 2)
  end
  local scale = def.scale
  if scale ~= nil and (type(scale) ~= "number" or scale ~= scale or scale <= 0 or scale > 50) then
    error(who .. ": scale must be a number above 0, at most 50", 2)
  end
  local motions = def.motions
  if motions ~= nil then
    if type(motions) ~= "table" then error(who .. ": motions must be a table", 2) end
    for k, v in pairs(motions) do
      if k ~= "idle" and k ~= "touch" then error(who .. ": motions: no moment " .. tostring(k), 2) end
      if type(v) ~= "string" then error(who .. ": motions." .. k .. " must be a text", 2) end
    end
  end
  local mod = mod_id()
  local old = look_by_id[id]
  if old and old.mod ~= mod then error(string.format("%s: made by %s", who, old.mod), 2) end
  local no = look_number(id)
  local other = look_by_no[no]
  if other and other.id ~= id then
    error(string.format('%s: the ids "%s" (%s) and "%s" share a number; rename one', who, other.id, other.mod, id), 2)
  end
  -- The file is read and checked now: a refused one changes nothing.
  local got, ferr = priv.model_file_stage(file, who)
  if not got then error(ferr, 2) end
  local pick, perr = pick_look_motions(who, file, got, motions)
  if not pick then
    priv.model_file_unstage()
    error(perr, 2)
  end
  local idle, touch, name = priv.model_file_look(no, pick.idle, pick.touch, who)
  if not idle then
    priv.model_file_unstage()
    error(who .. ": the look cannot be made", 2)
  end
  local l = old or { id = id, no = no, mod = mod }
  l.file, l.like, l.scale, l.idle, l.touch, l.name = file, like, scale or 1, idle, touch, name
  look_by_id[id], look_by_no[no], ghosts[no] = l, l, nil
  LOOKS[id], LOOK_NAME[no] = no, id
  hook_looks()
  if l.scale ~= 1 then hook_scale() end
  write_rows()
  return no
end

function dungeon.looks()
  local out = {}
  for name in pairs(LOOKS) do out[#out + 1] = name end
  table.sort(out)
  return out
end

-- ---- A room of a mod's own (2.74.0): rq.dungeon.room ----
-- A glTF file of the mod's folder with a walk mesh, read and checked at the call
-- (priv.model_file_stage as a room, then priv.model_file_room with its markers: the file's
-- empties, the call's in their place, checked against the walk mesh), becomes a row of the game's
-- map table (g_sMapInfo.m_asInfo: m_nNo, m_szName, m_nX, m_nY, m_nDir, m_szName2;
-- T_MapInfoManager@loadAcx fills it from Data\MapInfo.acx when the game starts, and it is in no
-- save), after the game's rows, its number from the id. m_szName names the model the registry builds from the file,
-- "*g<number>\<stem>", which CMapMode::SetMap loads under Data\PolyData\Map; its walk mesh is the
-- floor the party walks on. The game gives its rooms' start, exits, spots and wide spots in code,
-- a row of mapd for each room in ＭＡＰ読み込み, after a first call with zeros; a mod's room's row is
-- the arguments of each mapd call while ＭＡＰ読み込み loads it (◆ＭＡＰ番号, set before the calls),
-- and the game's own code then shuffles the spots and places the warps, the counted objects and the
-- party as in its rooms. The game counts cells from 1 and southward: TX = x + 1, TY = 50 - z.
-- The numbers: 30000 + 1000 * (0 to 19) + (500 to 999), above every game room but the test map
-- 90000; none of them % 1000 (the stock row ＭＡＰ読み込み looks up) is a stock room's (1 to 409).
-- The rooms by id, for the quest maps' areas (norm_area, enter_area), and the floor test of an
-- object at a cell (place_object) are its only names outside: the chunk's locals are near Lua's
-- 200.
local mod_rooms = { by_id = {} }
do
  local ROOM_FIELDS = { id = true, file = true, layout = true, start = true, exits = true, spots = true, wide = true }
  local FACING = { N = 1, E = 2, S = 3, W = 4 }   -- mapd's and Ｒ８キャラ配置's
  local SPOTS_MAX, WIDE_MAX = 25, 5
  local room_by_id, room_by_no = mod_rooms.by_id, {}
  local room_game_rows   -- the game's rows in the map table, before the rooms' (nil: not counted)
  local rooms_hooked = false

  local function room_number(id)
    local h = 2166136261
    for i = 1, #id do h = ((h ~ id:byte(i)) * 16777619) & 0xffffffff end
    local k = h % 10000
    return 30000 + (k // 500) * 1000 + 500 + k % 500
  end

  -- A cell { x, z } (or { x, z } by position) of the room's grid; nil and why not.
  local function room_cell(v, at)
    if type(v) ~= "table" then return nil, at .. " must be a cell { x, z }" end
    local x, z = v.x or v[1], v.z or v[2]
    if not int(x) or not int(z) or x < 0 or x >= MAP or z < 0 or z >= MAP then
      return nil, at .. " must be a cell { x, z } of 0 to " .. (MAP - 1)
    end
    return { x = x, z = z }
  end

  -- The call's start, exits, spots and wide spots, checked for their shape, each named by its field
  -- for the converter's messages (exits[side] false: none on that side); nil and why not.
  local function call_marks(def, who)
    local out = { exits = {} }
    if def.start ~= nil then
      local start, why = room_cell(def.start, who .. ": start")
      if not start then return nil, why end
      local facing = def.start.facing
      if facing == nil then facing = "S" end
      if not FACING[facing] then return nil, who .. ': start.facing must be "N", "E", "S" or "W"' end
      start.facing, start.name = facing, "start"
      out.start = start
    end
    if def.exits ~= nil then
      if type(def.exits) ~= "table" then return nil, who .. ": exits must be a table { N = cell, S = cell, E = cell, W = cell }" end
      for side, c in pairs(def.exits) do
        if not FACING[side] then return nil, who .. ": exits: no side " .. tostring(side) .. " (N, S, E or W)" end
        if c == false then
          out.exits[side] = false
        else
          local cell, w = room_cell(c, who .. ": exits." .. side)
          if not cell then return nil, w end
          cell.name = "exits." .. side
          out.exits[side] = cell
        end
      end
    end
    local function cells(v, name, most)
      if type(v) ~= "table" then return nil, who .. ": " .. name .. " must be a list of cells" end
      for k in pairs(v) do
        if not int(k) or k < 1 or k > #v then return nil, who .. ": " .. name .. " must be a list of cells" end
      end
      if #v > most then return nil, string.format("%s: %s: %d cells; the game takes %d", who, name, #v, most) end
      local list = {}
      for i, c in ipairs(v) do
        local cell, w = room_cell(c, string.format("%s: %s[%d]", who, name, i))
        if not cell then return nil, w end
        cell.name = string.format("%s[%d]", name, i)
        list[i] = cell
      end
      return list
    end
    if def.spots ~= nil then
      local spots, w = cells(def.spots, "spots", SPOTS_MAX)
      if not spots then return nil, w end
      out.spots = spots
    end
    if def.wide ~= nil then
      local wide, w = cells(def.wide, "wide", WIDE_MAX)
      if not wide then return nil, w end
      out.wide = wide
    end
    return out
  end

  -- The room's markers: the file's empties (priv.model_file_stage's room table), the call's in
  -- their place: its start for the file's, each side of its exits for that side's, its spots and
  -- wide spots for the file's lists.
  local function merge_marks(file, call)
    local m = { start = call.start or file.start, exits = {}, spots = call.spots or file.spots or {},
      wide = call.wide or file.wide or {} }
    for side, c in pairs(file.exits or {}) do m.exits[side] = c end
    for side, c in pairs(call.exits) do m.exits[side] = c or nil end
    return m
  end

  -- The 71 numbers of the room's mapd row from its checked markers.
  local function room_row(m)
    local row = { m.start.x + 1, MAP - m.start.z, FACING[m.start.facing] }
    local function put(c)
      row[#row + 1] = c and c.x + 1 or 0
      row[#row + 1] = c and MAP - c.z or 0
    end
    for _, side in ipairs({ "N", "S", "E", "W" }) do put(m.exits[side]) end
    for i = 1, WIDE_MAX do put(m.wide[i]) end
    for i = 1, SPOTS_MAX do put(m.spots[i]) end
    return row
  end

  -- Writes the rooms' rows after the game's, all of them again (a room called again changes its
  -- row). False when the game has not loaded its table yet (a room called from init.lua: the hook
  -- on loadAcx writes them then).
  local function write_room_rows()
    local ok, n = pcall(rq.ain.global_len, "g_sMapInfo", "m_asInfo")
    if not ok or not int(n) or n == 0 then return false end
    if not room_game_rows or room_game_rows > n then room_game_rows = n end
    local list = {}
    for _, r in pairs(room_by_id) do list[#list + 1] = r end
    table.sort(list, function(a, b) return a.no < b.no end)
    local done, err = pcall(function()
      for i = 0, room_game_rows - 1 do
        local no = gint("g_sMapInfo", "m_asInfo", i, "m_nNo")
        if room_by_no[no] then
          logf("rq.dungeon.room: the game's map table has a row numbered %d, room %s's number", no, room_by_no[no].id)
        end
      end
      rq.ain.set_global_len("g_sMapInfo", "m_asInfo", room_game_rows + #list)
      for i, r in ipairs(list) do
        local at = room_game_rows + i - 1
        set("g_sMapInfo", "m_asInfo", at, "m_nNo", r.no)
        set("g_sMapInfo", "m_asInfo", at, "m_szName", r.name)
        set("g_sMapInfo", "m_asInfo", at, "m_nX", r.start.x + 1)
        set("g_sMapInfo", "m_asInfo", at, "m_nY", MAP - r.start.z)
        set("g_sMapInfo", "m_asInfo", at, "m_nDir", FACING[r.start.facing])
        -- the label the debug map shows: an id the game's text cannot hold stays empty
        pcall(set, "g_sMapInfo", "m_asInfo", at, "m_szName2", r.id)
      end
    end)
    if not done then logf("rq.dungeon.room: the map table: %s", tostring(err)) end
    return done
  end

  local function hook_rooms()
    if rooms_hooked then return end
    rooms_hooked = true
    hook("T_MapInfoManager@loadAcx", { after = function()
      room_game_rows = nil
      write_room_rows()
    end })
    -- Each mapd call while a mod's room loads gets its row (the game's code makes one call with
    -- zeros for it, then finds no row of its own for the number).
    hook("mapd", { before = function(h)
      local r = room_by_no[gint("◆ＭＡＰ番号")]
      if not r then return end
      local a = h.args
      for i = 1, #r.row do a[i] = r.row[i] end
    end })
  end

  function dungeon.room(def)
    if type(def) ~= "table" then error("rq.dungeon.room: expected a table", 2) end
    local id = def.id
    if type(id) ~= "string" or id == "" or #id > 64 then error("rq.dungeon.room: the id must be a text of 1 to 64 bytes", 2) end
    local who = "rq.dungeon.room: " .. id
    for k in pairs(def) do
      if not ROOM_FIELDS[k] then error(who .. ": no field " .. tostring(k), 2) end
    end
    local file, layout = def.file, def.layout
    if file ~= nil and layout ~= nil then error(who .. ": give file (a glTF file) or layout (a layout of cells), not both", 2) end
    if file == nil and layout == nil then error(who .. ": give file (a glTF file) or layout (a layout of cells)", 2) end
    if layout ~= nil then
      if type(layout) ~= "string" or layout == "" then error(who .. ": layout must be a text", 2) end
    elseif type(file) ~= "string" or file == "" then
      error(who .. ": file must be a text", 2)
    end
    local call, why = call_marks(def, who)
    if not call then error(why, 2) end
    local mod = mod_id()
    local old = room_by_id[id]
    if old and old.mod ~= mod then error(string.format("%s: made by %s", who, old.mod), 2) end
    local no = room_number(id)
    local other = room_by_no[no]
    if other and other.id ~= id then
      error(string.format('%s: the ids "%s" (%s) and "%s" share a number; rename one', who, other.id, other.mod, id), 2)
    end
    -- The file is read and checked now (a layout read and its room built in its skin), and its
    -- markers with the call's against its walk mesh (a layout's against its cells): a refused one
    -- changes nothing.
    local got, ferr
    if layout then
      got, ferr = priv.model_layout_stage(layout, who, call)
    else
      got, ferr = priv.model_file_stage(file, who, "room")
    end
    if not got then error(ferr, 2) end
    local marks = merge_marks(got.room or {}, call)
    local name, info = priv.model_file_room(no, who, marks)
    if not name then
      priv.model_file_unstage()
      error(info or (who .. ": the room cannot be made"), 2)
    end
    local r = old or { id = id, no = no, mod = mod }
    r.file, r.layout, r.skin, r.base, r.name, r.info = file, layout, got.skin, got.base, name, info
    r.start, r.exits, r.spots, r.wide, r.row = marks.start, marks.exits, marks.spots, marks.wide, room_row(marks)
    room_by_id[id], room_by_no[no] = r, r
    hook_rooms()
    local written = write_room_rows()
    logf("rq.dungeon.room: %s is room %d (%s)%s", id, no, name, written and "" or "; its row waits for the game's map table")
    return no
  end

  function dungeon.rooms()
    local function copy(c) return { x = c.x, z = c.z } end
    local out = {}
    for _, r in pairs(room_by_id) do
      local exits, spots, wide = {}, {}, {}
      for side, c in pairs(r.exits) do exits[side] = copy(c) end
      for i, c in ipairs(r.spots) do spots[i] = copy(c) end
      for i, c in ipairs(r.wide) do wide[i] = copy(c) end
      out[#out + 1] = { id = r.id, mod = r.mod, no = r.no, file = r.file, layout = r.layout, skin = r.skin,
        base = r.base, start = { x = r.start.x, z = r.start.z, facing = r.start.facing }, exits = exits, spots = spots,
        wide = wide,
        triangles = r.info.triangles, walk = r.info.walk, floor = r.info.floor }
    end
    table.sort(out, function(a, b) return a.id < b.id end)
    return out
  end

  -- The skins a layout takes, from the engine's table (rq_layout.c), with whether the player's copy
  -- of the game has their files.
  function dungeon.skins()
    return priv.layout_skins()
  end

  -- A number in the rooms' range that no mod makes now: a save's, from before its mod was removed
  -- or its id renamed (enter_area, the Resume's hook).
  function mod_rooms.gone(no)
    return int(no) and no >= 30500 and no <= 49999 and no % 1000 >= 500 and not room_by_no[no] or false
  end

  -- The id of the mod's room a map number is, else nil: rq.dungeon.info's, on_map's and on_area's
  -- room (dungeon.lua), and setup's.
  priv.room_of = function(no)
    local r = int(no) and room_by_no[no]
    return r and r.id or nil
  end
end

function dungeon.objects()
  local grid = dungeon.grid({ whole = true })
  if not grid then return nil end
  local out = {}
  for _, e in ipairs(grid.events or {}) do
    local tt = math.tointeger(e.tt) or 0
    if tt ~= 0 then
      local tz, tv = math.tointeger(e.tz) or 0, math.tointeger(e.tv) or 0
      local o = { x = math.tointeger(e.x), z = math.tointeger(e.z), kind = CODE_KIND[tt] or "other",
        code = tt, number = tz, rank = tv }
      if tt == CUSTOM_CODE and is_custom(tz) then
        o.kind, o.id, o.rank = "custom", known[tz], nil
        o.look, o.keep = look_name(tv % KEEP), tv >= KEEP
        local to = o.id and ways.stairs[o.id]
        if to then o.kind, o.id, o.keep, o.to = "stairs", nil, nil, ways.copy_to(to) end
      end
      out[#out + 1] = o
    end
  end
  table.sort(out, function(a, b)
    if a.z ~= b.z then return a.z > b.z end
    return a.x < b.x
  end)
  return out
end

local function check_cell(x, z, name)
  if not int(x) or not int(z) then error(name .. ": expected whole cell numbers", 3) end
  if x < 0 or x >= MAP or z < 0 or z >= MAP then error(name .. ": cell " .. x .. "," .. z .. " is off the map", 3) end
end

function dungeon.remove(x, z)
  check_cell(x, z, "rq.dungeon.remove")
  if not dungeon.grid() then error("rq.dungeon.remove: only on a dungeon map", 2) end
  local xx, yy = x + 1, MAP - z
  local tt = cell(xx, yy)
  if tt == 0 then return false end
  if tt == 3 or tt == 4 then error("rq.dungeon.remove: a warp cannot be removed", 2) end
  clear_cell(xx, yy)
  return true
end

function dungeon.place(kind, x, z, opts)
  local code = PLACE[kind]
  if not code and kind ~= "custom" then
    error("rq.dungeon.place: unknown kind " .. tostring(kind), 2)
  end
  if not int(x) or not int(z) then
    error("rq.dungeon.place: expected whole cell numbers", 2)
  end
  if opts ~= nil and type(opts) ~= "table" then error("rq.dungeon.place: opts must be a table", 2) end
  opts = opts or {}
  local tz, tv = opts.content or 0, opts.rank or 0
  if kind == "custom" then
    check_id(opts.id, "rq.dungeon.place")
    local look = opts.look or "event"
    if not LOOKS[look] then error("rq.dungeon.place: unknown look " .. tostring(look) .. " (rq.dungeon.looks())", 2) end
    if opts.keep ~= nil and type(opts.keep) ~= "boolean" then error("rq.dungeon.place: keep must be true or false", 2) end
    code, tz, tv = CUSTOM_CODE, claim(opts.id, "rq.dungeon.place"), LOOKS[look] + (opts.keep and KEEP or 0)
  end
  local grid = dungeon.grid()
  if not grid then
    error("rq.dungeon.place: only on a dungeon map", 2)
  end
  local room = grid.room
  local row = grid.rows[room.maxZ - z + 1]
  local at = x - room.minX + 1
  if not row or at < 1 or row:sub(at, at) ~= "." then
    error("rq.dungeon.place: cell " .. x .. "," .. z .. " is not free floor", 2)
  end
  return call("ＭＤ固定", x + 1, MAP - z, code, tz, tv) == 1
end

function dungeon.on_object(id, fn)
  check_id(id, "rq.dungeon.on_object")
  if type(fn) ~= "function" then error("rq.dungeon.on_object: expected a function", 2) end
  claim(id, "rq.dungeon.on_object")
  local mod = mod_id()
  local old = on_obj[id]
  if old and old.mod ~= mod then
    logf("rq.dungeon.on_object: %s replaces %s's callback for %s", mod, old.mod, id)
  end
  local h = { fn = fn, mod = mod }
  on_obj[id] = h
  return function()
    if on_obj[id] == h then on_obj[id] = nil end
  end
end

-- A step on a mod's object: the game's イベント処理 gives the number and removes the object; the
-- loader runs the callback there, then answers クエスト処理(9, number, 4) with its result.
local pending = nil

local function run_object(n, xx, yy, tv)
  local id = known[n]
  local h = id and on_obj[id]
  if not h then
    logf("rq.dungeon: an object with no rq.dungeon.on_object callback (%s)", id or ("number " .. n))
    return 0
  end
  local look = look_name(tv % KEEP)
  local ctx = { id = id, x = xx - 1, z = MAP - yy, quest = quest_now(), area = gint("◆ＢＭＡＰ"),
    look = look, keep = tv >= KEEP }
  function ctx.remove() ctx.keep = false end
  ways.object = true
  local ok, r = pcall(h.fn, ctx)
  ways.object = false
  if not ok then
    logf("rq.dungeon.on_object (%s) %s: %s", h.mod, id, tostring(r))
    r = nil
  end
  if ctx.keep == true then
    -- its own prop unless the function gave it another look (a gone mod's look stays its number)
    local prop = ctx.look ~= look and LOOKS[ctx.look] or (tv % KEEP)
    -- Put back with the object's own keep: a function's ctx.keep is for this step only.
    local put, err = pcall(call, "ＭＤ固定", xx, yy, CUSTOM_CODE, n, prop + (tv >= KEEP and KEEP or 0))
    if not put then logf("rq.dungeon.on_object %s: putting it back: %s", id, tostring(err)) end
  end
  if type(r) == "string" and RESULT[r] then r = RESULT[r] end -- 2.42.0
  if r ~= nil and not int(r) then
    logf("rq.dungeon.on_object (%s) %s: the result must be clear, fail, abandon, escape, a whole number or nil",
      h.mod, id)
    r = nil
  end
  return r or 0
end

hook("イベント処理", { before = function(h)
  local xx, yy = h.args[1], h.args[2]
  if not int(xx) or not int(yy) then return end
  local tt, tz, tv = cell(xx, yy)
  if tt ~= CUSTOM_CODE or not is_custom(tz) then return end
  play_touch(xx, yy, tv % KEEP) -- 2.73.0: a mod's look plays its touch first
  call("ＭＤ消し", xx, yy)
  h.skip, h.result = true, tz
  pending = { no = tz, result = run_object(tz, xx, yy, tv) }
  -- 2.74.0: stairs, or rq.dungeon.go from the function, after the object is put back
  if ways.want then pending.result = ways.after_object(pending.result) end
end })

hook("クエスト処理", { before = function(h)
  local a = h.args
  if a[1] ~= 9 or a[3] ~= 4 or not is_custom(a[2]) then return end
  local r = 0
  if pending and pending.no == a[2] then r = pending.result end
  pending = nil
  h.skip, h.result = true, r
end })

-- The map's own code takes the spring's, the achievement's, the EXP's and the gold's props by the
-- prop itself (T_Player@checkObject runs 回復の泉処理 and the others there and never reaches the
-- quest's script). On a mod's object with one of those looks, the touch goes on as an event's.
local PROP_TAKEN = { [203] = true, [210] = true, [212] = true, [213] = true }
hook("T_Player@checkObject", { before = function(h)
  local flag, hx, hy = h.args[1], h.args[2], h.args[3]
  if not PROP_TAKEN[flag] or not int(hx) or not int(hy) then return end
  if hx < 0 or hx >= MAP or hy < 0 or hy >= MAP then return end
  local tt, tz = cell(hx + 1, MAP - hy)
  if tt == CUSTOM_CODE and is_custom(tz) then h.args[1] = LOOKS.event end
end })

-- A mod's object puts its look on the cell each time the game writes it (also on re-entering an
-- area, which calls ＭＤ固定 for every cell again).
hook("ＭＤ固定", { after = function(h)
  local a = h.args
  if a[3] ~= CUSTOM_CODE or not is_custom(a[4]) or h.result ~= 1 then return end
  local prop = (int(a[5]) and a[5] or 0) % KEEP
  if prop > 0 and prop ~= LOOKS.hidden then
    need_row(prop) -- 2.73.0: a look whose mod is gone, drawn as the event
    local ok, err = pcall(call, "Ｒ８置物配置", a[1], a[2], prop, -1)
    if not ok then logf("rq.dungeon: a mod object's look: %s", tostring(err)) end
  end
end })

-- rq.quests.on_event and on_event_after do not see a mod's objects; their ev has a mod's quest's
-- id (2.41.0).
for _, name in ipairs({ "on_event", "on_event_after" }) do
  local raw = quests[name]
  if type(raw) == "function" then
    quests[name] = function(fn)
      if type(fn) ~= "function" then return raw(fn) end
      return raw(function(ev)
        if ev.code == 9 and ev.fg == 4 and is_custom(ev.no) then return nil end
        ev.id = (id_at(ev.quest))
        return fn(ev)
      end)
    end
  end
end

-- ======================================================================================
-- Traps
-- ======================================================================================

local TRAP = { shroom = 1, shock = 2, alarm = 3, pit = 6 }
local TRAP_NAME = { [1] = "shroom", [2] = "shock", [3] = "alarm", [6] = "pit" }
local TRAP_ORDER = { "shroom", "shock", "alarm", "pit" }

function dungeon.traps()
  if quest_now() == 0 then return nil end
  local t = {}
  for name, i in pairs(TRAP) do t[name] = gint("◆トラップ発生確率", i) end
  return t
end

function dungeon.set_traps(w)
  if type(w) ~= "table" then error("rq.dungeon.set_traps: expected a table { shroom, shock, alarm, pit }", 2) end
  if quest_now() == 0 then error("rq.dungeon.set_traps: not in a quest", 2) end
  for k, v in pairs(w) do
    if not TRAP[k] then error("rq.dungeon.set_traps: no trap kind " .. tostring(k) .. " (shroom, shock, alarm, pit)", 2) end
    if not int(v) or v < 0 or v > 10 then error("rq.dungeon.set_traps: " .. k .. " must be 0 to 10", 2) end
  end
  for _, k in ipairs(TRAP_ORDER) do
    if w[k] ~= nil then set("◆トラップ発生確率", TRAP[k], w[k]) end
  end
end

local trap_list, add_trap = handlers()
local forced_kind, forced_roll = nil, nil
local traps_hooked = false

-- トラップ処理's disarm chance and who tries, as the game counts them.
local function game_chance()
  local c, who = 20, 0
  if quest_now() == 190 then c = 0 end
  for slot = 1, 5 do
    local iic = gint("PTA", slot)
    if iic ~= 0 and c ~= 100 then
      if call("Ｃ職業", iic, -1) == 6 and who == 0 then
        who, c = iic, 50
      end
      local rank = call("ＣＳ有無／ランク", iic, 266, 0)
      if int(rank) and rank > call("Ｃトラップ解除回数", iic, -1) then
        who, c = iic, 100
      end
    end
  end
  return c, who ~= 0 and who or nil
end

local function install_traps()
  if traps_hooked then return end
  traps_hooked = true
  hook("トラップ処理", {
    before = function(h)
      forced_kind, forced_roll = nil, nil
      if #trap_list == 0 then return end
      local xx, yy = h.args[1], h.args[2]
      local kind = call("トラップ確定")
      local chance, who = game_chance()
      local ctx = { x = xx - 1, z = MAP - yy, kind = TRAP_NAME[kind] or "shock", chance = chance,
        who = who, cancel = false }
      local kept_kind, kept_chance = ctx.kind, chance
      for _, x in ipairs({ table.unpack(trap_list) }) do
        local ok, err = pcall(x.fn, ctx)
        if not ok then logf("rq.dungeon.on_trap (%s): %s", x.mod, tostring(err)) end
        if TRAP[ctx.kind] then
          kept_kind = ctx.kind
        else
          logf("rq.dungeon.on_trap (%s): kind must be shroom, shock, alarm or pit", x.mod)
          ctx.kind = kept_kind
        end
        local c = ctx.chance
        if type(c) == "number" and c == c then
          c = math.floor(c)
          kept_chance = c < 0 and 0 or c > 100 and 100 or math.tointeger(c)
        else
          logf("rq.dungeon.on_trap (%s): chance must be a number from 0 to 100", x.mod)
        end
        ctx.chance = kept_chance
      end
      if ctx.cancel == true then
        call("ＭＤ消し", xx, yy)
        h.skip, h.result = true, 0
        return
      end
      forced_kind = TRAP[kept_kind]
      if kept_chance ~= chance then
        local r = call("RAND", 100)
        forced_roll = kept_chance >= r and 0 or 101
      end
    end,
    after = function()
      forced_kind, forced_roll = nil, nil
    end,
  })
  hook("トラップ確定", { before = function(h)
    if forced_kind then
      h.skip, h.result = true, forced_kind
      forced_kind = nil
    end
  end })
  hook("RAND", { before = function(h)
    if forced_roll == nil or h.args[1] ~= 100 then return end
    if caller_of("RAND") ~= "トラップ処理" then return end
    h.skip, h.result = true, forced_roll
    forced_roll = nil
  end })
end

function dungeon.on_trap(fn)
  if type(fn) ~= "function" then error("rq.dungeon.on_trap: expected a function", 2) end
  install_traps()
  return add_trap(fn)
end

-- ======================================================================================
-- A mod's quest's map (2.42.0): areas on the game's 4 by 4 grid, each a stock room of one of the
-- game's tilesets or one of its fixed maps, set up at each entry as the game's quest scripts set
-- theirs (moment 7), entered after the prologue (moment 8), its moments answered (9)
-- ======================================================================================

local GRID = 16
-- The tilesets with stock rooms: the map number of their room 0 (ＭＡＰ読み込み) and the map music
-- their quests use most.
local TILESET = { [1] = { 1000, 1 }, [2] = { 2000, 11 }, [3] = { 3000, 1 }, [4] = { 4000, 2 },
  [5] = { 5000, 4 }, [6] = { 6000, 2 }, [7] = { 7000, 12 }, [9] = { 10000, 1 }, [10] = { 11000, 5 },
  [13] = { 14000, 2 }, [14] = { 15000, 6 }, [20] = { 16000, 6 }, [21] = { 17000, 6 } }
-- The others' music, for a fixed map.
local MUSIC = { [8] = 1, [11] = 10, [12] = 2, [15] = 2, [16] = 3, [17] = 73, [18] = 4, [19] = 14, [22] = 1 }
local MALGRID = { [14] = true, [20] = true, [21] = true }
local KINDS_MAX = 22
-- The stock rooms (mapd by 汎用番号): { spots, wide spots }. 401 to 409 are Malgrid's only. The
-- game's draw can give any of the first ten, so a drawn room counts on 17 spots and 1 wide one.
local ROOMS = { [1] = { 17, 1 }, [2] = { 20, 2 }, [101] = { 19, 1 }, [102] = { 21, 1 },
  [201] = { 20, 1 }, [202] = { 20, 1 }, [203] = { 20, 1 }, [204] = { 20, 1 }, [301] = { 18, 1 },
  [302] = { 20, 1 }, [401] = { 25, 1 }, [402] = { 25, 1 }, [403] = { 24, 1 }, [404] = { 25, 1 },
  [405] = { 25, 1 }, [406] = { 20, 1 }, [407] = { 24, 1 }, [408] = { 25, 1 }, [409] = { 25, 1 } }
local DRAW_SPOTS, DRAW_WIDE = 17, 1
-- The fixed maps the game's quests load that have their mapd: exits/wide spots/spots.
local FIXED_DATA = "11:NSEW/3/16 12:NSEW/5/25 13:S/1/25 14:NS/1/21 15:EW/5/25 16:NSEW/3/17 17:E/4/25 " ..
  "18:NSEW/4/25 19:NSEW/0/20 20:NS/0/14 21:NS/0/0 22:EW/0/0 23:NSEW/4/18 24:NS/1/25 25:SEW/1/18 26:NW/1/14 " ..
  "27:EW/4/19 28:EW/4/20 29:NW/3/19 30:-/1/20 31:S/1/8 34:NSEW/2/17 35:N/1/21 36:-/1/20 37:-/1/20 " ..
  "38:SEW/1/22 39:NSEW/1/21 40:EW/1/12 41:NSEW/1/21 42:NSEW/2/11 43:S/1/19 44:N/1/20 45:W/1/20 46:E/1/20 " ..
  "47:NSEW/1/17 48:NSEW/1/19 49:NSEW/1/21 54:NSEW/1/19 55:-/1/20 61:NSEW/1/20 62:E/0/20 63:N/1/25 " ..
  "64:S/1/20 65:NS/1/20 66:NE/1/22 67:EW/1/25 68:SW/1/23 69:-/0/0 70:N/0/0 71:-/1/23 72:NEW/1/25 " ..
  "73:-/2/25 74:NS/1/25 75:-/0/25 76:EW/1/21 77:NSEW/1/17 78:NSEW/2/20 83:NSEW/5/25 101:NSEW/5/25 " ..
  "103:NSEW/5/21 104:NSEW/5/25 105:NSEW/5/25 106:NSEW/5/24 121:NSEW/4/25 122:NSEW/1/20 123:NSEW/5/21 " ..
  "124:NSEW/5/25 125:NSEW/5/25 141:NSEW/3/21 142:NSEW/5/25 143:NSEW/5/25 144:NSEW/5/25 161:NSEW/5/25 " ..
  "162:NSEW/5/25 163:NSEW/5/25 240:NSEW/4/25 301:NSEW/0/25 302:NSEW/1/18 307:W/1/25 308:-/1/21 " ..
  "311:NSE/1/25 313:NSEW/1/18 315:NSEW/1/10 317:NSEW/1/18 322:NSEW/1/25 323:NSEW/1/25 328:E/0/0"
local FIXED = {}
for n, e, w, s in FIXED_DATA:gmatch("(%d+):([NSEW%-]+)/(%d+)/(%d+)") do
  FIXED[tonumber(n)] = { exits = e == "-" and "" or e, wide = tonumber(w), spots = tonumber(s) }
end
-- What the chests hold (クエスト基本登録's chest type): rank C, B or A, with an item bonus (+), with a
-- superior item (A++); nil, the game's 0, by Rance's level.
local LOOT = { C = 11, B = 21, A = 31, ["C+"] = 13, ["B+"] = 23, ["A+"] = 33, ["A++"] = 40 }
local LOOT_NO = { [0] = true, [11] = true, [12] = true, [13] = true, [14] = true, [21] = true, [22] = true,
  [23] = true, [24] = true, [31] = true, [32] = true, [33] = true, [34] = true, [40] = true }
local GOLD_DEFAULT, NAME_MAP_MAX, COUNT_MAX = 50, 40, 25
local STEP = { N = -4, S = 4, E = 1, W = -1 }
local BACK = { N = "S", S = "N", E = "W", W = "E" }
local MAP_FIELD = { tileset = true, name = true, gold = true, loot = true, music = true, background = true,
  traps = true, groups = true, bonuses = true, start = true, chatter = true, areas = true, floors = true }
local AREA_FIELD = { exits = true, room = true, fixed = true, enemies = true, chests = true, traps = true,
  feats = true, objects = true, setup = true, tileset = true, name = true, gold = true, loot = true,
  music = true, background = true, groups = true, links = true, go = true }
local OBJ_FIELD = { kind = true, spot = true, item = true, id = true, look = true, keep = true, run = true,
  to = true }
local BONUS_NAME = { feats = true, enemies = true, level_ups = true }
local SAVE_MOD, SAVE_KEY = "rq:loader", "quest_maps"

local function whole(v, low, high)
  return int(v) and v >= low and v <= high
end

-- The settings the map gives and an area may give again; nil or why not.
local function check_settings(t, at)
  if t.tileset ~= nil and not whole(t.tileset, 1, KINDS_MAX) then
    return at .. "tileset must be a map kind, 1 to " .. KINDS_MAX .. " (rq.ids.map_kind)"
  end
  if t.name ~= nil and (type(t.name) ~= "string" or not chars(t.name) or chars(t.name) > NAME_MAP_MAX) then
    return at .. "name must be a text of up to " .. NAME_MAP_MAX .. " characters"
  end
  if t.gold ~= nil and not whole(t.gold, 0, 999999) then return at .. "gold must be a whole number from 0 to 999999" end
  if t.loot ~= nil and not LOOT[t.loot] and not LOOT_NO[t.loot] then
    return at .. "loot must be \"C\", \"B\", \"A\", \"C+\", \"B+\", \"A+\", \"A++\" or one of the game's chest types"
  end
  if t.music ~= nil and not whole(t.music, 0, 9999) then return at .. "music must be one of the game's map tracks" end
  if t.background ~= nil and not whole(t.background, 1, 29999)
      and (type(t.background) ~= "string" or t.background == "") then
    return at .. "background must be a fight background's number (rq.battle.backgrounds) or a mod's background's id"
  end
  local gr = t.groups
  if gr ~= nil then
    if type(gr) ~= "table" or #gr < 1 or #gr > 5 then return at .. "groups must be a list of 1 to 5 groups" end
    for k, v in pairs(gr) do
      if not int(k) or k < 1 or k > #gr then return at .. "groups must be a list of 1 to 5 groups" end
      if not whole(v, 1, math.maxinteger) and (type(v) ~= "string" or v == "") then
        return at .. "groups[" .. k .. "] must be a group's number or a mod's group id"
      end
    end
  end
  return nil
end

local function check_object(o, at)
  if type(o) ~= "table" then return at .. " must be a table" end
  for k in pairs(o) do
    if not OBJ_FIELD[k] then return at .. " has no field " .. tostring(k) end
  end
  local custom, stairs = o.kind == "custom", o.kind == "stairs"
  if not custom and not stairs and not PLACE[o.kind] then
    return at .. ".kind must be chest, red-chest, enemy, trap, achievement, spring, escape, gold, exp, custom or stairs"
  end
  if o.to ~= nil and not stairs then return at .. ".to is for stairs" end
  local s = o.spot
  if s ~= nil and s ~= "any" and s ~= "wide" then
    local x, z = type(s) == "table" and (s.x or s[1]), type(s) == "table" and (s.z or s[2])
    if not whole(x, 0, MAP - 1) or not whole(z, 0, MAP - 1) then
      return at .. ".spot must be \"any\", \"wide\" or a cell { x, z } of 0 to " .. (MAP - 1)
    end
  end
  if o.item ~= nil then
    if o.kind ~= "chest" and o.kind ~= "red-chest" then return at .. ".item is for a chest" end
    if not whole(o.item, 1, math.maxinteger) and (type(o.item) ~= "string" or o.item == "") then
      return at .. ".item must be an item number or a mod's item id"
    end
  end
  if stairs then
    -- 2.74.0: a way to another area of the map, touched as an exit is
    if o.look ~= nil and not LOOKS[o.look] then return at .. ".look: no look " .. tostring(o.look) .. " (rq.dungeon.looks())" end
    for _, k in ipairs({ "id", "keep", "run" }) do
      if o[k] ~= nil then return at .. "." .. k .. " is for a custom object (stairs always stay)" end
    end
    local _, why = ways.check_to(o.to, at .. ".to")
    if why then return why end
  elseif custom then
    if type(o.id) ~= "string" or o.id == "" or #o.id > 64 then return at .. ".id must be a text of 1 to 64 bytes" end
    if o.look ~= nil and not LOOKS[o.look] then return at .. ".look: no look " .. tostring(o.look) .. " (rq.dungeon.looks())" end
    if o.keep ~= nil and type(o.keep) ~= "boolean" then return at .. ".keep must be true or false" end
    if type(o.run) ~= "function" then return at .. ".run must be a function" end
    local n = number_of(o.id)
    if known[n] and known[n] ~= o.id then
      return string.format("%s: the ids %q and %q share a number; rename one", at, known[n], o.id)
    end
  else
    for _, k in ipairs({ "id", "look", "keep", "run" }) do
      if o[k] ~= nil then return at .. "." .. k .. " is for a custom object" end
    end
  end
  return nil
end

local function exits_of(e)
  local out = ""
  for _, l in ipairs({ "N", "S", "E", "W" }) do
    if e:find(l, 1, true) then out = out .. l end
  end
  return out
end

-- The objects of one area checked and copied, against the room's spots; or nil and why not.
local function area_objects(ar, at, spots, wide)
  local counted = 0
  for _, k in ipairs({ "enemies", "chests", "traps", "feats" }) do
    if ar[k] ~= nil and not whole(ar[k], 0, COUNT_MAX) then return nil, at .. "." .. k .. " must be 0 to " .. COUNT_MAX end
    counted = counted + (ar[k] or 0)
  end
  local objs, at_any, at_wide = {}, 0, 0
  if ar.objects ~= nil then
    if type(ar.objects) ~= "table" then return nil, at .. ".objects must be a list" end
    for k in pairs(ar.objects) do
      if not int(k) or k < 1 or k > #ar.objects then return nil, at .. ".objects must be a list" end
    end
    for i, o in ipairs(ar.objects) do
      local why = check_object(o, at .. ".objects[" .. i .. "]")
      if why then return nil, why end
      local s = o.spot
      local cell = type(s) == "table" and { x = s.x or s[1], z = s.z or s[2] } or nil
      if s == "wide" then at_wide = at_wide + 1 elseif not cell then at_any = at_any + 1 end
      if o.kind == "stairs" then
        -- its id comes from the quest's (map_objects); it always stays
        objs[i] = { kind = "stairs", spot = cell or s or "any", look = o.look or "warp", keep = true,
          to = ways.check_to(o.to, "") }
      else
        objs[i] = { kind = o.kind, spot = cell or s or "any", item = o.item, id = o.id, look = o.look or "event",
          keep = o.keep == true, run = o.run }
      end
    end
  end
  if counted + at_any > spots then
    return nil, string.format("%s: %d objects for the room's %d spots (enemies, chests, traps, feats and the " ..
      "objects at \"any\")", at, counted + at_any, spots)
  end
  if at_wide > wide then
    return nil, string.format("%s: %d objects at \"wide\" for the room's %d wide spot%s", at, at_wide, wide,
      wide == 1 and "" or "s")
  end
  return objs
end

-- One area checked and copied, its settings resolved (m: the map's, or its floor's over the map's);
-- or nil and why not. pre: ".floors[f]" on a map of floors.
local function norm_area(m, a, ar, pre)
  local at = (pre or "") .. ".areas[" .. a .. "]"
  if type(ar) ~= "table" then return nil, at .. " must be a table" end
  for k in pairs(ar) do
    if not AREA_FIELD[k] then return nil, at .. " has no field " .. tostring(k) end
  end
  local why = check_settings(ar, at .. ".")
  if why then return nil, why end
  local e = ar.exits
  if e == nil then e = "" end
  if type(e) ~= "string" or e:find("[^NSEW]") then return nil, at .. ".exits must be letters among N, S, E and W" end
  for l in e:gmatch(".") do
    local _, n = e:gsub(l, "")
    if n > 1 then return nil, at .. ".exits: " .. l .. " twice" end
  end
  local tileset = ar.tileset or m.tileset
  if not tileset then return nil, at .. ": no tileset (the map's tileset, or the area's)" end
  if ar.room ~= nil and ar.fixed ~= nil then return nil, at .. ": room or fixed, not both" end
  local spots, wide
  if ar.fixed ~= nil then
    local f = FIXED[ar.fixed]
    if not f then return nil, at .. ".fixed: " .. tostring(ar.fixed) .. " is not one of the game's fixed maps" end
    for l in e:gmatch(".") do
      if not f.exits:find(l, 1, true) then
        return nil, at .. ".exits: fixed map " .. ar.fixed .. " has no " .. l .. " exit (it has " ..
          (f.exits == "" and "none" or f.exits) .. ")"
      end
    end
    spots, wide = f.spots, f.wide
  elseif type(ar.room) == "string" then
    -- A mod's room (rq.dungeon.room, 2.74.0): its exits and spots; the tileset gives the rest.
    local r = mod_rooms.by_id[ar.room]
    if not r then return nil, at .. ".room: no room " .. ar.room .. " (rq.dungeon.room makes it, before the quest)" end
    local has = ""
    for _, l in ipairs({ "N", "S", "E", "W" }) do
      if r.exits[l] then has = has .. l end
    end
    for l in e:gmatch(".") do
      if not r.exits[l] then
        return nil, at .. ".exits: room " .. ar.room .. " has no " .. l .. " exit (it has " .. (has == "" and "none" or has) .. ")"
      end
    end
    spots, wide = #r.spots, #r.wide
  else
    if not TILESET[tileset] then
      return nil, at .. ": tileset " .. tileset .. " has no stock rooms; give the area a fixed map or a mod's room"
    end
    if ar.room ~= nil then
      local r = ROOMS[ar.room]
      if not r then
        return nil, at .. ".room must be a stock room (1, 2, 101, 102, 201 to 204, 301, 302, 401 to 409) or a " ..
          "mod's room id (rq.dungeon.room)"
      end
      if ar.room >= 401 and not MALGRID[tileset] then
        return nil, at .. ".room: rooms 401 to 409 are Malgrid's (tilesets 14, 20, 21)"
      end
      spots, wide = r[1], r[2]
    else
      spots, wide = DRAW_SPOTS, DRAW_WIDE
    end
  end
  local objs
  objs, why = area_objects(ar, at, spots, wide)
  if not objs then return nil, why end
  if ar.setup ~= nil and type(ar.setup) ~= "function" then return nil, at .. ".setup must be a function" end
  local links
  links, why = ways.norm_links(ar.links, e, at)
  if why then return nil, why end
  if ar.go ~= nil and type(ar.go) ~= "boolean" then return nil, at .. ".go must be true or false" end
  local groups = ar.groups or m.groups
  if not groups then return nil, at .. ": no groups (the map's groups, or the area's)" end
  local copy_groups = {}
  for i, v in ipairs(groups) do copy_groups[i] = v end
  local loot = ar.loot or m.loot
  return {
    exits = exits_of(e), room = ar.room, fixed = ar.fixed, links = links, go = ar.go == true,
    enemies = ar.enemies or 0, chests = ar.chests or 0, traps = ar.traps or 0, feats = ar.feats or 0,
    objects = objs, setup = ar.setup,
    tileset = tileset, name = ar.name or m.name or "", gold = ar.gold or m.gold or GOLD_DEFAULT,
    loot = LOOT[loot] or loot or 0,
    music = ar.music or m.music or (TILESET[tileset] and TILESET[tileset][2]) or MUSIC[tileset] or 1,
    background = ar.background or m.background, groups = copy_groups,
  }
end

-- Each exit leads to an area of the map that has the way back (a plain exit to its neighbour's
-- plain exit on its floor, a link to a link back, 2.74.0), stairs to an area of the map, and every
-- area of every floor can be reached from the start, the first floor's (or from an area
-- rq.dungeon.go reaches, go = true); nil or why not. multi: the map gives floors, and each place is
-- named with its floor.
local function check_ways(floors, multi)
  for f, F in ipairs(floors) do
    local areas = F.areas
    for a, ar in pairs(areas) do
      local at = ways.at_area(f, a, multi)
      for l in ar.exits:gmatch(".") do
        local link = ar.links and ar.links[l]
        if link then
          local why = ways.check_link(floors, f, a, l, link, multi)
          if why then return why end
        else
          local col = (a - 1) % 4 + 1
          local to = a + STEP[l]
          if to < 1 or to > GRID or (l == "E" and col == 4) or (l == "W" and col == 1) then
            return string.format("%s.exits: %s leads off the 4 by 4 grid (an exit there takes a link: links.%s)", at, l, l)
          end
          local other = areas[to]
          if not other then
            return string.format("%s.exits: %s leads to area %d, which the %s does not have", at, l, to, multi and "floor" or "map")
          end
          if not other.exits:find(BACK[l], 1, true) then
            return string.format("%s.exits: %s leads to area %d, which has no %s exit back", at, l, to, BACK[l])
          end
          local back = other.links and other.links[BACK[l]]
          if back then
            return string.format("%s.exits: %s leads to area %d, whose %s exit is a link (to area %d): give %s a link too, or make that exit plain",
              at, l, to, BACK[l], back.area, l)
          end
        end
      end
      for i, o in ipairs(ar.objects) do
        if o.kind == "stairs" then
          local why = ways.check_arrival(floors, o.to.floor or f, o.to.area, o.to.at,
            string.format("%s.objects[%d].to", at, i), multi)
          if why then return why end
        end
      end
    end
  end
  local seen, queue = {}, {}
  local function reach(f, a)
    local k = (f - 1) * GRID + a
    if not seen[k] then
      seen[k] = true
      queue[#queue + 1] = k
    end
  end
  reach(1, floors[1].start)
  for f, F in ipairs(floors) do
    for a, ar in pairs(F.areas) do
      if ar.go then reach(f, a) end
    end
  end
  while #queue > 0 do
    local k = table.remove(queue)
    local f, a = (k - 1) // GRID + 1, (k - 1) % GRID + 1
    local ar = floors[f].areas[a]
    for l in ar.exits:gmatch(".") do
      local link = ar.links and ar.links[l]
      if link then reach(link.floor or f, link.area) else reach(f, a + STEP[l]) end
    end
    for _, o in ipairs(ar.objects) do
      if o.kind == "stairs" then reach(o.to.floor or f, o.to.area) end
    end
  end
  for f, F in ipairs(floors) do
    local list = {}
    for a in pairs(F.areas) do list[#list + 1] = a end
    table.sort(list)
    for _, a in ipairs(list) do
      if not seen[(f - 1) * GRID + a] then
        return string.format("%s: no way to it from the start, %sarea %d (an area only rq.dungeon.go reaches takes go = true)",
          ways.at_area(f, a, multi), multi and "floor 1's " or "", floors[1].start)
      end
    end
  end
  return nil
end

-- One floor's areas checked and copied (m: the settings over them), with its start (the lowest area
-- by default); nil and why not. pre: ".floors[f]" on a map of floors, "" on a map of areas.
function ways.norm_floor(m, given, start, pre)
  if type(given) ~= "table" then return nil, pre .. ".areas must be a table of areas, 1 to 16" end
  for a in pairs(given) do
    if not whole(a, 1, GRID) then return nil, pre .. ".areas: an area is a number from 1 to 16 (" .. tostring(a) .. ")" end
  end
  local areas, low = {}, nil
  for a = 1, GRID do
    if given[a] ~= nil then
      local ar, why = norm_area(m, a, given[a], pre)
      if not ar then return nil, why end
      areas[a] = ar
      low = low or a
    end
  end
  if not low then return nil, pre .. ".areas: no area" end
  if start == nil then start = low end
  if not whole(start, 1, GRID) or not areas[start] then
    return nil, pre .. ".start: " .. tostring(start) .. " is not an area of the " .. (pre == "" and "map" or "floor")
  end
  return { areas = areas, start = start }
end

-- A map's floors (rq.QuestMap.floors, 2.74.0): a list of 1 to 16, each with its areas and start and
-- the settings an area may give, over the map's; nil and why not.
function ways.norm_floors(m)
  if m.areas ~= nil or m.start ~= nil then
    return nil, ": floors, or areas and start, not both (each floor gives its areas and start)"
  end
  local fl, out = m.floors, {}
  local bad = ".floors must be a list of 1 to " .. ways.FLOORS_MAX .. " floors"
  if type(fl) ~= "table" or #fl < 1 or #fl > ways.FLOORS_MAX then return nil, bad end
  for k in pairs(fl) do
    if not int(k) or k < 1 or k > #fl then return nil, bad end
  end
  for f, F in ipairs(fl) do
    local at = ".floors[" .. f .. "]"
    if type(F) ~= "table" then return nil, at .. " must be a table" end
    for k in pairs(F) do
      if not ways.FLOOR_FIELD[k] then return nil, at .. " has no field " .. tostring(k) end
    end
    local why = check_settings(F, at .. ".")
    if why then return nil, why end
    local over = {}
    for _, k in ipairs(ways.FLOOR_SETTINGS) do
      if F[k] ~= nil then over[k] = F[k] else over[k] = m[k] end
    end
    local floor
    floor, why = ways.norm_floor(over, F.areas, F.start, at)
    if not floor then return nil, why end
    floor.name = F.name
    out[f] = floor
  end
  return out
end

-- The map checked and copied, with each area's settings resolved; or nil and why not (after
-- "map", as define's error writes it).
norm_map = function(m)
  if type(m) ~= "table" then return nil, " must be a table" end
  for k in pairs(m) do
    if not MAP_FIELD[k] then return nil, " has no field " .. tostring(k) end
  end
  local why = check_settings(m, ".")
  if why then return nil, why end
  local tr = m.traps
  if tr ~= nil then
    if type(tr) ~= "table" then return nil, ".traps must be a table { shroom, shock, alarm, pit }" end
    for k, v in pairs(tr) do
      if not TRAP[k] then return nil, ".traps: no trap kind " .. tostring(k) .. " (shroom, shock, alarm, pit)" end
      if not whole(v, 0, 10) then return nil, ".traps." .. k .. " must be 0 to 10" end
    end
  end
  local bo = m.bonuses
  if bo ~= nil then
    if type(bo) ~= "table" then return nil, ".bonuses must be a table { feats, enemies, level_ups }" end
    for k, v in pairs(bo) do
      if not BONUS_NAME[k] then return nil, ".bonuses: no bonus " .. tostring(k) .. " (feats, enemies, level_ups)" end
      if not whole(v, 0, 99) then return nil, ".bonuses." .. k .. " must be 0 to 99" end
    end
  end
  if m.chatter ~= nil and type(m.chatter) ~= "boolean" then return nil, ".chatter must be true or false" end
  -- 2.74.0: a map of floors, each 16 areas of its own; a map of areas is one floor
  local floors, multi = nil, m.floors ~= nil
  if multi then
    floors, why = ways.norm_floors(m)
    if not floors then return nil, why end
  else
    local one
    one, why = ways.norm_floor(m, m.areas, m.start, "")
    if not one then return nil, why end
    floors = { one }
  end
  why = ways.resolve(floors, multi)
  if why then return nil, why end
  why = check_ways(floors, multi)
  if why then return nil, why end
  local t, b, sig = tr or {}, bo or {}, {}
  for f, F in ipairs(floors) do
    for a = 1, GRID do
      local ar = F.areas[a]
      if ar then
        sig[#sig + 1] = (multi and (f .. ".") or "") .. a .. ":" .. ar.tileset .. "/" ..
          (ar.fixed and ("f" .. ar.fixed) or ar.room or 0) .. "/" .. ar.exits
      end
    end
  end
  return {
    floors = floors, multi = multi, areas = floors[1].areas, start = floors[1].start,
    chatter = m.chatter ~= false, tileset = m.tileset,
    traps = { t.shroom or 0, t.shock or 0, t.alarm or 0, t.pit or 0 },
    bonuses = { b.feats or 0, b.enemies or 0, b.level_ups or 0 },
    sig = table.concat(sig, ";"),
  }
end

-- The custom objects' functions, registered as rq.dungeon.on_object registers one, and the stairs'
-- (2.74.0: each an object of the loader's, its id from the quest's id, the area and its place in
-- the list); nil, or why not (after "map", as define's error writes it).
map_objects = function(m, mod, id)
  local hooks = false
  for f, F in ipairs(m.floors) do
    for a, ar in pairs(F.areas) do
      for i, o in ipairs(ar.objects) do
        if o.kind == "stairs" then
          local sid = "stairs:" .. id .. ":" .. (m.multi and (f .. ":") or "") .. a .. ":" .. i
          local n = number_of(sid)
          if known[n] and known[n] ~= sid then
            return string.format("%s.objects[%d]: the stairs' number is the object %q's; give the quest another id",
              ways.at_area(f, a, m.multi), i, known[n])
          end
          o.id = sid
        end
      end
      if ar.links then hooks = true end
    end
  end
  for _, F in ipairs(m.floors) do
    for _, ar in pairs(F.areas) do
      for _, o in ipairs(ar.objects) do
        if o.kind == "custom" then
          known[number_of(o.id)] = o.id
          on_obj[o.id] = { fn = o.run, mod = mod }
        elseif o.kind == "stairs" then
          known[number_of(o.id)] = o.id
          on_obj[o.id] = { fn = ways.stairs_step(o.to, mod, id), mod = mod }
          ways.stairs[o.id] = o.to
        end
      end
    end
  end
  if hooks then ways.hook_links() end
  return nil
end

-- What get's map shows: the map's shape (the first floor's areas, and each floor on a map of floors).
map_view = function(m)
  local function view(given)
    local areas = {}
    for a, ar in pairs(given) do
      local links
      if ar.links then
        links = {}
        for side, l in pairs(ar.links) do links[side] = { area = l.area, at = l.at, floor = l.floor } end
      end
      areas[a] = { exits = ar.exits, room = ar.room, fixed = ar.fixed, tileset = ar.tileset, links = links,
        go = ar.go or nil }
    end
    return areas
  end
  local out = { start = m.start, tileset = m.tileset, areas = view(m.floors[1].areas) }
  if m.multi then
    out.floors = {}
    for f, F in ipairs(m.floors) do out.floors[f] = { name = F.name, start = F.start, areas = view(F.areas) } end
  end
  return out
end

-- ---- Moment 7: an area entered ----

-- An item's number from a number or a mod's item id (its template's number, 2.71.0).
local function item_no(v)
  if int(v) then return v end
  local ok, no = pcall(rq.item.no, v)
  if ok then return no end
  return nil
end

-- A free spot of the room (as ＭＤランダム takes one, or a counted object's spot when none is free):
-- its index, cell and array.
local function free_spot(wide, a)
  local P, X, Y, n = "発生ＭＰ", "発生ＭＸ", "発生ＭＹ", 25
  if wide then P, X, Y, n = "広域ＭＰ", "広域ＭＸ", "広域ＭＹ", 5 end
  for i = 1, n do
    if gint(P, i) == 1 then return i, gint(X, i), gint(Y, i), P end
  end
  for i = 1, n do
    local xx, yy = gint(X, i), gint(Y, i)
    if gint(P, i) == 2 and xx > 0 and gint("Ｍ", a, "mapnn", xx, yy) == 0 then return i, xx, yy, P end
  end
  return nil
end

-- Whether cell x, z of area a is floor with nothing on it: on the walk mesh of the map being loaded,
-- read from its model as rq.dungeon.grid builds the floor (the grid has no map yet on a quest's
-- first area, and the game's own test, Ｒ８床確認, reads the room's cells, which the English release
-- never reads from its map archive: no room has any, 2.74.0), and nothing in the area's layer of
-- objects there. False and why not.
function mod_rooms.cell_free(x, z, a)
  local on = priv.room_floor(x, z)
  if on == nil then return false, "no map model" end
  if not on then return false, "off the walk mesh" end
  if gint("Ｍ", a, "maptt", x + 1, MAP - z) ~= 0 then return false, "an object is there" end
  return true
end

local function place_object(o, a, what)
  local code, tz, tv = PLACE[o.kind], 0, 0
  local own = o.kind == "custom" or o.kind == "stairs"
  if own then
    code, tz, tv = CUSTOM_CODE, number_of(o.id), LOOKS[o.look] + (o.keep and KEEP or 0)
  elseif o.item ~= nil then
    tz = item_no(o.item)
    if not tz then
      logf("%s: no item %s; the chest holds the map's loot", what, tostring(o.item))
      tz = 0
    end
  end
  local spot = o.spot
  if type(spot) == "table" then
    local free, why = mod_rooms.cell_free(spot.x, spot.z, a)
    if free then return call("ＭＤ固定", spot.x + 1, MAP - spot.z, code, tz, tv) == 1 end
    logf("%s: cell %d,%d is not free floor (%s); the object goes to a free spot", what, spot.x, spot.z, why)
    spot = "any"
  end
  local wide = spot == "wide"
  if not own then
    if call("ＭＤランダム", wide and 1 or 0, code, tz, tv, 1) == 1 then return true end
  else
    -- ＭＤランダム has no prop for the loader's code: its way to a spot, then ＭＤ固定.
    local i, xx, yy, P = free_spot(wide, a)
    if i then
      set(P, i, 2)
      return call("ＭＤ固定", xx, yy, code, tz, tv) == 1
    end
  end
  logf("%s: no free %s left in the room", what, wide and "wide spot" or "spot")
  return false
end

local CAME_FROM = { [10] = "N", [11] = "S", [12] = "E", [13] = "W" }

local function rethrow_title(err)
  if tostring(err):find(TITLE, 1, true) then error(err, 0) end
end

local function area_settings(m, ar, what)
  local ok, err = pcall(function()
    call("ＭＡＰ基礎型登録", ar.tileset)
    local bg = ar.background
    if type(bg) == "string" then
      -- a mod's background by its id (rq.battle.background); one no mod makes now keeps the map
      -- kind's background
      local no = priv.background_of and priv.background_of(bg)
      if not no then logf("%s: background: no mod makes a fight background %s now; the map kind's is fought on", what, bg) end
      bg = no
    end
    if bg then set("◆戦闘背景番号", bg) end
    set("◆ＭＡＰ名前", ar.name)
    call("クエスト基本登録", ar.gold, ar.loot, ar.music)
    local t = m.traps
    call("トラップ確率登録", t[1], t[2], t[3], t[4])
    local nos = { 0, 0, 0, 0, 0 }
    for i, v in ipairs(ar.groups) do
      local n, why = priv.group_check(v)
      if n then nos[i] = n else logf("%s: groups: %s", what, tostring(why)) end
    end
    call("エンカウント中身登録", nos[1], nos[2], nos[3], nos[4], nos[5])
    local b = m.bonuses
    call("ボーナス登録", b[1], b[2], b[3])
  end)
  if not ok then
    rethrow_title(err)
    logf("%s: the settings: %s", what, tostring(err))
  end
end

-- An area of a mod's quest whose record holds a room no mod makes now (2.74.0): the record, the
-- area's cells and its first entry forgotten before the game enters it (ＱＭ登録, before on_area's
-- hook reads the first entry), so ＭＡＰ読み込み loads it as at a first entry from what the quest's
-- map says now (a room no mod makes: a stock room of the tileset drawn by the area's exits, as for
-- an area with no room), its warps, counted objects and objects placed again. Placed at the
-- loader's start: one look at the record for each area a mod's quest enters.
-- The cells area a keeps (its objects' kinds, numbers, values and flags) cleared; how many held one.
function mod_rooms.clear(a)
  local n = 0
  for xx = 1, MAP do
    for yy = 1, MAP do
      if gint("Ｍ", a, "maptt", xx, yy) ~= 0 or gint("Ｍ", a, "mapnn", xx, yy) ~= 0 then
        for _, f in ipairs({ "maptt", "maptz", "maptv", "mapnn" }) do set("Ｍ", a, f, xx, yy, 0) end
        n = n + 1
      end
    end
  end
  return n
end

function mod_rooms.forget(no, a)
  local ok, rec = pcall(call, "ＱＭ固有番号記憶", no, a, -1)
  if not ok or not mod_rooms.gone(rec) then return false end
  call("ＱＭ固有番号記憶", no, a, 0)
  local t0 = rq.time_ms()
  local n = mod_rooms.clear(a)
  set("Ｍ", a, "初登録", 0)
  local id = id_at(no)
  local def = id and defs[id]
  logf("rq.quests.define (%s) %s: area %d: the save's room %d is made by no mod now; the area loaded as at its first entry, its objects placed again (cells cleared: %d, in %d ms)",
    def and def.mod or "?", tostring(id), a, rec, n, rq.time_ms() - t0)
  return true
end

hook("ＱＭ登録", { before = function(h)
  local no = gint("◆iiq")
  -- 2.74.0: a link's exit sends the party to its area; another entry drops a move that waits
  if ways.taken then ways.redirect(h, no) elseif ways.want and not ways.moving then ways.drop("the party entered an area first") end
  local a = h.args[1]
  if int(a) and a >= 1 and a <= GRID and mod_no(no) then mod_rooms.forget(no, a) end
end })

local function enter_area(def, id, no, a)
  local m = def.map
  -- 2.74.0: the floor the party is on (kept beside the save on a map of floors)
  local fl = ways.floor_now(id, def)
  local F = m.floors[fl]
  local ar = F.areas[a]
  local what = string.format("rq.quests.define (%s) %s: %sarea %d", def.mod, id, m.multi and ("floor " .. fl .. ", ") or "", a)
  if not ar then
    -- An area the map does not have (a save from another version of the mod): the start's
    -- settings, a drawn room and the way back.
    local s = F.areas[F.start]
    ar = setmetatable({ exits = CAME_FROM[gint("◆キャラ位置")] or "", enemies = 0, chests = 0, traps = 0,
      feats = 0, objects = {}, setup = false }, { __index = s })
    logf("%s is not on the map; a drawn room with the way back", what)
  end
  area_settings(m, ar, what)
  local first = gint("Ｍ", a, "初登録") == 0
  local base = TILESET[ar.tileset]
  local mapno = 0
  if F.areas[a] and type(ar.room) == "string" then
    local r = mod_rooms.by_id[ar.room]
    if r then mapno = r.no else logf("%s: no room %s now; a drawn room", what, ar.room) end
  elseif F.areas[a] then
    mapno = ar.fixed or (ar.room and base and base[1] + ar.room) or 0
  end
  local e = ar.exits
  local function bit(l) return e:find(l, 1, true) and 1 or 0 end
  call("ＭＡＰ読み込み", a, mapno, bit("N"), bit("S"), bit("E"), bit("W"), ar.enemies, ar.chests, ar.traps, ar.feats)
  if first then
    for i, o in ipairs(ar.objects) do
      local fine, why = pcall(place_object, o, a, what .. ": objects[" .. i .. "]")
      if not fine then
        rethrow_title(why)
        logf("%s: objects[%d]: %s", what, i, tostring(why))
      end
    end
  end
  if ar.setup then
    local ctx = { quest = no, id = id, area = a, row = (a - 1) // 4 + 1, col = (a - 1) % 4 + 1, first = first,
      room = priv.room_of(gint("◆ＭＡＰ番号")), floor = fl }
    local fine, why = pcall(ar.setup, ctx)
    if not fine then
      rethrow_title(why)
      logf("%s: setup: %s", what, tostring(why))
    end
  end
  return 0
end

-- ---- Moment 8: the prologue, the rooms kept, the first area ----

-- The rooms drawn are kept in the quest's entry (Ｑ[no].Ｍ固有番号記憶) as the game keeps its own; a
-- new shape of the map (an area's tileset, room or exits) draws them anew. The shape is kept in the
-- loader's part of rq.savedata, by the quest's id.
local function keep_rooms(def, id, no)
  local ok, all = pcall(priv.as_mod, SAVE_MOD, function() return rq.savedata.get(SAVE_KEY) end)
  if not ok or type(all) ~= "table" then all = {} end
  if all[id] == def.map.sig then return end
  call("Ｑ初期化／エリア情報", no)
  ways.forget_floors(id) -- 2.74.0: the other floors' rooms drawn with it
  all[id] = def.map.sig
  local fine, err = pcall(priv.as_mod, SAVE_MOD, function() rq.savedata.set(SAVE_KEY, all) end)
  if not fine then logf("rq.quests.define %s: keeping the map's shape: %s", id, tostring(err)) end
end

local function start_map(def, id, no, run_quest)
  if def.run then
    local r = run_quest(def, id, no)
    if r then return r end
  end
  keep_rooms(def, id, no)
  ways.floor_begin(no, id, def) -- 2.74.0: the run starts on the first floor
  local ok, err = pcall(call, "ＱＭ登録", def.map.start)
  if not ok then
    rethrow_title(err)
    logf("rq.quests.define (%s) %s: entering the map: %s; the quest is given up", def.mod, id, tostring(err))
    return RESULT.abandon
  end
  return 0
end

map_moment = function(def, id, no, moment, area, fg, run_quest)
  if moment == 8 then return start_map(def, id, no, run_quest) end
  if moment == 7 then return enter_area(def, id, no, area) end
  -- Moment 9: a mod's objects never reach here (the hook on クエスト処理 answers them), and a mod's
  -- map has no events of the game's. The rest gets the game's own answer, with its party lines
  -- after new areas held back when chatter is false (the count they wait on; the rules it keeps
  -- after a fight or a warp still run).
  if fg == 4 then return 0 end
  if not def.map.chatter and fg == 5 then set("◆ＢＭＡＰ新規読み込み回数", 0) end
  return call("割り込み２", fg)
end

-- ---- Links, stairs and rq.dungeon.go (2.74.0) ----

-- The party's arrival by each exit (◆キャラ位置 as 転移処理 sets it and ＭＡＰ読み込み reads it: the
-- cell beside the exit, facing in; 0 is the room's start), the exits by the game's warp number
-- (ＭＤ情報番号), and the faces.
ways.ARRIVE = { N = 10, S = 11, E = 12, W = 13 }
ways.SIDE = { [1] = "N", [2] = "E", [3] = "S", [4] = "W" }
ways.FACE = { north = 1, east = 2, south = 3, west = 4 }

-- Where the party arrives in an area: "start" (the default), an exit's letter, or a cell
-- { x, z, face } (face "south" by default), checked and copied; nil and why not.
function ways.check_at(v, at)
  if v == nil or v == "start" then return "start" end
  if type(v) == "string" and STEP[v] then return v end
  if type(v) == "table" then
    for k in pairs(v) do
      if k ~= "x" and k ~= "z" and k ~= "face" and k ~= 1 and k ~= 2 then return nil, at .. " has no field " .. tostring(k) end
    end
    local x, z, face = v.x or v[1], v.z or v[2], v.face or "south"
    if not ways.FACE[face] then return nil, at .. '.face must be "north", "east", "south" or "west"' end
    if whole(x, 0, MAP - 1) and whole(z, 0, MAP - 1) then return { x = x, z = z, face = face } end
  end
  return nil, at .. ' must be "start", an exit ("N", "S", "E" or "W") or a cell { x, z, face } of 0 to ' .. (MAP - 1)
end

-- A place's name in define's errors: its area, and its floor on a map of floors.
function ways.at_area(f, a, multi)
  if multi then return string.format(".floors[%d].areas[%d]", f, a) end
  return string.format(".areas[%d]", a)
end

-- A way's floor and area: the floor 1 to 16 (nil: the area's own), the area 1 to 16 (nil with a
-- floor: that floor's start, filled by ways.resolve); nil or why not.
function ways.check_place(t, at)
  if t.floor ~= nil and not whole(t.floor, 1, ways.FLOORS_MAX) then
    return at .. ".floor must be a floor, 1 to " .. ways.FLOORS_MAX
  end
  if (t.area ~= nil or t.floor == nil) and not whole(t.area, 1, GRID) then
    return at .. ".area must be an area, 1 to 16"
  end
  return nil
end

-- Stairs' to, { area, at, floor }, checked and copied; nil and why not.
function ways.check_to(t, at)
  if type(t) ~= "table" then return nil, at .. " must be a table { area, at } (and floor, to another floor)" end
  for k in pairs(t) do
    if k ~= "area" and k ~= "at" and k ~= "floor" then return nil, at .. " has no field " .. tostring(k) end
  end
  local why = ways.check_place(t, at)
  if why then return nil, why end
  local arrive
  arrive, why = ways.check_at(t.at, at .. ".at")
  if not arrive then return nil, why end
  return { area = t.area, at = arrive, floor = t.floor }
end

function ways.copy_to(to)
  local at = to.at
  if type(at) == "table" then at = { x = at.x, z = at.z, face = at.face } end
  return { area = to.area, at = at, floor = to.floor }
end

-- An area's links checked and copied: each on one of its exits (exits, as the area gives them), to
-- an area, arriving by an exit (by default the one opposite, as the game's warps arrive) or on its
-- start; nil for none, or nil and why not.
function ways.norm_links(t, exits, at)
  if t == nil then return nil end
  if type(t) ~= "table" then return nil, at .. '.links must be a table of exits, such as { E = { area = 11, at = "N" } }' end
  local out = {}
  for side, l in pairs(t) do
    local where = at .. ".links." .. tostring(side)
    if not STEP[side] then return nil, at .. ".links: " .. tostring(side) .. " is not an exit (N, S, E or W)" end
    if not exits:find(side, 1, true) then return nil, where .. ": the area has no " .. side .. " exit (its exits)" end
    if type(l) ~= "table" then return nil, where .. " must be a table { area, at }" end
    for k in pairs(l) do
      if k ~= "area" and k ~= "at" and k ~= "floor" then return nil, where .. " has no field " .. tostring(k) end
    end
    local why = ways.check_place(l, where)
    if why then return nil, why end
    local arrive = l.at
    if arrive == nil then arrive = BACK[side] end
    if arrive ~= "start" and not STEP[arrive] then
      return nil, where .. '.at must be "start" or an exit ("N", "S", "E" or "W")'
    end
    out[side] = { area = l.area, at = arrive, floor = l.floor }
  end
  return next(out) and out or nil
end

-- The ways that name a floor and no area (links, stairs' to) given that floor's start; nil or why
-- not (a floor the map does not have).
function ways.resolve(floors, multi)
  local function fill(t, f, at)
    if t.area ~= nil then return nil end
    local T = floors[t.floor]
    if not T then return string.format("%s: floor %d is not on the map (it has %d)", at, t.floor, #floors) end
    t.area = T.start
    return nil
  end
  for f, F in ipairs(floors) do
    for a = 1, GRID do
      local ar = F.areas[a]
      if ar then
        local at = ways.at_area(f, a, multi)
        for _, side in ipairs({ "N", "S", "E", "W" }) do
          local l = ar.links and ar.links[side]
          local why = l and fill(l, f, at .. ".links." .. side)
          if why then return why end
        end
        for i, o in ipairs(ar.objects) do
          local why = o.kind == "stairs" and fill(o.to, f, string.format("%s.objects[%d].to", at, i))
          if why then return why end
        end
      end
    end
  end
  return nil
end

-- A way into area to of floor tf: the floor and the area on the map, and an exit to arrive by among
-- its exits; nil or why not.
function ways.check_arrival(floors, tf, to, arrive, at, multi)
  local F = floors[tf]
  if not F then return string.format("%s: floor %d is not on the map (it has %d)", at, tf, #floors) end
  local other = F.areas[to]
  if not other then
    if multi then return string.format("%s: area %d is not on floor %d", at, to, tf) end
    return string.format("%s: area %d is not on the map", at, to)
  end
  if STEP[arrive] and not other.exits:find(arrive, 1, true) then
    if multi then return string.format("%s: floor %d's area %d has no %s exit to arrive by", at, tf, to, arrive) end
    return string.format("%s: area %d has no %s exit to arrive by", at, to, arrive)
  end
  return nil
end

-- The link on floor f's area a's exit side: its area on the map, and when it arrives by an exit,
-- that exit a link back (each link named from both sides, as a plain exit has the way back).
function ways.check_link(floors, f, a, side, link, multi)
  local at = ways.at_area(f, a, multi) .. ".links." .. side
  local tf = link.floor or f
  local why = ways.check_arrival(floors, tf, link.area, link.at, at, multi)
  if why then return why end
  if link.at == "start" then return nil end
  local links = floors[tf].areas[link.area].links
  local back = links and links[link.at]
  if not back or back.area ~= a or back.at ~= side or (back.floor or tf) ~= f then
    if tf ~= f then
      return string.format('%s: floor %d\'s area %d\'s %s exit must be the link back, { floor = %d, area = %d, at = "%s" } (or arrive at "start")',
        at, tf, link.area, link.at, f, a, side)
    end
    return string.format('%s: area %d\'s %s exit must be the link back, { area = %d, at = "%s" } (or arrive at "start")',
      at, link.area, link.at, a, side)
  end
  return nil
end

function ways.arrival_text(at)
  if at == "start" then return "on its start" end
  if type(at) == "table" then return string.format("on cell %d,%d facing %s", at.x, at.z, at.face) end
  return "by its " .. at .. " exit"
end

-- An area in the log: with its floor on a map of floors.
function ways.area_text(def, f, a)
  if def and def.map and def.map.multi then return string.format("floor %d's area %d", f, a) end
  return "area " .. a
end

-- A move asked for: the one waiting gives way to stairs (a second rq.dungeon.go is refused).
function ways.ask(w)
  local old = ways.want
  if old then logf("rq.dungeon.go (%s): the move to area %d gives way to %s's, to area %d", old.mod, old.area, w.by, w.area) end
  ways.want = w
end

function ways.drop(why)
  local w = ways.want
  ways.want = nil
  logf("rq.dungeon.go (%s): the move to area %d dropped: %s", w.mod, w.area, why)
end

-- A stairs' function: the move, after its object is put back (イベント処理's hook).
function ways.stairs_step(to, mod, id)
  return function()
    ways.ask({ area = to.area, floor = to.floor, at = to.at, by = "stairs", mod = mod, no = gint("◆iiq"), id = id })
  end
end

-- A link's exit: a before hook on 転移処理 notes the exit the party touched on an area with links
-- (ＭＤ情報番号: 1 north, 2 east, 3 south, 4 west) for the hook on ＱＭ登録, which sends the party to
-- the link's area; the note goes after the warp (a closed warp, ◆転移禁止, registers no area).
-- Placed by the first map with a link: 転移処理 runs once a warp.
function ways.hook_links()
  if ways.links_hooked then return end
  ways.links_hooked = true
  hook("転移処理", {
    before = function(h)
      ways.taken = nil
      local no = gint("◆iiq")
      local id = mod_no(no) and id_at(no)
      local def = id and defs[id]
      local a = gint("◆ＢＭＡＰ")
      local f = ways.floor_now(id, def)
      local ar = def and def.map and def.map.floors[f].areas[a]
      if not ar or not ar.links then return end
      local ok, dir = pcall(call, "ＭＤ情報番号", h.args[1], h.args[2])
      local side = ok and ways.SIDE[dir]
      local link = side and ar.links[side]
      if link then
        ways.taken = { from = a, floor = f, dir = dir, side = side, link = link, mod = def.mod, id = id, t0 = rq.time_ms() }
      end
    end,
    after = function() ways.taken = nil end,
  })
end

-- In ＱＭ登録, before it runs: the link's area in place of the grid's neighbour with its arrival,
-- and the passage the game marked on the area map cleared (it draws passages between neighbours
-- only, so a link draws none).
function ways.redirect(h, no)
  local t = ways.taken
  ways.taken = nil
  local l = t.link
  local def, tf = defs[t.id], l.floor or t.floor
  h.args[1] = l.area
  set("◆キャラ位置", ways.ARRIVE[l.at] or 0)
  -- on the floor left, before its state is kept
  local ok, err = pcall(call, "Ｑエリア表示", no, t.from, t.dir, 0)
  if not ok then logf("rq.quests.define (%s) %s: the area map's passage: %s", t.mod, t.id, tostring(err)) end
  if tf ~= t.floor then ways.swap(no, t.id, def, tf) end
  logf("rq.quests.define (%s) %s: %s's %s exit is a link: to %s, %s", t.mod, t.id, ways.area_text(def, t.floor, t.from),
    t.side, ways.area_text(def, tf, l.area), ways.arrival_text(l.at))
end

-- The move, as the game's 転移処理 moves the party through an exit, with its arrival: the jingle,
-- the area registered (an exit's cell or the start; a cell once the area is loaded, on its floor),
-- the map shown, then the map's moment after a warp (the party's lines after new areas). What that
-- moment returns.
function ways.move(w)
  local t0 = rq.time_ms()
  local from, at = gint("◆ＢＭＡＰ"), w.at
  local def = defs[w.id]
  local ff = ways.floor_now(w.id, def)
  local tf = w.floor or ff
  set("◆キャラ位置", ways.ARRIVE[at] or 0)
  call("Ｒ８ジングル", 458, false)
  if tf ~= ff then ways.swap(w.no, w.id, def, tf) end
  ways.moving = true
  local ok, err = pcall(call, "ＱＭ登録", w.area)
  ways.moving = false
  if not ok then
    rethrow_title(err)
    logf("rq.dungeon.go (%s): entering area %d: %s", w.mod, w.area, tostring(err))
  end
  local where = ways.arrival_text(at)
  if type(at) == "table" then
    local free, why = mod_rooms.cell_free(at.x, at.z, w.area)
    if free then
      call("Ｒ８キャラ配置", at.x + 1, MAP - at.z, ways.FACE[at.face])
    else
      where = string.format("on its start (cell %d,%d is not free floor: %s)", at.x, at.z, why)
    end
  end
  call("Ｒ８マップ表示", -1, -1, -1, -1)
  logf("rq.dungeon.go (%s): %s, from %s to %s, %s, in %d ms", w.mod, w.by, ways.area_text(def, ff, from),
    ways.area_text(def, tf, w.area), where, rq.time_ms() - t0)
  local r = call("クエスト処理", 9, 0, 5)
  return int(r) and r or 0
end

-- In イベント処理's hook, after the object's function and its put-back: the move asked for there,
-- unless the function's result ends the quest. The result for クエスト処理(9, number, 4).
function ways.after_object(r)
  local w = ways.want
  if w.no ~= gint("◆iiq") then
    ways.drop("the quest is not the one it was asked on")
    return r
  end
  ways.want = nil
  if r ~= 0 then
    logf("rq.dungeon.go (%s): the move to area %d dropped: the object's function ended the quest", w.mod, w.area)
    return r
  end
  return ways.move(w)
end

-- rq.dungeon.go from a job: the map hands over at its next look at the input with none, as for a
-- fight or a touch (T_Map@checkInput answers 2, T_Map@exec 13, which マップ制御_実行 passes on), and
-- the move runs in place of the game's Ｔマップ割り込み, the quest ended as there when the moment
-- after it says so. Placed by the first call from a job: each look at the input then costs a test.
function ways.hook_hand_over()
  if ways.hand_hooked then return end
  ways.hand_hooked = true
  hook("T_Map@checkInput", { after = function(h)
    local w = ways.want
    if not w or ways.object or h.result ~= 0 then return end
    if w.no ~= gint("◆iiq") then
      ways.drop("the quest is not the one it was asked on")
      return
    end
    w.handed = true
    h.result = 2
  end })
  hook("T_Map@exec", { after = function(h)
    local w = ways.want
    if w and w.handed then h.result = 13 end
  end })
  hook("Ｔマップ割り込み", { before = function(h)
    local w = ways.want
    if not w or not w.handed then return end
    ways.want = nil
    local r = ways.move(w)
    if r ~= 0 then
      call("クエスト終了処理", r)
      call("Ｒ８リザルト画面", r)
      set("◆iiq", 0)
      h.skip, h.result = true, 1
      return
    end
    h.skip, h.result = true, 0
  end })
end

function dungeon.go(area, opts)
  local name = "rq.dungeon.go"
  if area ~= nil and not int(area) then error(name .. ": area must be a whole number, 1 to 16", 2) end
  if opts ~= nil and type(opts) ~= "table" then error(name .. ": opts must be a table", 2) end
  opts = opts or {}
  for k in pairs(opts) do
    if k ~= "at" and k ~= "floor" then error(name .. ": opts has no field " .. tostring(k), 2) end
  end
  if opts.floor ~= nil and not int(opts.floor) then error(name .. ": floor must be a whole number", 2) end
  if area == nil and opts.floor == nil then
    error(name .. ": area must be a whole number, 1 to 16 (or nil with a floor: that floor's start)", 2)
  end
  local no = gint("◆iiq")
  local id = mod_no(no) and id_at(no)
  local def = id and defs[id]
  if not def or not def.map or gint("◆ＭＡＰ実装") ~= 1 then
    error(name .. ": only on the map of a quest rq.quests.define made", 2)
  end
  local m = def.map
  local tf = opts.floor or ways.floor_now(id, def)
  if not m.floors[tf] then error(string.format("%s: floor %d is not on the map (it has %d)", name, tf, #m.floors), 2) end
  if area == nil then area = m.floors[tf].start end
  local at, why = ways.check_at(opts.at, name .. ": at")
  if not at then error(why, 2) end
  why = ways.check_arrival(m.floors, tf, area, at, name, m.multi)
  if why then error(why, 2) end
  if ways.want then error(string.format("%s: a move to area %d waits already", name, ways.want.area), 2) end
  local w = { area = area, floor = tf, at = at, by = "rq.dungeon.go", mod = mod_id(), no = no, id = id }
  if ways.object then
    ways.want = w
  elseif dungeon.exploring() then
    ways.hook_hand_over()
    ways.want = w
  else
    error(name .. ": only from a map object's function, or while the party explores the map", 2)
  end
end

-- ---- Floors (2.74.0) ----

-- A map of floors (rq.QuestMap.floors): each floor 16 areas of its own on the grid, and the game holds
-- one floor's. The others' are kept beside the save, in the loader's part of rq.savedata (written with
-- each save and suspend save, back with each load), by the quest's id: quest_floor the floor the
-- party is on (none for the first), quest_floors each other floor's state, swapped with the game's
-- on a move to another floor (ways.swap, before ＱＭ登録 enters the area). A floor's state is what the
-- quest's entry keeps across runs (Ｑ[no].Ｍ固有番号記憶, Ｍ汎用番号記憶, Ｍ通し番号記憶: the rooms
-- drawn; エリア表示: the area map) and what the run keeps of the areas visited (Ｍ[area].初登録 and
-- the cells of their objects).
ways.FLOORS_MAX = 16
ways.FLOOR_SETTINGS = { "tileset", "name", "gold", "loot", "music", "background", "groups" }
ways.FLOOR_FIELD = { areas = true, start = true, tileset = true, name = true, gold = true, loot = true, music = true,
  background = true, groups = true }
ways.FLOOR_KEY, ways.STASH_KEY = "quest_floor", "quest_floors"
ways.CELL = { "maptt", "maptz", "maptv", "mapnn" }

function ways.saved(key)
  local ok, v = pcall(priv.as_mod, SAVE_MOD, function() return rq.savedata.get(key) end)
  if ok and type(v) == "table" then return v end
  return {}
end

function ways.save(key, v)
  if next(v) == nil then v = nil end
  local ok, err = pcall(priv.as_mod, SAVE_MOD, function() rq.savedata.set(key, v) end)
  if not ok then logf("rq.quests.define: keeping the floors beside the save: %s", tostring(err)) end
end

-- The floor the party is on: 1 on a map of one floor (nothing read).
function ways.floor_now(id, def)
  if not def or not def.map or #def.map.floors < 2 then return 1 end
  local f = ways.saved(ways.FLOOR_KEY)[id]
  return int(f) and def.map.floors[f] and f or 1
end

function ways.set_floor(id, f)
  local all = ways.saved(ways.FLOOR_KEY)
  all[id] = f ~= 1 and f or nil
  ways.save(ways.FLOOR_KEY, all)
end

-- The floor the game holds, read: the entry's rooms (three numbers an area) and area map (five), and
-- each area visited with its cells (x, y, code, number, rank, flag: the flag is set with the code, so
-- a cell with no code is empty); and how many objects.
function ways.read_floor(no)
  local st, n = { rooms = {}, shown = {}, run = {} }, 0
  local r, s = st.rooms, st.shown
  for a = 1, GRID do
    r[#r + 1] = gint("Ｑ", no, "Ｍ固有番号記憶", a)
    r[#r + 1] = gint("Ｑ", no, "Ｍ汎用番号記憶", a)
    r[#r + 1] = gint("Ｑ", no, "Ｍ通し番号記憶", a)
    for d = 0, 4 do s[#s + 1] = gint("Ｑ", no, "エリア表示", a, d) end
    local first = gint("Ｍ", a, "初登録")
    if first ~= 0 then
      local c = {}
      local ok, err = pcall(function()
        for xx = 1, MAP do
          for yy = 1, MAP do
            local tt = g("Ｍ", a, "maptt", xx, yy)
            if tt ~= 0 then
              local i = #c
              c[i + 1], c[i + 2], c[i + 3] = xx, yy, tt
              c[i + 4], c[i + 5], c[i + 6] = g("Ｍ", a, "maptz", xx, yy), g("Ｍ", a, "maptv", xx, yy), g("Ｍ", a, "mapnn", xx, yy)
            end
          end
        end
      end)
      if not ok then logf("rq.quests.define: reading area %d's objects: %s", a, tostring(err)) end
      n = n + #c // 6
      st.run[tostring(a)] = { first = first, cells = #c > 0 and c or nil }
    end
  end
  return st, n
end

-- The game's areas visited emptied (their cells and first entries), as at a run's start.
function ways.clear_floor(st)
  for k, v in pairs(st.run) do
    local a, c = tonumber(k), v.cells or {}
    for i = 1, #c, 6 do
      for _, f in ipairs(ways.CELL) do set("Ｍ", a, f, c[i], c[i + 1], 0) end
    end
    set("Ｍ", a, "初登録", 0)
  end
end

-- A floor's state written into the game (nil: a floor not entered yet, nothing drawn or visited);
-- how many areas visited and objects.
function ways.write_floor(no, st)
  local r, s = st and st.rooms or {}, st and st.shown or {}
  for a = 1, GRID do
    local i = (a - 1) * 3
    set("Ｑ", no, "Ｍ固有番号記憶", a, r[i + 1] or 0)
    set("Ｑ", no, "Ｍ汎用番号記憶", a, r[i + 2] or 0)
    set("Ｑ", no, "Ｍ通し番号記憶", a, r[i + 3] or 0)
    for d = 0, 4 do set("Ｑ", no, "エリア表示", a, d, s[(a - 1) * 5 + d + 1] or 0) end
  end
  local areas, n = 0, 0
  for k, v in pairs(st and st.run or {}) do
    local a, c = tonumber(k), v.cells or {}
    set("Ｍ", a, "初登録", v.first)
    for i = 1, #c, 6 do
      for j, f in ipairs(ways.CELL) do set("Ｍ", a, f, c[i], c[i + 1], c[i + 1 + j]) end
    end
    areas, n = areas + 1, n + #c // 6
  end
  return areas, n
end

function ways.count(t)
  local n = 0
  for _ in pairs(t) do n = n + 1 end
  return n
end

-- To floor to of the quest's map, before ＱＭ登録 enters its area: the floor the game holds kept
-- beside the save, and floor to's put in its place.
function ways.swap(no, id, def, to)
  local from = ways.floor_now(id, def)
  if from == to then return end
  local t0 = rq.time_ms()
  local stash = ways.saved(ways.STASH_KEY)
  local mine = stash[id] or {}
  local cur, kept = ways.read_floor(no)
  ways.clear_floor(cur)
  local areas, back = ways.write_floor(no, mine[tostring(to)])
  mine[tostring(from)], mine[tostring(to)] = cur, nil
  stash[id] = mine
  ways.save(ways.STASH_KEY, stash)
  ways.set_floor(id, to)
  logf("rq.quests.define (%s) %s: from floor %d to floor %d: floor %d kept beside the save (%d areas visited, %d objects), floor %d back (%d areas visited, %d objects), in %d ms",
    def.mod, id, from, to, from, ways.count(cur.run), kept, to, areas, back, rq.time_ms() - t0)
end

-- A run's start on a map of floors (the game has emptied its areas, Ｍ, for the run): the last run's
-- areas visited and objects dropped from the floors kept, and the first floor put back when the last
-- run ended on another (its rooms drawn and area map kept across runs, as the game keeps them).
function ways.floor_begin(no, id, def)
  if #def.map.floors < 2 then return end
  local stash = ways.saved(ways.STASH_KEY)
  local mine = stash[id]
  local now = ways.floor_now(id, def)
  if not mine and now == 1 then return end
  mine = mine or {}
  for _, st in pairs(mine) do st.run = nil end
  if now ~= 1 then
    local cur = ways.read_floor(no)
    cur.run = nil
    ways.write_floor(no, mine["1"])
    mine[tostring(now)], mine["1"] = cur, nil
    ways.set_floor(id, 1)
    logf("rq.quests.define (%s) %s: the run starts on floor 1; floor %d, where the last one ended, kept beside the save",
      def.mod, id, now)
  end
  stash[id] = next(mine) and mine or nil
  ways.save(ways.STASH_KEY, stash)
end

-- The floors kept for a quest forgotten (its map's shape changed: its rooms are drawn anew).
function ways.forget_floors(id)
  for _, key in ipairs({ ways.FLOOR_KEY, ways.STASH_KEY }) do
    local all = ways.saved(key)
    if all[id] ~= nil then
      all[id] = nil
      ways.save(key, all)
    end
  end
end

-- The floor of a mod's quest's map the party is on (1 on a map of one floor), nil on the game's
-- quests: rq.dungeon.info's, on_map's and on_area's floor (dungeon.lua).
priv.floor_of = function(q)
  local id = mod_no(q) and id_at(q)
  local def = id and defs[id]
  if not def or not def.map then return nil end
  return ways.floor_now(id, def)
end

-- rqmod-ctl playroom's quest (lua/playroom.lua) at its end: its definition forgotten and its number
-- freed (the entry as Ｑ初期化 leaves it, so free_no finds it again), so nothing of it stays in the
-- save. memory_only at a return to the title, where the next load brings the game's entries. Its
-- number, or nil.
priv.quest_forget = function(id, memory_only)
  local n = no_cache[id] and no_of(id)
  if defs[id] then
    defs[id] = nil
    for i, v in ipairs(def_list) do
      if v == id then
        table.remove(def_list, i)
        break
      end
    end
  end
  no_cache[id] = nil
  if n and not memory_only then
    call("Ｑ初期化", n)
    ways.forget_floors(id)
  end
  return n
end

-- The world transfer starts the mods' quests anew (transfer, above, empties their entries): the
-- floors kept go with them. Placed at the loader's start, as a quest's mod may be gone.
hook("ワールド切り替え処理", { after = function()
  for _, key in ipairs({ ways.FLOOR_KEY, ways.STASH_KEY }) do
    if next(ways.saved(key)) ~= nil then ways.save(key, {}) end
  end
end })

-- ---- A save on a mod's map whose mod is gone ----

-- Placed at the loader's start: with no mod defining the quest, no hook of a mod's would run. The
-- first time the map hands over to the quest (a fight, a touch, the menu key) it ends as with the
-- escape device, the quest storage's items kept.
hook("Ｔマップ割り込み", { before = function(h)
  local no = gint("◆iiq")
  if not mod_no(no) or gint("◆ＭＡＰ実装") ~= 1 then return end
  local id = id_at(no)
  if not id then return end
  local def = defs[id]
  if def and def.map then return end
  logf("rq.quests: quest %d (%s): on a map no loaded mod defines; it ends as with the escape device", no, id)
  call("クエスト終了処理", RESULT.escape)
  call("Ｒ８リザルト画面", RESULT.escape)
  set("◆iiq", 0)
  h.skip, h.result = true, 1
end })

-- ---- A suspend save on a room no mod makes now (2.74.0) ----

-- Placed at the loader's start, as the room's mod may be gone. The game's Resume loads the save's map
-- by its number and puts back its cells, its objects and the party (マップ制御_復元); a number with no
-- row in the map table has no model to load. On a quest a loaded mod's map defines, the area is
-- entered again as at its first entry (ＱＭ登録, its record forgotten by the hook above): the room its map names now,
-- or a stock room drawn by its exits, the party on the start, its objects placed again. With no map
-- for it (the room's mod gone, so the quest's call refused), the Cave's stock room 201 with the party
-- on its start and none of the area's objects (they lay on the gone room's floor), and the quest ends
-- at the map's first hand-over, as on any map whose mod is gone.
hook("マップ制御_復元", { before = function(h)
  local n = gint("g_sMapBackup", "m_anData", 0)
  if not mod_rooms.gone(n) then return end
  local no, a = gint("◆iiq"), gint("◆ＢＭＡＰ")
  local id = mod_no(no) and id_at(no) or nil
  local def = id and defs[id]
  call("マップ_退避クリア")
  if def and def.map and a >= 1 and a <= GRID then
    local what = string.format("rq.quests.define (%s) %s: area %d", def.mod, id, a)
    logf("%s: the suspend save is on room %d, which no mod makes now; the area entered again", what, n)
    set("◆キャラ位置", 0)
    call("ＱＭ登録", a)
  else
    -- the cells the area keeps lie on the gone room's floor, not the stand-in's: none placed
    local stand = TILESET[1][1] + 201
    local t0 = rq.time_ms()
    local cleared = a >= 1 and a <= GRID and mod_rooms.clear(a) or 0
    logf("rq.quests: quest %d (%s): the suspend save is on room %d, which no mod makes now; the Cave's stock room %d in its place, with none of the area's objects (cells cleared: %d, in %d ms)",
      no, tostring(id), n, stand, cleared, rq.time_ms() - t0)
    set("◆ＭＡＰ番号", stand)
    call("Ｒ８マップロード", stand, 0, true, false)
    call("Ｒ８キャラ配置", 27, 25, 3)
  end
  call("Ｒ８マップ表示", -1, -1, -1, -1)
  h.skip, h.result = true, true
end })
