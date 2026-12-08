-- rq.monster (loader 2.36.0):
--   rq.monster.get(no)              a monster's data, as the game's list has it
--   rq.monster.edit(no, patch)      changes a monster each time the game builds it
--   rq.monster.on_create(fn)        each enemy a fight builds, and the familiar
-- New monsters and enemy groups (loader 2.40.0):
--   rq.monster.define(def)          a monster of a mod's own on a game monster's data, its number
--                                   1000 + an FNV-1a hash of its id; its capture and drops
--   rq.monster.group(def)           an enemy group of a mod's own (rq.encounters.set_groups and
--                                   rq.battle.start's group are in basics.lua)
--   rq.monster.models(), model(def) the model table, and a game model at another scale (the table
--                                   is C: hll/MonsterInfo.c, through the private table); since
--                                   2.64.0 with textures of its own (modloader_texture.c), and the
--                                   game's attack effects and hit wait read for its base; since
--                                   2.73.0 from a mod's glTF file (modloader_model.c)
--   rq.dungeon.figure(def), rq.chara.figure(chara, def)   the party's figure on a quest's map from a
--                                   mod's file, everyone's or a character's (2.73.0)
--   rq.monster.model's effects      a model's own attack effects, a row of the game's effect table
--                                   (2.76.0)
--
-- Built only on public calls: rq.ain.call, global, set_global, hook and stack.
--   Ｃ敵登録(iic, no)        the list: one if per monster, each calling Ｃ敵登録１, then ＣＬＶ and
--                           敵台詞登録 (the lines, Ｃ台詞 2 to 5). A number with no block builds nothing.
--   Ｃ敵登録１(44 args)      iic, no, model, name, boss, race, type, HP, speed, attack, defense, magic,
--                           magic defense, hit, evasion, crit, impact, resist, weak element, the five
--                           resistances, then five times (skill, text, motion, chance). It applies
--                           the world's tiers (random), race 60 and ◆敵強化率, then writes the slot.
--   Callers of Ｃ敵登録: ＰＴＢ登録 (a fight's enemies, slots 1 to 5), Ｔ戦闘前初期化 (the familiar,
--   slot 10), Ｃログ情報 (the familiar, for a log line), モンスター固有番号文字列 (a name, slot 1).
--   Ｃカスタム登録(iic, no, name)   the game's build by name; the Data-less Ghost for an unknown name
--   ■Ｍ／撃破数, ■Ｍ／弱点把握(no, aa, how)   the kills and the weak point known, 501 each: 0 past 500
--   雑魚セット生成(placed)    draws the fight's group (◆戦闘グループ) from ◆エンカウント中身[1..5] and
--                           its line-up (◆前回エンカウント乱数, 6 for a placed enemy one time in 3);
--                           each group's block sets the EXP and the rank (FA[3]) and calls ＰＴＢ登録
--   エンカウント中身登録(a1..a5)   an area's groups; 戦闘グループ文字列(no) a group's name for the log
--   Ｔ特殊行動(user, target, skill)   the capture (skills 166, 451, 531): the chance, then
--                           確率演算(chance) && no item yet && Ｉクエスト倉庫は満杯ですか？() == 0, then the
--                           item and CG from the monster number; 捕獲／文字列(item) the scene's text
-- The slots: enemies 1 to 5, the familiar 10, the roster from 20; the game never names 6 to 9,
-- so get builds in 9.
local rq, priv = ...
local call, hook, global, set_global = rq.ain.call, rq.ain.hook, rq.ain.global, rq.ain.set_global

local monster = {}
rq.monster = monster

local SPARE = 9
local FAMILIAR = 10
local INT_MAX = 2147483647
local MOD_FIRST = 1000 -- a mod's monsters and groups: its `no`, else 1000 + hash % 9000
local MOD_LAST = 9999
local CAPTURE_SKILLS = { [166] = true, [451] = true, [531] = true }

local function int(v)
  return math.type(v) == "integer"
end

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local logged = {}
local function log_once(key, fmt, ...)
  if logged[key] then return end
  logged[key] = true
  logf(fmt, ...)
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or "?"
end

local function need_game(name)
  if not pcall(global, "◆金") then
    error(name .. ": the game is not running yet. Call it from rq.on_frame or a callback, not at the top level of a mod", 3)
  end
end

local function gint(...)
  local ok, v = pcall(global, ...)
  if ok and int(v) then return v end
  return 0
end

-- The text ids' numbers, as items and characters have them (modloader_item.c): FNV-1a.
local function fnv(s)
  local h = 2166136261
  for i = 1, #s do
    h = ((h ~ s:byte(i)) * 16777619) & 0xffffffff
  end
  return h
end

local function id_no(id)
  return MOD_FIRST + fnv(id) % 9000
end

-- A define's `no` (2.71.0): the number the mod picks, else the id's hash.
local function pick_no(who, def)
  local no = def.no
  if no == nil then return id_no(def.id) end
  if not int(no) or no < MOD_FIRST or no > MOD_LAST then
    error(string.format("%s: no is a whole number from %d to %d", who, MOD_FIRST, MOD_LAST), 3)
  end
  return no
end

local function game_monster(no)
  local ok, name = pcall(rq.ids.name, "monster", no)
  return not ok or name ~= nil
end

-- ---- The fields ----

-- Ｃ敵登録１'s arguments by field (1-based, as h.args).
local ARG = {
  model = 3, name = 4, boss = 5, race = 6, type = 7, hp = 8, spd = 9, atk = 10, def = 11, mag = 12,
  mdef = 13, hit = 14, eva = 15, crit = 16, impact = 17, resist = 18, weak_element = 19,
  fire_res = 20, ice_res = 21, thunder_res = 22, light_res = 23, dark_res = 24,
}
local NUMBERS = { "model", "race", "type", "hp", "spd", "atk", "def", "mag", "mdef", "hit", "eva",
  "crit", "impact", "resist", "weak_element", "fire_res", "ice_res", "thunder_res", "light_res",
  "dark_res" }
local SKILL0 = 25 -- skill k: id at SKILL0 + 4(k-1), then text, motion, chance
local LINES = { wait = 2, attack = 3, big = 4, support = 5 }
local LINE_KINDS = { "wait", "attack", "big", "support" }

-- The slot's own setters and getters (-1 reads), for on_create's writes.
local SLOT_FN = {
  level = "ＣＬＶ", spd = "Ｃ素早さ", atk = "Ｃ攻撃力", def = "Ｃ防御力", mag = "Ｃ魔法力",
  mdef = "Ｃ魔抵力", hit = "Ｃ命中率", eva = "Ｃ回避率", crit = "Ｃ必殺率", impact = "Ｃ衝撃率",
  resist = "Ｃ耐性率", weak_element = "Ｃ弱点属性", fire_res = "Ｃ炎耐性", ice_res = "Ｃ氷耐性",
  thunder_res = "Ｃ雷耐性", light_res = "Ｃ光耐性", dark_res = "Ｃ闇耐性",
}
local WRITABLE = { name = true, hp = true }
for k in pairs(SLOT_FN) do WRITABLE[k] = true end

local function copy(t)
  if type(t) ~= "table" then return t end
  local out = {}
  for k, v in pairs(t) do out[k] = copy(v) end
  return out
end

-- ---- A mod's monsters (2.40.0) ----

local defs = {}    -- no -> { no, id, mod, base, patch, capture }
local def_ids = {} -- id -> no

-- The data from Ｃ敵登録１'s arguments (after the edits), as get returns it.
local function data_of(a)
  local d = { no = a[2], boss = (a[ARG.boss] or 0) ~= 0, name = a[ARG.name] or "" }
  for _, k in ipairs(NUMBERS) do d[k] = a[ARG[k]] or 0 end
  local skills = {}
  for k = 1, 5 do
    local at = SKILL0 + 4 * (k - 1)
    local id = a[at] or 0
    if id ~= 0 then
      skills[#skills + 1] = { slot = k, id = id, text = a[at + 1] or "", motion = a[at + 2] or 0,
        chance = a[at + 3] or 0 }
    end
  end
  d.skills = skills
  local def = defs[d.no]
  if def then
    d.id = def.id
    d.base = def.base
  end
  return d
end

local function read_lines(iic)
  local out = {}
  for _, k in ipairs(LINE_KINDS) do
    local ok, text = pcall(call, "Ｃ台詞", iic, LINES[k], "")
    if ok and type(text) == "string" and text ~= "" then out[k] = text end
  end
  return out
end

-- ---- Edits ----

local patches = {} -- no -> { { mod, seq, patch }, ... }
local seq = 0

