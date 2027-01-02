-- Skills whose mod is missing (loader 2.92.0).
-- A skill a mod defines is a number in the save, and with the mod taken out nothing defines it: the
-- row was a black line with no name and no text, and what it cost was lost.
--   the record        each rq.skill.define is kept in the loader's part of rq.store.global, in one
--                     text ("skills", a line a skill, as the store writes its file at each change):
--                     number, mod, the mod's name, kind, the skill it is a form of (rq.skill.form_of)
--                     or 0, and the skill's name, tabs between them
--   the stand-in      after the mods loaded, each number of the record no mod defined is given a
--                     skill of the loader's own (priv.skill_stand_in, modloader_skill.c): its name
--                     with "(missing)" and a text that names the mod. It is a passive one, so a
--                     fight never offers it and the row keeps its uses and its hotbar place. A mod
--                     that defines the number later takes it
--   ERASE             gives back the row's whole purchase record, whatever the mods' on_forget
--                     answer for it (skills.lua's priv.on_forget_own)
--   a form            a row that holds a form of a game attack is that attack again after a load,
--                     with its uses, its record and its place
--   ＣＳ追加          the game adds a skill's uses to a use skill only, so a reset that gives one
--                     back while its mod is missing keeps them here
-- Nothing of this runs while no skill is missing, but the record's write when a skill is new or has
-- changed. Run by modloader_battle.c after skills.lua, with rq and the loader's private table;
-- priv.missing_skills_start is called by rq_mods_init once the mods loaded and the language is set.
local rq, priv = ...
local call, hook, g, set = rq.ain.call, rq.ain.hook, rq.ain.global, rq.ain.set_global

local STORE_MOD, KEY = "rq:loader", "skills"
local FIRST_ALLY, LAST_ALLY = 20, 200
local USE_TYPE, ABILITY_TYPE, KNOWLEDGE_TYPE = 10, 20, 30
local KIND_TYPE = { ability = ABILITY_TYPE, knowledge = KNOWLEDGE_TYPE } -- the other kinds have uses
local ONLY_MAX = 16 -- the values one position of rq.ain.hook's `only` takes

local defined = {} -- number -> { mod, kind, name }: what the mods defined this time
local missing = {} -- number -> { mod, mod_name, type, base, name }

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

-- One field of a record: no tab and no line break.
local function field(v)
  return (tostring(v or ""):gsub("[%c]", " "))
end

local record = {} -- number -> its line, as kept
local kept_text

local function read_record()
  local ok, v = pcall(priv.as_mod, STORE_MOD, rq.store.global.get, KEY)
  kept_text = ok and type(v) == "string" and v or ""
  for line in kept_text:gmatch("[^\n]+") do
    local no = math.tointeger(tonumber(line:match("^(%d+)\t")))
    if no and no >= 1 and no <= 1000 then record[no] = line end
  end
end

-- What a line says, or nil for one that cannot be read.
local function parse(line)
  local mod, mod_name, kind, base, name = line:match("^%d+\t([^\t]*)\t([^\t]*)\t([^\t]*)\t(%d+)\t([^\t]*)$")
  if not mod or name == "" then return nil end
  return { mod = mod, mod_name = mod_name, type = KIND_TYPE[kind] or USE_TYPE,
    base = math.tointeger(tonumber(base)), name = name }
end

local function note(no)
  local d = defined[no]
  local info = rq.mod.info(d.mod)
  record[no] = table.concat({ no, field(d.mod), field(info and info.name or d.mod), field(d.kind),
    priv.skill_form_base(no) or 0, field(d.name) }, "\t")
end

local function write_record()
  local nos, lines = {}, {}
  for no in pairs(record) do nos[#nos + 1] = no end
  table.sort(nos)
  for i, no in ipairs(nos) do lines[i] = record[no] end
  local text = table.concat(lines, "\n")
  if text == kept_text then return end
  local ok, err = pcall(priv.as_mod, STORE_MOD, rq.store.global.set, KEY, text)
  if ok then kept_text = text else logf("skills: cannot keep the names of the mods' skills: %s", tostring(err)) end
end

-- ---- the definitions ----

-- modloader_skill.c calls this after each rq.skill.define once the mods loaded: a mod may define
-- its skills later, as the game runs.
function priv.skill_defined(no, mod, kind, name)
  defined[no] = { mod = mod, kind = kind, name = name }
  missing[no] = nil
  note(no)
  write_record()
end

-- For skills.lua: whether a mod's on_forget answer counts for this skill.
function priv.skill_missing(no)
  return missing[no] ~= nil
end

-- ---- the stand-ins ----

local function texts(m)
  local info = rq.mod.info(m.mod)
  local key = info and info.loaded and "skills.missing.dropped" or "skills.missing.text"
  return priv.text("skills.missing.name", { skill = m.name }), (priv.text(key, { mod = m.mod_name }):gsub("\n", "$"))
end

-- The game's attack a missing form stands for: through other missing forms, never to a skill nobody
-- defines. A brawler's basic attacks are Strike Attacks, as the game's own list sells them.
local STRIKE = { [100] = 112, [102] = 113, [104] = 114, [106] = 115, [578] = 581 }
local BRAWLER = 7

local function attack_of(no, class)
  local seen = {}
  while missing[no] do
    if seen[no] then return nil end
    seen[no] = true
    no = missing[no].base
  end
  if no == 0 or not (defined[no] or rq.ids.name("skill", no)) then return nil end
  if class == BRAWLER and STRIKE[no] then no = STRIKE[no] end
  return no
end

local function back_to_attacks()
  local changed, people = 0, 0
  for iic = FIRST_ALLY, LAST_ALLY do
    local c = rq.chara.get(iic)
    local touched = false
    for _, r in ipairs(c and rq.chara.slots(iic) or {}) do
      local want = missing[r.skill] and attack_of(r.skill, c.class)
      -- A second row of one attack would be one too many: the line stays and can be erased.
      if want and call("ＣＳ番号取得", iic, want, 0) == 0 then
        rq.chara.set_slot(iic, r.slot, want)
        rq.chara.set_flavor(iic, r.slot)
        changed, touched = changed + 1, true
      end
    end
    if touched then
      people = people + 1
      rq.chara.recalc(iic)
    end
  end
  if changed > 0 then
    logf("skills: %d row(s) of %d character(s) are the game's attacks again, as the mod that changed them is missing",
      changed, people)
  end
end

function priv.missing_skills_start()
  local t0 = rq.time_ms()
  local uses, by_mod, mods, forms = {}, {}, {}, false
  read_record()
  for no, d in pairs(priv.skills_defined()) do
    defined[no] = d
    note(no)
  end
  write_record()
  for no, line in pairs(record) do
    local m = not defined[no] and not rq.ids.name("skill", no) and parse(line)
    if m then
      missing[no] = m
      if m.type == USE_TYPE then uses[#uses + 1] = no end
      if m.base > 0 then forms = true end
      if not by_mod[m.mod] then
        by_mod[m.mod] = 0
        mods[#mods + 1] = m.mod
      end
      by_mod[m.mod] = by_mod[m.mod] + 1
    end
  end
  if #mods == 0 then return end

  for no, m in pairs(missing) do
    local name, text = texts(m)
    priv.skill_stand_in({ id = no, kind = m.type == ABILITY_TYPE and "ability" or "knowledge", name = name,
      flavor = "", desc = text, mod = m.mod })
  end
  priv.lang_own = priv.lang_own or {}
  table.insert(priv.lang_own, function()
    for no, m in pairs(missing) do
      local name, text = texts(m)
      call("Ｓ名前", no, name)
      call("Ｓ説明文１", no, text)
    end
  end)

  priv.on_forget_own(function(ctx)
    if missing[ctx.skill] and ctx.player and ctx.cost > 0 then return ctx.cost end
    return nil
  end)
  if forms then rq.saves.on_load(back_to_attacks) end

  table.sort(uses)
  for i = 1, #uses, ONLY_MAX do
    local held = {} -- the uses a row had before the call
    hook("ＣＳ追加", { only = { [2] = table.move(uses, i, math.min(i + ONLY_MAX - 1, #uses), 1, {}) },
      before = function(h)
        local row = call("ＣＳ番号取得", h.args[1], h.args[2], 0)
        held[1] = row ~= 0 and g("Ｃ", h.args[1], "スキル", row, "使用回数最大") or nil
      end,
      after = function(h)
        if not missing[h.args[2]] or h.result == 0 then return end
        local n = held[1] and held[1] + h.args[3] or math.max(h.args[3], 1)
        set("Ｃ", h.args[1], "スキル", h.result, "使用回数最大", math.min(n, 99))
      end })
  end

  table.sort(mods)
  for i, id in ipairs(mods) do mods[i] = string.format("%s (%d)", id, by_mod[id]) end
  logf("skills: names kept for the skills of mods that are missing: %s, in %d ms", table.concat(mods, ", "),
    rq.time_ms() - t0)
end