-- The patches of one monster in load order (rq.mod.list), then any mod not listed yet.
local function ordered(no)
  local list = patches[no]
  if not list or #list == 0 then return nil end
  local rank = {}
  local ok, ids = pcall(rq.mod.list)
  if ok and type(ids) == "table" then
    for i, id in ipairs(ids) do rank[id] = i end
  end
  local out = {}
  for i, p in ipairs(list) do out[i] = p end
  table.sort(out, function(x, y)
    local a, b = rank[x.mod] or math.huge, rank[y.mod] or math.huge
    if a ~= b then return a < b end
    return x.seq < y.seq
  end)
  return out
end

-- One patch (an edit's, or a definition's fields) on Ｃ敵登録１'s arguments.
local function apply_patch(args, patch)
  for k, at in pairs(ARG) do
    local v = patch[k]
    if v ~= nil then
      if k == "boss" then v = v and 1 or 0 end
      args[at] = v
    end
  end
  if patch.skills then
    for k = 1, 5 do
      local s = patch.skills[k]
      local at = SKILL0 + 4 * (k - 1)
      if s == false then
        args[at], args[at + 1], args[at + 2], args[at + 3] = 0, "", 1, 0
      elseif type(s) == "table" then
        if s.id ~= nil then args[at] = s.id end
        if s.text ~= nil then args[at + 1] = s.text end
        if s.motion ~= nil then args[at + 2] = s.motion end
        if s.chance ~= nil then args[at + 3] = s.chance end
      end
    end
  end
end

local function apply_args(args, no)
  local list = ordered(no)
  if not list then return end
  for _, p in ipairs(list) do apply_patch(args, p.patch) end
end

-- level and lines of one patch, written after Ｃ敵登録 (the game writes them after Ｃ敵登録１).
local function apply_after_patch(iic, patch)
  if patch.level ~= nil then call("ＣＬＶ", iic, patch.level) end
  if patch.lines then
    for _, k in ipairs(LINE_KINDS) do
      local v = patch.lines[k]
      if v == false or v == "" then
        set_global("Ｃ", iic, "台詞", LINES[k], "")
      elseif type(v) == "string" then
        call("Ｃ台詞", iic, LINES[k], v)
      end
    end
  end
end

local function apply_after(iic, no)
  local list = ordered(no)
  if not list then return end
  for _, p in ipairs(list) do apply_after_patch(iic, p.patch) end
end

-- The drops of a monster: its definition's, unless an edit's patch has drops (the last in load
-- order wins, as every field of a patch).
local function drops_of(no)
  local out = defs[no] and defs[no].patch.drops or nil
  local list = ordered(no)
  if list then
    for _, p in ipairs(list) do
      if p.patch.drops ~= nil then out = p.patch.drops end
    end
  end
  return out
end

-- ---- The hooks ----

local hooked = false
local capturing = nil   -- get: { data = ... } while it builds in the spare slot
local building = {}     -- iic -> { no, base } from Ｃ敵登録１, until Ｃ敵登録 returns
local redirect = {}     -- iic -> the definition whose base Ｃ敵登録 builds, until it returns
local create_list = {}  -- on_create callbacks: { fn, mod, seen }

-- The function that called Ｃ敵登録, from the AIN stack.
local function caller()
  local ok, st = pcall(rq.ain.stack, 8)
  if not ok or type(st) ~= "table" then return nil end
  for _, name in ipairs(st) do
    if name ~= "Ｃ敵登録" then return name end
  end
  return nil
end

local function run_create(h, ctx)
  local ok, err = pcall(h.fn, ctx)
  if ok then return end
  local text = tostring(err)
  if not h.seen[text] then
    h.seen[text] = true
    logf("rq.monster.on_create (%s): %s", h.mod, text)
  end
end

local function count(v)
  if type(v) ~= "number" or v ~= v then return nil end
  v = math.floor(v)
  if v < 0 then v = 0 elseif v > INT_MAX then v = INT_MAX end
  return math.tointeger(v)
end

-- What the enemy in the slot is now, in on_create's names.
local function slot_values(iic)
  local v = { name = call("Ｃ名前", iic, ""), hp = call("Ｃ体力最大", iic, -1) }
  for k, fn in pairs(SLOT_FN) do v[k] = call(fn, iic, -1) end
  return v
end

local function write_slot(iic, built, vals)
  if vals.name ~= built.name and vals.name ~= "" then call("Ｃ名前", iic, vals.name) end
  if vals.hp ~= built.hp then
    call("Ｃ体力最大", iic, vals.hp)
    call("Ｃ体力", iic, vals.hp)
  end
  for k, fn in pairs(SLOT_FN) do
    if vals[k] ~= built[k] then call(fn, iic, vals[k]) end
  end
end

local function fire_create(iic, no, base, familiar)
  local built = slot_values(iic)
  local vals = copy(built)
  local fields = {
    iic = iic, no = no, id = defs[no] and defs[no].id or nil, rank = familiar and 0 or iic,
    familiar = familiar, world = rq.world and rq.world.current and rq.world.current() or 0,
    boss = base.boss, fight_rank = gint("◆戦闘ランク"), group = gint("◆戦闘グループ"),
    strength = gint("◆敵強化率"),
  }
  local ctx = setmetatable({}, {
    __index = function(_, k)
      if k == "base" then return copy(base) end
      if WRITABLE[k] then return vals[k] end
      return fields[k]
    end,
    __newindex = function(_, k, v)
      if k == "name" then
        if type(v) ~= "string" or v == "" then error("rq.monster.on_create: ctx.name must be a text", 2) end
        vals.name = v
      elseif WRITABLE[k] then
        local n = count(v)
        if n == nil then error("rq.monster.on_create: ctx." .. k .. " must be a number", 2) end
        vals[k] = n
      else
        error("rq.monster.on_create: ctx." .. tostring(k) .. " cannot be written", 2)
      end
    end,
  })
  for _, h in ipairs({ table.unpack(create_list) }) do run_create(h, ctx) end
  local ok, err = pcall(write_slot, iic, built, vals)
  if not ok then logf("rq.monster.on_create: writing slot %d: %s", iic, tostring(err)) end
end

-- After Ｃ敵登録 built something in iic: the definition's and the edits' level and lines, then
-- on_create and the familiar's watch.
local function after_build(iic, b)
  local def = defs[b.no]
  if def then
    local ok, err = pcall(apply_after_patch, iic, def.patch)
    if not ok then logf("rq.monster.define: %s: %s", def.id, tostring(err)) end
  end
  local ok, err = pcall(apply_after, iic, b.no)
  if not ok then logf("rq.monster.edit: monster %d: %s", b.no, tostring(err)) end
  local okl, level = pcall(call, "ＣＬＶ", iic, -1)
  b.base.level = okl and int(level) and level or 0
  b.base.lines = read_lines(iic)
  if capturing and iic == SPARE then return end
  local watch = iic == FAMILIAR and priv.familiar_built
  if #create_list == 0 and not watch then return end
  local who = caller()
  local familiar = iic == FAMILIAR and who == "Ｔ戦闘前初期化"
  if #create_list > 0 and ((iic >= 1 and iic <= 5 and who == "ＰＴＢ登録") or familiar) then
    local ok2, err2 = pcall(fire_create, iic, b.no, b.base, familiar)
    if not ok2 then logf("rq.monster.on_create: %s", tostring(err2)) end
  end
  -- combat.lua (2.37.0): the familiar's speed as built, before the game holds it to the
  -- party's top speed, for rq.battle.familiar and on_order.
  if familiar and watch then
    local ok3, err3 = pcall(priv.familiar_built, b.no)
    if not ok3 then logf("rq.battle.familiar: %s", tostring(err3)) end
  end
end

-- Placed when monster.lua runs, so a save whose mod is gone still gets a monster for a number of
-- 1000 or more (a familiar item, a group in an area's list).
local function install()
  if hooked then return end
  hooked = true
  hook("Ｃ敵登録１", {
    before = function(h)
      local a = h.args
      local iic, no = a[1], a[2]
      if not int(iic) or not int(no) then return end
      -- A mod's monster: Ｃ敵登録 runs its base's block, which comes here with the base's number.
      local r = redirect[iic]
      if r and no == r.base then
        redirect[iic] = nil
        no = r.no
        a[2] = no
        local okd, errd = pcall(apply_patch, a, r.patch)
        if not okd then logf("rq.monster.define: %s: %s", r.id, tostring(errd)) end
      end
      local ok, err = pcall(apply_args, a, no)
      if not ok then logf("rq.monster.edit: monster %d: %s", no, tostring(err)) end
      local base = data_of(a)
      if capturing and iic == SPARE then
        capturing.data = base
        h.skip = true -- no world tier drawn, nothing written
      end
      building[iic] = { no = no, base = base }
    end,
  })
  hook("Ｃ敵登録", {
    before = function(h)
      local iic, no = h.args[1], h.args[2]
      if not int(iic) then return end
      building[iic] = nil
      redirect[iic] = nil
      local def = int(no) and defs[no]
      if def then
        redirect[iic] = def
        h.args[2] = def.base
      end
    end,
    after = function(h)
      local iic = h.args[1]
      if not int(iic) then return end
      local r = redirect[iic]
      redirect[iic] = nil
      local b = building[iic]
      building[iic] = nil
      local no = r and r.no or h.args[2]
      if not b and int(no) and no >= MOD_FIRST and not defs[no] and not (capturing and iic == SPARE) then
        -- A mod's number with no definition (its mod is gone): the game's Data-less Ghost.
        log_once("ghost" .. no, "rq.monster: no monster %d (a mod's that is not loaded?); built as the Data-less Ghost", no)
        local ok, err = pcall(call, "Ｃカスタム登録", iic, no, "")
        if not ok then logf("rq.monster: monster %d: %s", no, tostring(err)) end
        b = building[iic]
        building[iic] = nil
      end
      if not b then return end -- nothing built
      after_build(iic, b)
    end,
  })
end

-- ---- The calls ----

local function check_no(no, name)
  if not int(no) or no < 1 then error(name .. ": the monster number must be a whole number, 1 or more", 3) end
end

-- A number, or a defined monster's text id.
local function resolve(v, name)
  if type(v) == "string" then
    local no = def_ids[v]
    if not no then error(name .. ": no monster with the id " .. v, 3) end
    return no
  end
  check_no(v, name)
  return v
end

-- The kills and the weak point known (2.40.0), through the game's own accessors; a mod's monster's
-- are answered from the save (hook_kills).
local function kept(no)
  local okk, kills = pcall(call, "■Ｍ／撃破数", no, 0, "")
  local okw, weak = pcall(call, "■Ｍ／弱点把握", no, 0, "")
  return okk and int(kills) and kills or 0, okw and weak == 1
end

function monster.get(no)
  no = resolve(no, "rq.monster.get")
  need_game("rq.monster.get")
  install()
  local cap = { data = nil }
  pcall(call, "Ｃ初期化", SPARE)
  capturing = cap
  local ok, err = pcall(call, "Ｃ敵登録", SPARE, no)
  capturing = nil
  pcall(call, "Ｃ初期化", SPARE)
  building[SPARE] = nil
  redirect[SPARE] = nil
  if not ok then error("rq.monster.get: " .. tostring(err), 2) end
  if not cap.data then return nil end
  local d = copy(cap.data)
  d.kills, d.weak_known = kept(no)
  return d
end

local FIELDS = { level = "number", name = "string", boss = "boolean", skills = "table", lines = "table",
  drops = "table" }
for _, k in ipairs(NUMBERS) do FIELDS[k] = "number" end
local MAX_DROPS = 8

local function check_item_ref(v)
  return (int(v) and v > 0) or (type(v) == "string" and v ~= "")
end

-- who: the error's start, "rq.monster.edit: monster 12" or "rq.monster.define: mymod:x".
local function check_patch(who, patch)
  local function bad(fmt, ...)
    error(string.format(who .. ": " .. fmt, ...), 4)
  end
  for k, v in pairs(patch) do
    local want = FIELDS[k]
    if not want then bad("no field %s", tostring(k)) end
    if want == "number" then
      if not int(v) or v < 0 then bad("%s must be a whole number, 0 or more", k) end
    elseif type(v) ~= want then
      bad("%s must be a %s", k, want == "string" and "text" or want == "boolean" and "true or false" or "table")
    end
  end
  if patch.name == "" then bad("name cannot be empty") end
  if patch.skills then
    for k, s in pairs(patch.skills) do
      if not int(k) or k < 1 or k > 5 then bad("skills: a position from 1 to 5, not %s", tostring(k)) end
      if s ~= false and type(s) ~= "table" then bad("skills[%d] must be a table or false", k) end
      if type(s) == "table" then
        for f, v in pairs(s) do
          if f == "text" then
            if type(v) ~= "string" then bad("skills[%d].text must be a text", k) end
          elseif f == "id" or f == "motion" or f == "chance" then
            if not int(v) or v < 0 then bad("skills[%d].%s must be a whole number, 0 or more", k, f) end
          else
            bad("skills[%d] has no field %s", k, tostring(f))
          end
        end
      end
    end
  end
  if patch.lines then
    for k, v in pairs(patch.lines) do
      if not LINES[k] then bad("lines: no kind %s (wait, attack, big, support)", tostring(k)) end
      if v ~= false and type(v) ~= "string" then bad("lines.%s must be a text or false", k) end
    end
  end
  if patch.drops then
    local n = #patch.drops
    if n > MAX_DROPS then bad("drops: at most %d", MAX_DROPS) end
    for k, d in pairs(patch.drops) do
      if not int(k) or k < 1 or k > n then bad("drops must be a list") end
      if type(d) ~= "table" then bad("drops[%d] must be a table", k) end
      for f in pairs(d) do
        if f ~= "item" and f ~= "chance" then bad("drops[%d] has no field %s", k, tostring(f)) end
      end
      if not check_item_ref(d.item) then bad("drops[%d].item must be an item number or a text id", k) end
      if not int(d.chance) or d.chance < 1 or d.chance > 100 then bad("drops[%d].chance must be a whole number from 1 to 100", k) end
    end
  end
end

local drops_hooked = false
local install_drops -- below

function monster.edit(no, patch)
  no = resolve(no, "rq.monster.edit")
  if not defs[no] then
    local okn, known = pcall(rq.ids.name, "monster", no)
    if okn and known == nil then
      error("rq.monster.edit: no monster number " .. no, 2)
    end
  end
  if patch ~= nil and type(patch) ~= "table" then
    error("rq.monster.edit: the patch must be a table, or nil to remove it", 2)
  end
  if patch then check_patch("rq.monster.edit: monster " .. no, patch) end
  local mod = mod_id()
  local list = patches[no] or {}
  patches[no] = list
  for i = #list, 1, -1 do
    if list[i].mod == mod then table.remove(list, i) end
  end
  if patch then
    seq = seq + 1
    list[#list + 1] = { mod = mod, seq = seq, patch = copy(patch) }
    install()
    if patch.drops then install_drops() end
  end
end

function monster.on_create(fn)
  if type(fn) ~= "function" then error("rq.monster.on_create: expected a function", 2) end
  local h = { fn = fn, mod = mod_id(), seen = {} }
  create_list[#create_list + 1] = h
  install()
  return function()
    for i, x in ipairs(create_list) do
      if x == h then table.remove(create_list, i) return end
    end
  end
end

-- ---- The kills and weak points of a mod's monsters, in the save (2.40.0) ----
--
-- The loader's own part of rq.savedata (as_mod), by the monster's id: { kills = n, weak = 0 or 1 }.

local SAVE_MOD, SAVE_KEY = "rq:loader", "monsters"

local function saved_all()
  local ok, all = pcall(priv.as_mod, SAVE_MOD, function() return rq.savedata.get(SAVE_KEY) end)
  if ok and type(all) == "table" then return all end
  return {}
end

local function saved(id, field)
  local r = saved_all()[id]
  local v = type(r) == "table" and r[field] or 0
  return int(v) and v or 0
end

local function save(id, field, v)
  local all = saved_all()
  local r = type(all[id]) == "table" and all[id] or {}
  r[field] = v
  all[id] = r
  local ok, err = pcall(priv.as_mod, SAVE_MOD, function() rq.savedata.set(SAVE_KEY, all) end)
  if not ok then log_once("save" .. tostring(err), "rq.monster: keeping %s's %s: %s", id, field, tostring(err)) end
end

local kills_hooked = false
local function hook_kills()
  if kills_hooked then return end
  kills_hooked = true
  for _, spec in ipairs({ { "■Ｍ／撃破数", "kills" }, { "■Ｍ／弱点把握", "weak" } }) do
    hook(spec[1], { before = function(h)
      local no = h.args[1]
      local def = int(no) and defs[no]
      if not def then return end
      h.skip = true
      local aa, how = h.args[2], h.args[3]
      local now = saved(def.id, spec[2])
      if aa == 0 then
        h.result = now
        return
      end
      if how == "加算" then now = now + aa else now = aa end
      save(def.id, spec[2], now)
      h.result = 0
    end })
  end
end

-- ---- Items by number or text id ----

local function item_no(v)
  if int(v) then return v end
  local no = id_no(v)
  local ok, id = pcall(rq.item.id_of, no)
  if ok and id == v then return no end
  return nil
end

local function item_exists(no)
  local ok, info = pcall(rq.item.info, no)
  return ok and info ~= nil
end

-- ---- The capture (2.40.0) ----
--
-- In Ｔ特殊行動 the capture asks Ｉクエスト倉庫は満杯ですか？ twice: in the chance's rules, then in the
-- test after 確率演算(chance) and "no item yet". At the second, after a roll that succeeded, a mod's
-- monster gets its item and CG, which the game's table (by monster number) then leaves alone.

local capture_items = {} -- item number -> the scene's text
local cap = nil          -- { target, stage, rolled } while a capture skill runs
local capture_hooked = false

-- Whether the hooked function (name) was called by Ｔ特殊行動 itself.
local function in_capture_skill(name)
  local ok, st = pcall(rq.ain.stack, 4)
  if not ok or type(st) ~= "table" then return false end
  for _, f in ipairs(st) do
    if f ~= name then return f == "Ｔ特殊行動" end
  end
  return false
end

local function hook_capture()
  if capture_hooked then return end
  capture_hooked = true
  hook("Ｔ特殊行動", {
    before = function(h)
      cap = CAPTURE_SKILLS[h.args[3]] and { target = h.args[2], stage = 0 } or nil
    end,
    after = function() cap = nil end,
  })
  hook("確率演算", { after = function(h)
    if cap and cap.stage == 1 and in_capture_skill("確率演算") then cap.rolled = h.result == true end
  end })
  hook("Ｉクエスト倉庫は満杯ですか？", { after = function(h)
    if not cap or not in_capture_skill("Ｉクエスト倉庫は満杯ですか？") then return end
    if cap.stage == 0 then
      cap.stage = 1
      return
    end
    if cap.stage ~= 1 or cap.rolled == nil then return end
    cap.stage = 2
    if cap.rolled ~= true or h.result ~= 0 or gint("◆戦闘後アイテム取得") ~= 0 then return end
    local okn, no = pcall(call, "Ｃ番号", cap.target, -1)
    local def = okn and int(no) and defs[no]
    if not def or not def.capture then return end
    local c = def.capture
    local item = item_no(c.item)
    if not item or not item_exists(item) then
      log_once("capture" .. def.id, "rq.monster: %s's capture item %s is not defined; the monster escapes", def.id, tostring(c.item))
      return
    end
    capture_items[item] = c.text
    set_global("◆戦闘後アイテム取得", item)
    set_global("◆戦闘後アイテム取得／女の子", c.cg)
  end })
  hook("捕獲／文字列", { before = function(h)
    local text = capture_items[h.args[1]]
    if text then
      h.skip = true
      h.result = text
    end
  end })
end

-- ---- Drops (2.40.0) ----
--
-- Before every mod's rq.battle.on_end (priv.on_end_first): after a won fight with no item yet and
-- room in the quest storage, each enemy down, in rank order, rolls its drops through the game's
-- 確率演算; the first that rolls is the fight's one item.

local function roll_drops(ctx)
  if ctx.result ~= 1 then return end
  if gint("◆戦闘後アイテム取得") ~= 0 then return end
  local okf, full = pcall(call, "Ｉクエスト倉庫は満杯ですか？")
  if not okf or full ~= 0 then return end
  for _, iic in ipairs(ctx.enemies or {}) do
    local okn, no = pcall(call, "Ｃ番号", iic, -1)
    local oks, state = pcall(call, "Ｃ状態変化", iic, -1)
    if okn and oks and int(no) and state == 3 then
      local list = drops_of(no)
      for _, d in ipairs(list or {}) do
        local item = item_no(d.item)
        if not item or not item_exists(item) then
          log_once("drop" .. tostring(d.item), "rq.monster: monster %d's drop %s is not an item", no, tostring(d.item))
        else
          local okr, hit = pcall(call, "確率演算", d.chance)
          if okr and hit == true then
            set_global("◆戦闘後アイテム取得", item)
            return
          end
        end
      end
    end
  end
end

install_drops = function()
  if drops_hooked then return end
  drops_hooked = true
  priv.on_end_first(function(ctx)
    local ok, err = pcall(roll_drops, ctx)
    if not ok then log_once("drops" .. tostring(err), "rq.monster: drops: %s", tostring(err)) end
  end)
end

-- ---- define ----

local CAPTURE_FIELDS = { item = true, cg = true, text = true }

local function check_capture(who, c)
  local function bad(fmt, ...) error(string.format(who .. ": " .. fmt, ...), 4) end
  if type(c) ~= "table" then bad("capture must be a table") end
  for k in pairs(c) do
    if not CAPTURE_FIELDS[k] then bad("capture has no field %s", tostring(k)) end
  end
  if not check_item_ref(c.item) then bad("capture.item must be an item number or a text id") end
  if c.cg ~= nil and not (int(c.cg) and c.cg > 0) then bad("capture.cg must be a CG number") end
  if c.text ~= nil and type(c.text) ~= "string" then bad("capture.text must be a text") end
  return { item = c.item, cg = c.cg or 0, text = c.text or "" }
end

local DEF_ONLY = { id = true, no = true, base = true, capture = true }

function monster.define(def)
  if type(def) ~= "table" then error("rq.monster.define: expected a table", 2) end
  local id = def.id
  if type(id) ~= "string" or id == "" then error("rq.monster.define: id must be a text", 2) end
  local who = "rq.monster.define: " .. id
  local base = def.base
  if not int(base) or base < 1 or base >= MOD_FIRST or not game_monster(base) then
    error(who .. ": base must be a monster number of the game's list", 2)
  end
  local patch = {}
  for k, v in pairs(def) do
    if not DEF_ONLY[k] then patch[k] = v end
  end
  check_patch(who, patch)
  local capture = def.capture ~= nil and check_capture(who, def.capture) or nil
  local no = pick_no(who, def)
  local mod = mod_id()
  local old = defs[no]
  if old and old.id ~= id then
    error(string.format("rq.monster.define: %s (mod %s) and %s (mod %s) have the same number %d; give one a no of its own",
      id, mod, old.id, old.mod, no), 2)
  end
  local was = def_ids[id] and defs[def_ids[id]]
  if was and was.mod ~= mod then error(string.format("%s: defined by %s", who, was.mod), 2) end
  if was and was.no ~= no then defs[was.no] = nil end
  defs[no] = { no = no, id = id, mod = mod, base = base, patch = copy(patch), capture = capture }
  def_ids[id] = no
  install()
  hook_kills()
  if capture then hook_capture() end
  if patch.drops then install_drops() end
  return no
end

-- ---- Groups (2.40.0) ----

-- The game's groups: a block in 雑魚セット生成 for each number from 2 to 135 but 71 and 72.
local function game_group(no)
  return int(no) and no >= 2 and no <= 135 and no ~= 71 and no ~= 72
end

local groups = {}    -- no -> { no, id, mod, name, exp, rank, lineups }
local group_ids = {} -- id -> no
local groups_hooked = false

-- A group's line-up for ra (1 to 6): the mod's line-ups in turn, its ranks as numbers. A mod
-- monster's text id is kept until the line-up is drawn (2.71.0), so a group may name a monster
-- defined after it, with a no of its own.
local function lineup(r, ra)
  local l = r.lineups[(ra - 1) % #r.lineups + 1]
  local out = {}
  for k = 1, 5 do
    local v = l[k]
    if type(v) == "string" then v = def_ids[v] or id_no(v) end
    out[k] = v
  end
  return out
end

-- An area's groups of 1000 or more that no mod defined (a save whose mod is gone) become the area's
-- first game group, else group 135, as 雑魚セット生成 does for an area with none.
local function fix_area_groups()
  if gint("◆ランダムエンカウント有無") <= 0 then return end
  local list, first = {}, nil
  for i = 1, 5 do
    list[i] = gint("◆エンカウント中身", i)
    if list[i] > 0 and list[i] < MOD_FIRST and not first then first = list[i] end
  end
  for i = 1, 5 do
    local v = list[i]
    if v >= MOD_FIRST and not groups[v] then
      local to = first or 135
      log_once("group" .. v, "rq.monster: no group %d (a mod's that is not loaded?); group %d drawn in its place", v, to)
      pcall(set_global, "◆エンカウント中身", i, to)
    end
  end
end

local function build_group(placed)
  local r = groups[gint("◆戦闘グループ")]
  if not r then return end
  local ra = gint("◆前回エンカウント乱数")
  if ra < 1 or ra > 5 then ra = 1 end
  if placed == 1 then
    local ok, v = pcall(call, "RAND", 3)
    if ok and v == 1 then ra = 6 end
  end
  local m = lineup(r, ra)
  local world = gint("◆ワールド")
  set_global("FA", 3, r.rank + (world >= 2 and (world - 1) * 2 or 0))
  call("ＰＴＢ登録", r.exp, m[1], m[2], m[3], m[4], m[5])
end

local function hook_groups()
  if groups_hooked then return end
  groups_hooked = true
  hook("雑魚セット生成", {
    before = function()
      local ok, err = pcall(fix_area_groups)
      if not ok then log_once("fix" .. tostring(err), "rq.monster: groups: %s", tostring(err)) end
    end,
    after = function(h)
      local ok, err = pcall(build_group, h.args[1])
      if not ok then logf("rq.monster: group %d: %s", gint("◆戦闘グループ"), tostring(err)) end
    end,
  })
  hook("戦闘グループ文字列", { before = function(h)
    local r = groups[h.args[1]]
    if r then
      h.skip = true
      h.result = r.name
    end
  end })
end

local GROUP_FIELDS = { id = true, no = true, name = true, exp = true, rank = true, lineups = true }

-- A line-up's rank: a monster number (0 or false for none) or a mod monster's text id.
local function lineup_monster(who, v, i, k)
  if v == nil or v == false or v == 0 then return 0 end
  if type(v) == "string" and v ~= "" then return def_ids[v] or v end
  if int(v) and v >= 1 then
    if v < MOD_FIRST and not game_monster(v) then
      error(string.format("%s: lineups[%d][%d]: no monster number %d", who, i, k, v), 4)
    end
    return v
  end
  error(string.format("%s: lineups[%d][%d] must be a monster number or text id, or 0", who, i, k), 4)
end

local function check_group(who, def)
  local function bad(fmt, ...) error(string.format(who .. ": " .. fmt, ...), 4) end
  for k in pairs(def) do
    if not GROUP_FIELDS[k] then bad("no field %s", tostring(k)) end
  end
  if def.name ~= nil and (type(def.name) ~= "string" or def.name == "") then bad("name must be a text") end
  if def.exp ~= nil and (not int(def.exp) or def.exp < 0) then bad("exp must be a whole number, 0 or more") end
  if def.rank ~= nil and (not int(def.rank) or def.rank < 0) then bad("rank must be a whole number, 0 or more") end
  local lu = def.lineups
  if type(lu) ~= "table" or #lu < 1 or #lu > 6 then bad("lineups must be a list of 1 to 6 line-ups") end
  local out = {}
  for i = 1, #lu do
    local l = lu[i]
    if type(l) ~= "table" then bad("lineups[%d] must be a list of up to 5 monsters", i) end
    for k in pairs(l) do
      if not int(k) or k < 1 or k > 5 then bad("lineups[%d]: a rank from 1 to 5, not %s", i, tostring(k)) end
    end
    local m, any = {}, false
    for k = 1, 5 do
      m[k] = lineup_monster(who, l[k], i, k)
      if m[k] ~= 0 then any = true end
    end
    if not any then bad("lineups[%d] has no monster", i) end
    out[i] = m
  end
  for k in pairs(lu) do
    if not int(k) or k < 1 or k > #lu then bad("lineups must be a list") end
  end
  return out
end

function monster.group(def)
  if type(def) ~= "table" then error("rq.monster.group: expected a table", 2) end
  local id = def.id
  if type(id) ~= "string" or id == "" then error("rq.monster.group: id must be a text", 2) end
  local who = "rq.monster.group: " .. id
  local lineups = check_group(who, def)
  local no = pick_no(who, def)
  local mod = mod_id()
  local old = groups[no]
  if old and old.id ~= id then
    error(string.format("rq.monster.group: %s (mod %s) and %s (mod %s) have the same number %d; give one a no of its own",
      id, mod, old.id, old.mod, no), 2)
  end
  local was = group_ids[id] and groups[group_ids[id]]
  if was and was.mod ~= mod then error(string.format("%s: defined by %s", who, was.mod), 2) end
  if was and was.no ~= no then groups[was.no] = nil end
  groups[no] = { no = no, id = id, mod = mod, name = def.name or id, exp = def.exp or 10, rank = def.rank or 0,
    lineups = lineups }
  group_ids[id] = no
  hook_groups()
  return no
end

-- For rq.encounters.set_groups (basics.lua): a game group or a mod's, by number or id.
priv.group_check = function(v)
  if type(v) == "string" then
    local no = group_ids[v]
    if no then return no end
    return nil, "no group with the id " .. v
  end
  if game_group(v) or (int(v) and groups[v]) then return v end
  return nil, "no group " .. tostring(v)
end

-- For rq.battle.start's group (basics.lua): a mod's group, its EXP and a line-up drawn as the game
-- draws one (not the last one again).
priv.group_pick = function(v)
  local no = type(v) == "string" and group_ids[v] or v
  local r = int(no) and groups[no]
  if not r then return nil end
  local ra = call("RAND", 5)
  local last = gint("◆前回エンカウント乱数")
  if ra == last then ra = call("RAND", 5) end
  set_global("◆前回エンカウント乱数", ra)
  return copy(lineup(r, ra)), r.exp, r.no
end

-- ---- Models (2.40.0) ----

local MODEL0 = 100000
local models_made = {} -- id -> { slot, mod, no, textures }
local nmodels = 0
local base_of = {} -- a mod's model number -> its base's (2.64.0)
-- A model's own attack effects (2.76.0), defined with the effect table's hook below.
local check_effects, effects_set, effects_listed, effect_rows
-- A figure copied from a mod's model shows that model made again (2.80.0), defined with the figure.
local figures_follow

local function model_table()
  local n, file = priv.models_count()
  if not n then error("the game's model table cannot be read", 3) end
  return n, file
end

function monster.models()
  local n, file = model_table()
  local by_index = {}
  for id, m in pairs(models_made) do by_index[m.no - MODEL0] = id end
  local rows = effect_rows() -- the game's effect table by model number (2.76.0), {} before it is made
  local out = {}
  for i = 0, n - 1 do
    local name, poly, scale, x, y, z, motions = priv.model_info(i)
    if name then
      local id = i >= file and by_index[i] or nil
      local made = id and models_made[id]
      out[#out + 1] = { model = MODEL0 + i, name = name, poly = poly, scale = scale, x = x, y = y, z = z,
        motions = motions, id = id, textures = made and made.textures and copy(made.textures) or nil,
        file = made and made.file or nil, animations = made and made.animations or nil,
        figure = made and made.figure or nil, figure_model = made and made.figure and made.model or nil,
        hit = made and (type(made.hit) == "table" and copy(made.hit) or made.hit) or nil,
        effects = effects_listed(MODEL0 + i, made, rows) }
    end
  end
  return out
end

local MODEL_FIELDS = { id = true, base = true, scale = true, x = true, y = true, z = true, textures = true,
  file = true, animations = true, motions = true, hit = true, effects = true }

-- 2.73.0: the moments of a fight a file's animations play, the game's motion for each, and the name
-- the game gives that motion's file (the default animation's name). 2.89.0: walk, the walk a figure
-- made from this model plays on a quest's map (rq.dungeon.figure's model), kept as motion 5, which
-- no fight plays.
local MOMENTS = { "idle", "attack", "big_attack", "damage", "walk" }
local MOMENT_MOTION = { idle = 0, attack = 1, big_attack = 2, damage = 4, walk = 5 }
local MOMENT_NAME = { idle = "taiki", attack = "kougeki", big_attack = "daikougeki", damage = "damage",
  walk = "aruki" }
local hit_of = {} -- a mod's model number -> { attack, big_attack } in percent (2.73.0)

local function check_hit(who, v)
  if v == nil then return nil end
  local function pct(x, what)
    if not int(x) or x < 0 or x > 100 then error(who .. ": " .. what .. " must be a whole number from 0 to 100", 4) end
    return x
  end
  if type(v) ~= "table" then
    if type(v) ~= "number" then error(who .. ": hit must be a number or a table", 3) end
    local p = pct(v, "hit")
    return { attack = p, big_attack = p }
  end
  for k in pairs(v) do
    if k ~= "attack" and k ~= "big_attack" then error(who .. ": hit: no moment " .. tostring(k), 3) end
  end
  return { attack = v.attack ~= nil and pct(v.attack, "hit.attack") or nil,
    big_attack = v.big_attack ~= nil and pct(v.big_attack, "hit.big_attack") or nil }
end

local MONSTER_KIND = { moments = MOMENTS, motion = MOMENT_MOTION, name = MOMENT_NAME,
  needed = { "idle", "attack", "damage" } }
-- An animations file on a game model (2.73.0): any moment, the base's own motions playing the rest.
local MOVES_KIND = { moments = MOMENTS, motion = MOMENT_MOTION, name = MOMENT_NAME, needed = {} }

-- The file's animation for each moment (by the game's motion number), from motions or the default;
-- nil and the error's text for a name the file lacks or a needed moment with none. got is
-- model_file_stage's table; kind a monster's moments, or the figure's (2.73.0).
local function pick_motions(who, file, got, motions, kind)
  kind = kind or MONSTER_KIND
  local has = #got.animations > 0 and table.concat(got.animations, ", ") or "none"
  local pick = {}
  for _, m in ipairs(kind.moments) do
    local want = motions and motions[m]
    local at
    if want ~= nil then
      for i, name in ipairs(got.animations) do
        if name == want then at = i break end
      end
      if not at then
        return nil, string.format('%s: %s: motions.%s: the file has no animation "%s" (it has: %s)', who, file, m,
          want, has)
      end
    else
      at = got.defaults[m]
    end
    pick[kind.motion[m]] = at
  end
  for _, m in ipairs(kind.needed) do
    if not pick[kind.motion[m]] then
      return nil, string.format('%s: %s: no animation plays %s: name one "%s" (or ending in "_%s"), or give motions.%s'
        .. " (the file has: %s)", who, file, m, kind.name[m], kind.name[m], m, has)
    end
  end
  return pick
end

function monster.model(def)
  if type(def) ~= "table" then error("rq.monster.model: expected a table", 2) end
  local id = def.id
  if type(id) ~= "string" or id == "" then error("rq.monster.model: id must be a text", 2) end
  local who = "rq.monster.model: " .. id
  for k in pairs(def) do
    if not MODEL_FIELDS[k] then error(who .. ": no field " .. tostring(k), 2) end
  end
  local n, file_count = model_table()
  local base = def.base
  if not int(base) or base < MODEL0 or base >= MODEL0 + file_count then
    error(string.format("%s: base must be a game model, %d to %d", who, MODEL0, MODEL0 + file_count - 1), 2)
  end
  local name, _, scale, x, y, z = priv.model_info(base - MODEL0)
  if not name then error(who .. ": no model " .. base, 2) end
  for _, k in ipairs({ "scale", "x", "y", "z" }) do
    local v = def[k]
    if v ~= nil and (type(v) ~= "number" or v ~= v or v == math.huge or v == -math.huge) then
      error(who .. ": " .. k .. " must be a number", 2)
    end
  end
  if def.scale ~= nil and (def.scale <= 0 or def.scale > 50) then error(who .. ": scale must be above 0, at most 50", 2) end
  local tex = def.textures
  if tex ~= nil and type(tex) ~= "table" then error(who .. ": textures must be a table", 2) end
  local file = def.file
  if file ~= nil and (type(file) ~= "string" or file == "") then error(who .. ": file must be a text", 2) end
  if file and tex ~= nil then error(who .. ": textures with file: the file has its own pictures", 2) end
  local anims = def.animations
  if anims ~= nil and (type(anims) ~= "string" or anims == "") then error(who .. ": animations must be a text", 2) end
  if file and anims then error(who .. ": animations with file: the file has its own animations", 2) end
  local motions = def.motions
  if motions ~= nil then
    if not file and not anims then error(who .. ": motions needs a file or animations", 2) end
    if type(motions) ~= "table" then error(who .. ": motions must be a table", 2) end
    for k, v in pairs(motions) do
      if not MOMENT_MOTION[k] then error(who .. ": motions: no moment " .. tostring(k), 2) end
      if type(v) ~= "string" then error(who .. ": motions." .. k .. " must be a text", 2) end
    end
  end
  local hit = check_hit(who, def.hit)
  local effects = check_effects(who, def.effects)
  local mod = mod_id()
  local old = models_made[id]
  if old and old.mod ~= mod then error(string.format("%s: made by %s", who, old.mod), 2) end
  if old and old.figure then error(who .. ": the id of a figure (rq.dungeon.figure, rq.chara.figure)", 2) end
  -- Every texture is checked before the model is made or changed: a refused table changes nothing.
  local staged, err = priv.textures_stage(base - MODEL0, tex, who, old and old.no or 0)
  if not staged then error(err, 2) end
  local at
  if file then
    -- The file is read and checked now (2.73.0): a refused one changes nothing.
    local got, ferr = priv.model_file_stage(file, who)
    if not got then error(ferr, 2) end
    local pick, perr = pick_motions(who, file, got, motions)
    if not pick then
      priv.model_file_unstage()
      error(perr, 2)
    end
    at = priv.model_file_commit(old and old.slot or -1, base - MODEL0, def.scale or 1, def.x or 0, def.y or 0,
      def.z or 0, pick, who)
  elseif anims then
    -- The animations file is read and checked against the base's skeleton now (2.73.0): a refused
    -- one changes nothing. The moments it does not play are the base's.
    local got, ferr = priv.model_moves_stage(anims, base - MODEL0, who)
    if not got then error(ferr, 2) end
    local pick, perr = pick_motions(who, anims, got, motions, MOVES_KIND)
    if pick and not next(pick) then
      pick, perr = nil, string.format('%s: %s: no animation plays a moment of a fight or the walk: name one "taiki", '
        .. '"kougeki", "daikougeki", "damage" or "aruki" (or ending in "_" and one of them), or give motions (the file '
        .. 'has: %s)', who, anims,
        #got.animations > 0 and table.concat(got.animations, ", ") or "none")
    end
    if not pick then
      priv.model_moves_unstage()
      error(perr, 2)
    end
    at = priv.model_moves_commit(old and old.slot or -1, base - MODEL0, def.scale or scale, def.x or x,
      def.y or y, def.z or z, staged > 0, pick, who)
  else
    at = priv.model_derive(old and old.slot or -1, base - MODEL0, def.scale or scale, def.x or x,
      def.y or y, def.z or z, staged > 0)
  end
  if not at then error(who .. ": the model cannot be made", 2) end
  if not old then
    old = { slot = nmodels, mod = mod }
    nmodels = nmodels + 1
    models_made[id] = old
  end
  if old.file and not file then priv.model_file_drop(MODEL0 + at) end
  if old.animations and not anims then priv.model_moves_drop(MODEL0 + at) end
  old.no = MODEL0 + at
  old.textures = staged > 0 and copy(tex) or nil
  old.file = file
  old.animations = anims
  old.hit = type(def.hit) == "table" and copy(def.hit) or def.hit
  base_of[old.no] = base
  hit_of[old.no] = hit
  effects_set(old.no, effects)
  priv.textures_commit(old.no, id)
  figures_follow(id)
  return old.no
end

-- ---- The party's figure on a quest's map (2.73.0) ----
-- The game makes the figure as a map loads (キャラ_作成 calls ３Ｄキャラ_作成(200, ...)) and changes
-- it with ３Ｄキャラ_変更(no), no from キャラ_ポリゴン番号: 200 (主人公, Rance) for marker 0, 216 and 215
-- for the story's markers 1 and 2 (Kawanakajima). キャラ_マーカー answers 0 for any number but those
-- three, so a suspend save keeps marker 0 under a mod's figure and its Resume asks for 200 again.
-- A figure is a model of the table on 200 (the slots of rq.monster.model), motion 0 the file's idle
-- and 1 its walk; 200 is answered with the figure of the party's leader (rq.chara.figure), else
-- everyone's (rq.dungeon.figure). On a map a change shows at a pass of the map's loop where the
-- figure stands still (T_Map@checkInput, outside the game's UPDATE, as the game's own marker change
-- runs), the leader read four times a second there. The hooks are placed by the first call.
-- A figure may also be a game model or a mod's model (2.80.0): an entry copied whole from it
-- (priv.model_derive_figure), its motion 1 the model's walk, or its idle when it has none (only the
-- game's figures 200, 215 and 216 walk), copied again in C when that mod's model is made again.
-- 2.89.0: a mod's model with a walk (motions.walk, motion 5) walks with it.
local FIGURE = 200
local FIGURE_FIELDS = { id = true, file = true, model = true, motions = true, scale = true }
local FIGURE_KIND = { moments = { "idle", "walk" }, motion = { idle = 0, walk = 1 },
  name = { idle = "taiki", walk = "aruki" }, needed = { "idle", "walk" } }
local fig = {
  all = nil,       -- everyone's figure: its id
  by_chara = {},   -- a character number -> its figure's id
  index = {},      -- the table's index of every figure made -> true
  hooked = false,
  dirty = false,   -- look at the shown figure at the next pass
  reload = nil,    -- the index whose file changed: made again although it is shown
  next_look = 0,   -- rq.time_ms() of the next look at the leader
}

-- The table's index the map should show, and the figure's id (nil for the game's).
local function figure_wanted()
  local id
  if next(fig.by_chara) then
    for _, iic in ipairs(rq.party.get()) do
      if iic ~= 0 then
        local no = rq.chara.number(iic)
        id = no and fig.by_chara[no]
        break
      end
    end
  end
  id = id or fig.all
  local m = id and models_made[id]
  if not m then return FIGURE end
  return m.no - MODEL0, id
end

local function figure_look()
  local now = rq.time_ms()
  if not fig.dirty and now < fig.next_look then return end
  fig.next_look = now + 250
  local cur = call("３Ｄキャラ_番号")
  -- none, a story marker, or a number a mod asked for itself: the game's to keep
  if cur ~= FIGURE and not fig.index[cur] then fig.dirty = false return end
  local want, id = figure_wanted()
  if want == cur and fig.reload ~= cur then fig.dirty = false return end
  if not call("３Ｄキャラ_停止中") then fig.dirty = true return end -- its step ends first
  fig.dirty, fig.reload = false, nil
  local t0 = rq.debug.stats().time_ms
  local ok, err = pcall(call, "３Ｄキャラ_変更", want)
  if not ok then
    logf("rq.dungeon.figure: the map's figure: %s", tostring(err))
    return
  end
  logf("figure: the map shows %s in %.1f ms", id and string.format("model %d (%s)", MODEL0 + want, id)
    or "the game's figure", rq.debug.stats().time_ms - t0)
end

-- The figures copied from the mod's model id, which C has copied again: shown again at once.
figures_follow = function(id)
  for _, m in pairs(models_made) do
    if m.figure and m.model == id then
      fig.reload, fig.dirty = m.no - MODEL0, true
    end
  end
end

local function figure_hooks()
  if fig.hooked then return end
  fig.hooked = true
  local function swap(h)
    if h.args[1] ~= FIGURE then return end
    local want = figure_wanted()
    h.args[1] = want
    if fig.reload == want then fig.reload = nil end -- made from its new file now
  end
  hook("３Ｄキャラ_作成", { before = swap })
  hook("３Ｄキャラ_変更", { before = swap })
  hook("T_Map@checkInput", { before = figure_look })
end

-- Sets the figure at a place ("all", or a character number) from def, or takes it away (nil).
-- Errors point at the mod's call (level 3).
local function set_figure(who, place, def)
  local mod = mod_id()
  local held = place == "all" and fig.all or fig.by_chara[place]
  local owner = held and models_made[held] and models_made[held].mod
  if owner and owner ~= mod then
    error(string.format("%s: %s set by %s (%s)", who, place == "all" and "everyone's figure is"
      or string.format("character %d's figure is", place), owner, held), 3)
  end
  if def == nil then
    if not held then return nil end
    if place == "all" then fig.all = nil else fig.by_chara[place] = nil end
    fig.dirty = true
    return nil
  end
  if type(def) ~= "table" then error(who .. ": expected a table or nil", 3) end
  local id = def.id
  if type(id) ~= "string" or id == "" then error(who .. ": id must be a text", 3) end
  who = who .. ": " .. id
  for k in pairs(def) do
    if not FIGURE_FIELDS[k] then error(who .. ": no field " .. tostring(k), 3) end
  end
  local file, model = def.file, def.model
  if file ~= nil and model ~= nil then error(who .. ": file or model, not both", 3) end
  if file == nil and model == nil then error(who .. ": give a file or a model", 3) end
  if file ~= nil and (type(file) ~= "string" or file == "") then error(who .. ": file must be a text", 3) end
  if model ~= nil and def.motions ~= nil then
    error(who .. ": motions with model: a model walks with its walk, or its idle", 3)
  end
  local from -- the entry a model's figure is copied from
  if type(model) == "string" then
    local m = models_made[model]
    if model == "" or not m or m.figure then
      error(string.format("%s: model: no monster's model with the id %s (make it with rq.monster.model first)", who,
        model), 3)
    end
    from = m.no - MODEL0
  elseif model ~= nil then
    local _, file_count = model_table()
    if not int(model) or model < MODEL0 or model >= MODEL0 + file_count then
      error(string.format("%s: model must be a game model, %d to %d, or the id of a monster's model (rq.monster.model)",
        who, MODEL0, MODEL0 + file_count - 1), 3)
    end
    local name, poly, _, _, _, _, count = priv.model_info(model - MODEL0)
    if not name or poly == "" or (count or 0) < 1 then
      error(string.format("%s: model %d: no game model there with an idle", who, model), 3)
    end
    from = model - MODEL0
  end
  local scale = def.scale
  if scale ~= nil then
    if type(scale) ~= "number" or scale ~= scale or scale == math.huge then error(who .. ": scale must be a number", 3) end
    if scale <= 0 or scale > 50 then error(who .. ": scale must be above 0, at most 50", 3) end
  end
  local motions = def.motions
  if motions ~= nil then
    if type(motions) ~= "table" then error(who .. ": motions must be a table", 3) end
    for k, v in pairs(motions) do
      if not FIGURE_KIND.motion[k] then error(who .. ": motions: no moment " .. tostring(k), 3) end
      if type(v) ~= "string" then error(who .. ": motions." .. k .. " must be a text", 3) end
    end
  end
  local old = models_made[id]
  if old and old.mod ~= mod then error(string.format("%s: made by %s", who, old.mod), 3) end
  if old and not old.figure then error(who .. ": the id of a monster's model (rq.monster.model)", 3) end
  local _, file_count = model_table()
  if FIGURE >= file_count then error(who .. ": the game's figure is not in the model table", 3) end
  local at
  if file then
    local got, ferr = priv.model_file_stage(file, who)
    if not got then error(ferr, 3) end
    local pick, perr = pick_motions(who, file, got, motions, FIGURE_KIND)
    if not pick then
      priv.model_file_unstage()
      error(perr, 3)
    end
    local _, _, base_scale = priv.model_info(FIGURE)
    at = priv.model_file_commit(old and old.slot or -1, FIGURE, scale or base_scale or 2, 0, 0, 0, pick, who, true)
  else
    local _, _, from_scale = priv.model_info(from)
    at = priv.model_derive_figure(old and old.slot or -1, from, scale or from_scale or 1)
  end
  if not at then error(who .. ": the model cannot be made", 3) end
  if not old then
    old = { slot = nmodels, mod = mod, figure = true }
    nmodels = nmodels + 1
    models_made[id] = old
  end
  if old.file and not file then priv.model_file_drop(MODEL0 + at) end
  old.no = MODEL0 + at
  old.file = file
  old.model = model
  fig.index[at] = true
  if place == "all" then fig.all = id else fig.by_chara[place] = id end
  fig.reload, fig.dirty = at, true
  figure_hooks()
  return old.no
end

-- (not tail calls: set_figure's errors point two calls up, at the mod)
rq.dungeon.figure = function(def)
  local no = set_figure("rq.dungeon.figure", "all", def)
  return no
end

rq.chara.figure = function(chara, def)
  local who = "rq.chara.figure"
  local no = chara
  if type(chara) == "string" then
    no = rq.chara.no(chara)
    if not no then error(string.format("%s: no character with the id %s (define it first)", who, chara), 2) end
  elseif not int(chara) or chara < 1 or chara > 9999 then
    error(who .. ": the character must be a character number, 1 to 9999, or a defined character's id", 2)
  end
  local model = set_figure(who, no, def)
  return model
end

-- The game's attack-effect table and hit wait know the game's model numbers only: a mod's model
-- reads its base's (2.64.0). The effect table's own row for the number wins (a mod may add one;
-- the table's add asks for the number itself). Placed when this file loads, before any mod's hook.
local in_search = false

-- ---- A model's own attack effects (2.76.0) ----
-- The game's effect table, g_sBattleEffectData.m_asData (93 rows written by its constructor when
-- the game starts, never saved): a model number, then for each of an attack's motions 1 to 4 the
-- name of a Flash file, Data/Flash/Monster/<name>.swf, and its kind, 0 played at the monster's place
-- (a stage of 400 by 400, 89 of the game's 96), 1 over the screen from its top left (place 11; 1024
-- by 400, the dragons' and the Ammos' big attacks). A fight looks the row up by the enemy's model
-- number at each attack (戦闘_敵エフェクト, by its skill's motion: the game's monsters' skills have
-- motions 0 to 2; the third and fourth names are read only for three of the game's monsters, by their
-- own numbers). A mod's model's own row is written through the table's add, or in place when the
-- number has one (add refuses a number it has); a call without effects sets its row's number to 0,
-- which search never finds, so the base's row answers again, and a later row is written there. The
-- table is made after the mods' init.lua ran: a row asked for before waits for the table's first
-- search (by the hook below).
local EFFECTS = "g_sBattleEffectData"
local EFFECT_FOLDER = "Data/Flash/Monster/"
local EFFECT_MOTION = { attack = 1, big_attack = 2 }
local EFFECT_STAGE = { monster = { 400, 400, "at the monster" }, screen = { 1024, 400, "over the screen" } }
local effects_of = {}   -- a mod's model number -> { [motion] = { name, screen } }; nil: the base's row
local effect_wait = {}  -- a model number -> true while its row (or its row taken back) waits for the table
local effect_spare = {} -- a model number -> the index of its row taken back (its number 0)
local effect_writing = false

local function effect_size_note(what, key, info, screen)
  local stage = EFFECT_STAGE[screen and "screen" or "monster"]
  if info.w ~= stage[1] or info.h ~= stage[2] then
    logf("%s: %s is %d x %d; the game's attack effects %s are %d by %d, placed by their top left, so its"
      .. " picture is drawn off the game's place (rqmod-aff build --size %dx%d puts the frames in its middle)",
      what, key, info.w, info.h, stage[3], stage[1], stage[2], stage[1], stage[2])
  end
end

check_effects = function(who, v)
  if v == nil then return nil end
  if type(v) ~= "table" then error(who .. ": effects must be a table", 3) end
  local out = {}
  for k, e in pairs(v) do
    local m = EFFECT_MOTION[k]
    if not m then error(who .. ": effects: no moment " .. tostring(k) .. " (attack, big_attack)", 3) end
    local what = who .. ": effects." .. k
    local name, screen = e, nil
    if type(e) == "table" then
      for f in pairs(e) do
        if f ~= 1 and f ~= "screen" then error(what .. ": no field " .. tostring(f), 3) end
      end
      name, screen = e[1], e.screen
      if screen ~= nil and type(screen) ~= "boolean" then error(what .. ".screen must be true or false", 3) end
    end
    if type(name) ~= "string" or name == "" then
      error(what .. " must be a Flash file's name, or { name, screen = true }", 3)
    end
    if name:find("[/\\]") or name:lower():find("%.swf$") or name:lower():find("%.aff$") then
      error(what .. ': the name alone, such as "' .. name:gsub("^.*[/\\]", ""):gsub("%.[^.]*$", "")
        .. '": the game plays ' .. EFFECT_FOLDER .. "<name>.swf", 3)
    end
    local key = EFFECT_FOLDER .. name .. ".swf"
    if #key > 103 then error(what .. ": the name is too long (" .. key .. " past 103 bytes)", 3) end
    local info = rq.image.flash_info(key)
    -- In init.lua the game has not opened its Flash files: a name that is not a mod's file is checked
    -- when the row is written, at the table's first look-up (effect_row_write).
    local later = not info and not priv.flash_ready()
    if not info and not later then
      error(string.format('%s: no Flash file %s: add one under that name first (rq.image.add_flash("%s", ...))',
        what, key, key), 3)
    end
    if info then effect_size_note(what, key, info, screen) end
    out[m] = { name = name, screen = screen == true, check = later and what or nil }
  end
  return out
end

-- The row's index in the table for a number, by the table's own search (not the base's: the hook
-- below steps aside while in_search); nil when the table cannot be read yet.
local function effect_index(no)
  in_search = true
  local ok, i = pcall(rq.ain.method, { EFFECTS }, "T_BattleEffectDataManager@search", no)
  in_search = false
  return ok and int(i) and i or nil
end

local function effect_write(at, no, names, kinds)
  set_global(EFFECTS, "m_asData", at, "m_nMonsterNo", no)
  for m = 1, 4 do
    set_global(EFFECTS, "m_asData", at, "m_aszName", m - 1, names[m])
    set_global(EFFECTS, "m_asData", at, "m_anType", m - 1, kinds[m])
  end
end

-- Writes (or takes back) a mod's model's row; false when the table cannot be read yet.
local function effect_row_write(no)
  local i = effect_index(no)
  if not i then return false end
  local eff = effects_of[no]
  if not eff then
    if i >= 0 then
      set_global(EFFECTS, "m_asData", i, "m_nMonsterNo", 0)
      effect_spare[no] = i
    end
    return true
  end
  for m, e in pairs(eff) do
    if e.check then
      local key = EFFECT_FOLDER .. e.name .. ".swf"
      local info = rq.image.flash_info(key)
      if info then
        effect_size_note(e.check, key, info, e.screen)
        e.check = nil
      else
        logf("%s: no Flash file %s: it plays none (a mod's own file is added with rq.image.add_flash before the call)",
          e.check, key)
        eff[m] = nil
      end
    end
  end
  local names, kinds = {}, {}
  for m = 1, 4 do
    names[m] = eff[m] and eff[m].name or ""
    kinds[m] = eff[m] and eff[m].screen and 1 or 0
  end
  local at = i >= 0 and i or effect_spare[no]
  if at then
    effect_write(at, no, names, kinds)
  else
    in_search = true
    local ok, err = pcall(rq.ain.method, { EFFECTS }, "T_BattleEffectDataManager@add", no, names[1], kinds[1], names[2],
      kinds[2], names[3], kinds[3], names[4], kinds[4])
    in_search = false
    if not ok then error(err, 0) end
  end
  effect_spare[no] = nil
  return true
end

local function effects_flush()
  if effect_writing then return end
  effect_writing = true
  local ok, err = pcall(function()
    for no in pairs(effect_wait) do
      if effect_row_write(no) then effect_wait[no] = nil end
    end
  end)
  effect_writing = false
  if not ok then logf("rq.monster.model: the effect table: %s", tostring(err)) end
end

-- At each call: the row now when the game has made its table, else at its first search. Without
-- effects, only a row of this call's is taken back (a mod's own row through rq.ain stays).
effects_set = function(no, eff)
  if eff == nil and effects_of[no] == nil then return end
  effects_of[no] = eff
  effect_wait[no] = true
  effects_flush()
end

local function effects_shape(eff)
  local out = {}
  for k, m in pairs(EFFECT_MOTION) do
    local e = eff[m]
    if e then out[k] = e.screen and { e.name, screen = true } or e.name end
  end
  return out
end

-- The table's rows by model number, as { [motion] = { name, screen } } ({} when it cannot be read).
effect_rows = function()
  local rows = {}
  local ok, n = pcall(rq.ain.global_len, EFFECTS, "m_asData")
  if not ok or not int(n) then return rows end
  pcall(function()
    for i = 0, n - 1 do
      local no = global(EFFECTS, "m_asData", i, "m_nMonsterNo")
      if int(no) and no > 0 and not rows[no] then
        local r = {}
        for m = 1, 2 do
          local name = global(EFFECTS, "m_asData", i, "m_aszName", m - 1)
          if type(name) == "string" and name ~= "" then
            r[m] = { name = name, screen = global(EFFECTS, "m_asData", i, "m_anType", m - 1) == 1 }
          end
        end
        rows[no] = r
      end
    end
  end)
  return rows
end

-- rq.monster.models()' effects: a mod's model's own (nil when it plays its base's), else the row of
-- the game's table for the number.
effects_listed = function(no, made, rows)
  if made then
    local eff = effects_of[no]
    return eff and effects_shape(eff) or nil
  end
  local r = rows[no]
  return r and effects_shape(r) or nil
end

local function hook_model_lookups()
  hook("T_BattleEffectDataManager@search", { before = function(h)
    -- 2.76.0: rows asked for before the table was made, at its first search outside the table's add
    -- (its constructor adds the game's rows through add, which searches)
    if next(effect_wait) and not effect_writing and not in_search then
      local ok, st = pcall(rq.ain.stack, 3)
      local caller = ok and type(st) == "table" and st[2]
      if caller ~= "T_BattleEffectDataManager@add" then effects_flush() end
    end
    local b = base_of[h.args[1]]
    if not b or in_search then return end
    local ok, st = pcall(rq.ain.stack, 4)
    if ok and type(st) == "table" then
      for _, n in ipairs(st) do
        if n ~= "T_BattleEffectDataManager@search" then
          if n == "T_BattleEffectDataManager@add" then return end
          break
        end
      end
    end
    in_search = true
    local ok2, own = pcall(rq.ain.method, { "g_sBattleEffectData" }, "T_BattleEffectDataManager@search", h.args[1])
    in_search = false
    if ok2 and type(own) == "number" and own >= 0 then return end
    h.args[1] = b
  end })
  -- 2.73.0: a model's own hit (0 at the game's fast speed, as the game's).
  hook("戦闘_敵モーション当たり待ち率", { before = function(h)
    local own = hit_of[h.args[1]]
    local p = own and (h.args[2] == 2 and own.big_attack or own.attack)
    if p then
      h.skip = true
      h.result = call("戦闘速度") == 2 and 0 or p
      return
    end
    local b = base_of[h.args[1]]
    if b then h.args[1] = b end
  end })
end

-- For rq.battle.start (basics.lua): whether the list has a number, and a defined monster's number.
-- combat.lua (2.37.0) places the hooks to watch the familiar being built.
priv.monster_install = install

priv.monster_exists = function(no)
  return monster.get(no) ~= nil
end

priv.monster_no = function(id)
  return def_ids[id]
end

-- rq.monster.no (2.71.0): the number a defined monster's or group's id took.
function monster.no(id)
  if type(id) ~= "string" then error("rq.monster.no: id must be a text", 2) end
  return def_ids[id] or group_ids[id]
end

-- Placed now: a number of 1000 or more with no definition (a familiar item, an area's group left
-- by a mod that is gone) is answered even when no mod calls rq.monster.
install()
hook_groups()
hook_groups()
hook_model_lookups()
