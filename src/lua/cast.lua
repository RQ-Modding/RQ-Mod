-- The cast's lines, events, familiars and classes (loader 2.80.0):
--   rq.chara.lines(who, lines, opts)   a character's lines in pools by kind, the game's own too
--   rq.chara.events(who, list)         scenes a character plays at the map's moment for one
--   rq.chara.define's lines by kind and its events; rq.chara.edit's lines
--   rq.item.define's familiar          a familiar item with its own Flash icon and cut-in
--   rq.chara.class(n, spec)            a game class's name, short name, icon and vault filter
--   rq.chara.set_class(iic, class)     the class change the character creator makes
-- (The party's figure from a game model or a mod's model, rq.FigureDef's model, is monster.lua's.)
--
-- The game's lines: Ｃ台詞登録(iic, no, iis, 条件) has a branch per character number whose
-- セリフ登録(iic, kind, text) calls fill nine pools of up to 20 (◆自分待機, ◆他人待機, ◆基本攻撃,
-- ◆必殺攻撃, ◆支援行動, ◆戦闘後／勝利, ◆戦闘後／引き分け, ◆迷宮／普通, ◆迷宮／緊迫, each with its
-- count ◆…／回数) between "開始", which empties them, and "終了", which draws one of each: the five
-- fight kinds into Ｃ[iic].台詞[1..5], the other four into [1] of their pool. Ｔ台詞生成 reads them:
-- a fight's line from 台詞[k] (drawn at the last registration, then drawn again), the others from
-- [1] just after the registration it asks for; the poison and low-HP lines are registrations with
-- 条件 "毒状態" and "体力ピンチ", which a branch answers by setting ◆戦闘台詞 itself (only Rance's
-- and character 19's do). Ｔ行動開始 registers each ally at its turn. A character with no branch
-- (every mod's, 1000 and up) keeps its five lines as made, and its four other pools are the last
-- character's: it never speaks after a fight or on the map.
--
-- Here an after hook on Ｃ台詞登録 draws from the mods' pools and writes where 終了 would. For a
-- game character whose own lines are kept (add = true) each count after the call is this
-- character's own (開始 puts them back to 0), and a draw among the game's lines and the mods' keeps
-- the game's draw in its share; the before side marks one count, to tell a number with no branch,
-- and notes ◆戦闘台詞, so a branch's own poison or low-HP line is one of that pool's lines. The hook is placed by the first pools, with
-- `only` on the character numbers while 16 or fewer have pools.
--
-- The events: 割り込み２(5) at the third new area of a quest's map (◆ＢＭＡＰ新規読み込み回数)
-- picks a party member (ＰＴＡランダム) not picked last time and runs 割り込み２／キャライベント(iic),
-- the game's chain by Ｃ番号, each scene once (EV), 1 when one played, else 0 (the game blocks it on
-- some map kinds, quest 192 and a locked party). A before hook, placed by the first events, plays
-- the first of the mods' events not seen yet whose `when` allows it, marks it seen (EV, as
-- rq.scene.once), and skips the chain with 1; with none left the game's chain runs.
local rq, priv = ...
local call, hook, g, set = rq.ain.call, rq.ain.hook, rq.ain.global, rq.ain.set_global
local chara = rq.chara

local function logf(fmt, ...)
  rq.log("rq.chara: " .. string.format(fmt, ...))
end

local function int(v)
  return math.type(v) == "integer"
end

local function plain(msg)
  return (tostring(msg):gsub("^[^\n:]+:%d+: ", ""))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or nil
end

-- The game runs once its globals can be read.
local function running()
  return pcall(g, "◆金")
end

-- ---- the kinds ----

-- fight: the place in Ｃ[iic].台詞; slot: the pool whose [1] the game reads; cond: the registration's
-- 条件 that asks for it; say: a 条件 whose line goes straight into ◆戦闘台詞; count: the game's count.
local KINDS = {
  own_turn = { fight = 1, count = "◆自分待機／回数" },
  other_turn = { fight = 2, count = "◆他人待機／回数" },
  attack = { fight = 3, count = "◆基本攻撃／回数" },
  special = { fight = 4, count = "◆必殺攻撃／回数" },
  support = { fight = 5, count = "◆支援行動／回数" },
  win = { slot = "◆戦闘後／勝利", cond = "戦闘後／勝利", count = "◆戦闘後／勝利／回数" },
  draw = { slot = "◆戦闘後／引き分け", cond = "戦闘後／引き分け", count = "◆戦闘後／引き分け／回数" },
  map = { slot = "◆迷宮／普通", cond = "迷宮／普通", count = "◆迷宮／普通／回数" },
  map_tense = { slot = "◆迷宮／緊迫", cond = "迷宮／緊迫", count = "◆迷宮／緊迫／回数" },
  poison = { say = "毒状態" },
  low_hp = { say = "体力ピンチ" },
}
local FIGHT = { "own_turn", "other_turn", "attack", "special", "support" }
local KIND_NAMES = "own_turn, other_turn, attack, special, support, win, draw, map, map_tense, poison, low_hp"
local BY_COND = {}
for kind, k in pairs(KINDS) do
  if k.cond then BY_COND[k.cond] = kind end
  if k.say then BY_COND[k.say] = kind end
end
local POOL_MAX = 20 -- the game's pools hold 20

-- A kind's lines: a text or a list of 1 to 20 texts, each kept with "\n" as the game's "$".
local function check_pool(who, what, v, level)
  if type(v) == "string" then v = { v } end
  if type(v) ~= "table" then error(("%s: %s is a text or a list of texts"):format(who, what), level) end
  local n = #v
  for k in pairs(v) do
    if not int(k) or k < 1 or k > n then error(("%s: %s is a list of texts (it has the key %s)"):format(who, what, tostring(k)), level) end
  end
  if n == 0 then error(("%s: %s is an empty list"):format(who, what), level) end
  if n > POOL_MAX then error(("%s: %s has %d lines; a kind holds at most %d, as the game's"):format(who, what, n, POOL_MAX), level) end
  local out = {}
  for i = 1, n do
    local s = v[i]
    if type(s) ~= "string" then error(("%s: %s[%d] is not a text"):format(who, what, i), level) end
    if s == "" then error(("%s: %s[%d] is empty"):format(who, what, i), level) end
    out[i] = (s:gsub("\r?\n", "$"))
  end
  return out
end

-- rq.CharaLines: the five fight lines as a list (2.70.1's), and pools by kind. Returns the kinds (the
-- list's places made one-line pools when `list_as_pools`) and the list's five texts.
local function check_lines(who, lines, level, list_as_pools)
  if type(lines) ~= "table" then
    error(who .. ": lines is a table: up to 5 texts in a list, and pools by kind (" .. KIND_NAMES .. ")", level)
  end
  local kinds, five = {}, {}
  local n = 0
  for k, v in pairs(lines) do
    if int(k) then
      if k < 1 or k > 5 then
        error(who .. ": lines is a list of at most 5 (its own turn, another's turn, a basic attack, a special attack, support), then pools by kind", level)
      end
      -- a number is taken as its text, as the C template has always taken it
      if type(v) ~= "string" and type(v) ~= "number" then error(("%s: lines[%d] is not a text"):format(who, k), level) end
      n = math.max(n, k)
    elseif type(k) == "string" and KINDS[k] then
      kinds[k] = check_pool(who, "lines." .. k, v, level + 1)
    else
      error(("%s: lines has no kind %s (%s)"):format(who, tostring(k), KIND_NAMES), level)
    end
  end
  for k = 1, n do
    local s = lines[k]
    if s ~= nil then
      if kinds[FIGHT[k]] then
        error(("%s: lines[%d] and lines.%s are the same moment; give one"):format(who, k, FIGHT[k]), level)
      end
      five[k] = (tostring(s):gsub("\r?\n", "$"))
      if list_as_pools and five[k] ~= "" then kinds[FIGHT[k]] = { five[k] } end
    end
  end
  return kinds, five
end

-- ---- the state ----

local base = {}     -- a defined character's number -> its define's pools by kind, and its five lines
local layers = {}   -- number -> { order = { key... }, by = { [key] = { mod, kinds, add } } }
local merged = {}   -- number -> { [kind] = { lines = {...}, game = bool } }, game = any kind keeps the game's
local events = {}   -- number -> { order = { mod... }, by = { [mod] = { entries } } }

-- The lines of each kind a number draws from: the mods' layers in the order of their calls; the
-- character's own (the game's lines, or a defined character's define) unless a layer has the kind
-- with add false.
local function merge(no)
  local b, ly = base[no], layers[no]
  local m, any, game = {}, false, false
  for kind in pairs(KINDS) do
    local lines, own, named = {}, true, false
    if ly then
      for _, key in ipairs(ly.order) do
        local l = ly.by[key]
        local v = l.kinds[kind]
        if v then
          named = true
          if not l.add then own = false end
          for _, s in ipairs(v) do lines[#lines + 1] = s end
        end
      end
    end
    local mine = b and b.kinds[kind]
    if named or mine then
      local e = { lines = lines, game = false }
      if own and mine then
        for _, s in ipairs(mine) do lines[#lines + 1] = s end
      elseif own and not b and no < 1000 then
        e.game, game = true, true
      end
      if #lines > 0 then
        m[kind] = e
        any = true
      end
    end
  end
  if any then
    m.game = game
    merged[no] = m
  else
    merged[no] = nil
  end
end

-- One line of a pool; false for the game's own draw (its share is game_n of the lines).
local function pick(e, game_n)
  local n = #e.lines
  local r = math.random(n + game_n)
  if r <= game_n then return false end
  return e.lines[r - game_n]
end

-- The game's "開始" puts every count back to 0, so the before side sets one count to -1: still -1
-- after the call, no branch of the game's ran (a number the game has no lines for), and the game's
-- share is none. Only what a draw needs is read (each a look-up by name).
local SENTINEL = KINDS.own_turn.count
local before_line, sentinel = nil, false
local function lines_before(h)
  local m = merged[h.args[2]]
  if not m or not m.game then return end
  set(SENTINEL, -1)
  sentinel = true
  local kind = BY_COND[h.args[4]]
  local e = kind and m[kind]
  if e and e.game and KINDS[kind].say then before_line = g("◆戦闘台詞") end
end

local function lines_after(h)
  local iic, no, cond = h.args[1], h.args[2], h.args[4]
  local m = merged[no]
  if not m then return end
  local branch, own = true, nil
  if sentinel then
    sentinel = false
    own = g(SENTINEL)
    if own < 0 then
      set(SENTINEL, 0)
      branch = false
    end
  end
  local function share(e, count)
    if not e.game or not branch then return 0 end
    if count == SENTINEL then return own end
    return g(count)
  end
  for k = 1, 5 do
    local e = m[FIGHT[k]]
    if e then
      local s = pick(e, share(e, KINDS[FIGHT[k]].count))
      if s then set("Ｃ", iic, "台詞", k, s) end
    end
  end
  local kind = BY_COND[cond]
  local e = kind and m[kind]
  if e then
    local k = KINDS[kind]
    if k.slot then
      local s = pick(e, share(e, k.count))
      if s then set(k.slot, 1, s) end
    else
      local game_n = 0
      if e.game and branch and before_line ~= nil and g("◆戦闘台詞") ~= before_line then game_n = 1 end
      local s = pick(e, game_n)
      if s then set("◆戦闘台詞", s) end
    end
  end
  before_line = nil
end

-- The hook on Ｃ台詞登録, placed again when the numbers with pools change: `only` on them while they
-- are 16 or fewer (the C test), else every call and a look-up in Lua.
local lines_remove, lines_only = nil, nil
local function place_lines_hook()
  local nos = {}
  for no in pairs(merged) do nos[#nos + 1] = no end
  table.sort(nos)
  local only = #nos <= 16 and table.concat(nos, ",") or "all"
  if #nos == 0 then only = nil end
  if only == lines_only then return end
  if lines_remove then lines_remove() end
  lines_remove, lines_only = nil, only
  if not only then return end
  local opts = { before = lines_before, after = lines_after }
  if only ~= "all" then opts.only = { [2] = nos } end
  lines_remove = hook("Ｃ台詞登録", opts)
end

-- A character in the roster now draws again at once: the game's own registration, through the hook
-- (a defined character whose pools are gone gets its define's five lines back).
local function refresh(no)
  if not running() then return end
  local ok, iic = pcall(chara.find, no)
  if not ok or not int(iic) then return end
  local fine, err = pcall(call, "Ｃ台詞登録", iic, no, 0, "")
  if not fine then logf("character %d's lines not drawn again: %s", no, plain(err)) end
  local b = base[no]
  if b and not merged[no] then
    for k = 1, 5 do
      if b.five[k] and b.five[k] ~= "" then pcall(set, "Ｃ", iic, "台詞", k, b.five[k]) end
    end
  end
end

local function changed(no)
  merge(no)
  place_lines_hook()
  refresh(no)
end

-- A character by number (1 to 9999) or a defined id; its number and how the events' flags name it.
local function who_no(who_call, who, level)
  if type(who) == "string" then
    local no = chara.no(who)
    if not no then error(("%s: no character with the id %s (define it first)"):format(who_call, who), level) end
    return no, who
  end
  if not int(who) or who < 1 or who > 9999 then
    error(who_call .. ": the character must be a character number, 1 to 9999, or a defined character's id", level)
  end
  return who, chara.id_of(who) or tostring(who)
end

local function set_layer(no, key, mod, kinds, add)
  local ly = layers[no]
  if not ly then
    ly = { order = {}, by = {} }
    layers[no] = ly
  end
  if not ly.by[key] then ly.order[#ly.order + 1] = key end
  ly.by[key] = { mod = mod, kinds = kinds, add = add }
end

local function drop_layer(no, key)
  local ly = layers[no]
  if not ly or not ly.by[key] then return false end
  ly.by[key] = nil
  for i, k in ipairs(ly.order) do
    if k == key then table.remove(ly.order, i) break end
  end
  if #ly.order == 0 then layers[no] = nil end
  return true
end

function chara.lines(who, lines, opts)
  local name = "rq.chara.lines"
  local no = who_no(name, who, 3)
  local mod = mod_id()
  if not mod then error(name .. ": call it from a mod", 2) end
  if opts ~= nil then
    if type(opts) ~= "table" then error(name .. ": opts is a table", 2) end
    for k in pairs(opts) do
      if k ~= "add" then error(name .. ": opts has no field " .. tostring(k) .. " (add)", 2) end
    end
    if opts.add ~= nil and type(opts.add) ~= "boolean" then error(name .. ": opts.add is true or false", 2) end
  end
  if lines == nil then
    if drop_layer(no, mod) then changed(no) end
    return
  end
  local kinds = check_lines(name, lines, 3, true)
  if not next(kinds) then error(name .. ": lines gives no line (nil takes them away)", 2) end
  set_layer(no, mod, mod, kinds, opts and opts.add == true or false)
  changed(no)
end

-- ---- events ----

local function is_file(v)
  local mt = getmetatable(v)
  return type(mt) == "table" and mt.__name == "rq.SceneFile"
end

local EVENT_KEYS = { id = true, scene = true, when = true }

-- The list as entries { key, play, when, label }; a text is made a scene file here, as the mod.
local function check_events(who, list, level)
  if type(list) ~= "table" then
    error(who .. ": events is a list of scenes: functions, scene files or their paths, or tables with scene", level)
  end
  local n = #list
  for k in pairs(list) do
    if not int(k) or k < 1 or k > n then error(who .. ": events is a list (it has the key " .. tostring(k) .. ")", level) end
  end
  local out, keys = {}, {}
  for i = 1, n do
    local v = list[i]
    local what = ("events[%d]"):format(i)
    local e = { when = nil }
    local sc, id = v, nil
    if type(v) == "table" and not is_file(v) then
      for k in pairs(v) do
        if not EVENT_KEYS[k] then error(("%s: %s has no field %s (id, scene, when)"):format(who, what, tostring(k)), level) end
      end
      sc, id = v.scene, v.id
      if id ~= nil and (type(id) ~= "string" or id == "" or #id > 64) then
        error(("%s: %s.id is a text of 1 to 64 bytes"):format(who, what), level)
      end
      if v.when ~= nil and type(v.when) ~= "function" then error(("%s: %s.when is a function"):format(who, what), level) end
      e.when = v.when
      if sc == nil then error(("%s: %s has no scene"):format(who, what), level) end
    end
    if type(sc) == "string" then
      if sc == "" then error(("%s: %s is an empty path"):format(who, what), level) end
      local ok, f = pcall(rq.scene.file, sc)
      if not ok then error(("%s: %s: %s"):format(who, what, plain(f)), level) end
      e.key, e.play, e.label = id or sc, f, sc
    elseif is_file(sc) then
      e.key, e.play, e.label = id or sc.path, sc, sc.path
    elseif type(sc) == "function" then
      e.key, e.play, e.label = id or ("#" .. i), sc, id or ("function #" .. i)
    else
      error(("%s: %s is a function, a scene file or its path, or a table with scene"):format(who, what), level)
    end
    if keys[e.key] then
      error(("%s: %s and events[%d] are both %s; give one an id"):format(who, what, keys[e.key], e.key), level)
    end
    keys[e.key] = i
    out[i] = e
  end
  return out
end

local events_hooked = false
local function play_event(h)
  local iic = h.args[1]
  local ok, no = pcall(call, "Ｃ番号", iic, -1)
  local ev = ok and events[no]
  if not ev then return end
  for _, mod in ipairs(ev.order) do
    for _, e in ipairs(ev.by[mod].list) do
      if not rq.scene.seen(e.flag) then
        local allow = true
        if e.when then
          local fine, r = pcall(priv.as_mod, mod, e.when, iic)
          if not fine then
            logf("events (%s): %s's when: %s", mod, e.label, plain(r))
            allow = false
          else
            allow = r and true or false
          end
        end
        if allow then
          rq.scene.seen(e.flag, true)
          local t0 = rq.time_ms()
          local fine, err = pcall(priv.as_mod, mod, function()
            if is_file(e.play) then return rq.scene.play(e.play) end
            return rq.scene.play(e.play, iic)
          end)
          if not fine then
            if tostring(err):find("went to the title", 1, true) then error(err, 0) end
            logf("events (%s): %s: %s", mod, e.label, plain(err))
          end
          logf("events (%s): character %s's %s played on the map (party member %d) in %d ms", mod,
            ev.by[mod].label, e.label, iic, rq.time_ms() - t0)
          h.skip, h.result = true, 1
          return
        end
      end
    end
  end
end

local function set_events(no, label, mod, list)
  local ev = events[no]
  if not list or #list == 0 then
    if ev and ev.by[mod] then
      ev.by[mod] = nil
      for i, m in ipairs(ev.order) do
        if m == mod then table.remove(ev.order, i) break end
      end
      if #ev.order == 0 then events[no] = nil end
    end
    return
  end
  for _, e in ipairs(list) do e.flag = ("rq-event:%s:%s:%s"):format(mod, label, e.key) end
  if not ev then
    ev = { order = {}, by = {} }
    events[no] = ev
  end
  if not ev.by[mod] then ev.order[#ev.order + 1] = mod end
  ev.by[mod] = { list = list, label = label }
  if not events_hooked then
    events_hooked = true
    hook("割り込み２／キャライベント", { before = play_event })
  end
end

function chara.events(who, list)
  local name = "rq.chara.events"
  local no, label = who_no(name, who, 3)
  local mod = mod_id()
  if not mod then error(name .. ": call it from a mod", 2) end
  local entries = list ~= nil and check_events(name, list, 3) or nil
  set_events(no, label, mod, entries)
end

-- ---- define and edit ----

local c_define = chara.define
function chara.define(def)
  if type(def) ~= "table" then
    local ok, err = pcall(c_define, def)
    if not ok then error(plain(err), 2) end
    return err
  end
  local who = "rq.chara.define"
  local kinds, five, list
  if def.lines ~= nil then kinds, five = check_lines(who, def.lines, 3, false) end
  if def.events ~= nil then
    -- checked here (a path made a scene file as the mod) and set once the number is known
    list = check_events(who, def.events, 3)
  end
  local arg = def
  if (kinds and next(kinds)) or def.events ~= nil then
    -- The C template reads the five lines when the character is made: a fight kind given only as a
    -- pool starts with one of its lines there.
    arg = {}
    for k, v in pairs(def) do arg[k] = v end
    arg.events = nil
    if def.lines ~= nil then
      local made = {}
      for k = 1, 5 do
        local pool = kinds[FIGHT[k]]
        made[k] = five[k] or (pool and pool[math.random(#pool)]) or ""
      end
      arg.lines = made
    end
  end
  local ok, no = pcall(c_define, arg)
  if not ok then error(plain(no), 2) end
  local was = base[no]
  if kinds and next(kinds) then
    base[no] = { kinds = kinds, five = five, id = def.id }
  else
    base[no] = nil
  end
  if was or base[no] then
    merge(no)
    place_lines_hook()
  end
  if list or events[no] then
    local mod = mod_id()
    if mod then set_events(no, def.id, mod, list) end
  end
  return no
end

local inner_edit = chara.edit
function chara.edit(who, patch)
  if type(patch) == "table" and patch.lines ~= nil then
    local name = "rq.chara.edit"
    local no = who_no(name, who, 3)
    local kinds = check_lines(name, patch.lines, 3, true)
    local mod = mod_id()
    local ok, err = pcall(inner_edit, who, patch)
    if not ok then error(plain(err), 2) end
    if mod then
      local key = mod .. "\0edit"
      if next(kinds) then set_layer(no, key, mod, kinds, false) else drop_layer(no, key) end
      changed(no)
    end
    return
  end
  if type(patch) == "table" and (int(who) or type(who) == "string") then
    -- an edit without lines takes away the lines this mod's last edit gave
    local mod = mod_id()
    local no = int(who) and who or chara.no(who)
    if mod and no and drop_layer(no, mod .. "\0edit") then changed(no) end
  end
  return inner_edit(who, patch)
end

-- ---- familiars (2.80.0) ----
-- A familiar is an item of kind detail 20 in the item slot whose effects 1, 2 and 3 hold the monster
-- number, the class (1 to 4: how surely its owner calls it) and the growth (0 to 5000); its owner
-- needs Familiar Knowledge (321). In a fight T_BattleGirl::create asks 戦闘従魔_アイコン and
-- 戦闘従魔_カットイン for Flash names by the item's icon CG (the game's 18: 6500 to 6516 and 6632) and
-- plays Data/Flash/System/<name>.swf; a CG they do not list makes no familiar (it never acts).
-- rq.item.define's familiar writes the three effects and, for its own Flash files, answers both
-- switches by its icon CG (after hooks, `only` on the mods' CGs while 16 or fewer).
local FLASH_SYSTEM = "Data/Flash/System/"
local GAME_FAMILIAR = { [6632] = true }
for cg = 6500, 6516 do GAME_FAMILIAR[cg] = true end
local FAMILIAR_FIELDS = { monster = true, class = true, growth = true, icon = true, cutin = true }
local fam = {
  by_cg = {},    -- an icon CG -> { icon, cutin, item (id), mod, later, missing }
  remove = nil,  -- takes the switches' hooks away
  only = nil,    -- the CGs they were placed for
}

-- A Flash name in Data/Flash/System; true when it is checked later (in init.lua the game has not
-- opened its Flash files, and a mod's file may be added after the call).
local function flash_name(who, what, v, level)
  if type(v) ~= "string" or v == "" then
    error(string.format("%s: %s must be a Flash file's name in %s", who, what, FLASH_SYSTEM), level)
  end
  if v:find("[/\\]") or v:lower():find("%.swf$") or v:lower():find("%.aff$") then
    error(string.format('%s: %s: the name alone, such as "%s": the game plays %s<name>.swf', who, what,
      (v:gsub("^.*[/\\]", ""):gsub("%.[^.]*$", "")), FLASH_SYSTEM), level)
  end
  local key = FLASH_SYSTEM .. v .. ".swf"
  if #key > 103 then error(string.format("%s: %s: the name is too long (%s past 103 bytes)", who, what, key), level) end
  local info = rq.image.flash_info(key)
  if not info and priv.flash_ready() then
    error(string.format('%s: %s: no Flash file %s: add one under that name first (rq.image.add_flash("%s", ...))', who,
      what, key, v), level)
  end
  return not info
end

local function familiar_answer(kind)
  return function(h)
    local f = fam.by_cg[h.args[1]]
    if not f then return end
    if f.later then
      -- named in init.lua before the game's Flash files were open: looked for at each fight until
      -- both are there
      local missing
      for _, k in ipairs({ "icon", "cutin" }) do
        local key = FLASH_SYSTEM .. f[k] .. ".swf"
        if not missing and not rq.image.flash_info(key) then missing = k .. ": no Flash file " .. key end
      end
      if missing then
        if not f.logged then
          f.logged = true
          rq.log(string.format("rq.item.define: familiar %s: %s: it takes no turn until the file is there (a mod's own "
            .. "file is added with rq.image.add_flash before a fight)", f.item, missing))
        end
        h.result = ""
        return
      end
      f.later = nil
    end
    h.result = f[kind]
  end
end

local function place_familiar_hooks()
  local cgs = {}
  for cg in pairs(fam.by_cg) do cgs[#cgs + 1] = cg end
  table.sort(cgs)
  local only = #cgs <= 16 and table.concat(cgs, ",") or "all"
  if #cgs == 0 then only = nil end
  if only == fam.only then return end
  if fam.remove then fam.remove() end
  fam.remove, fam.only = nil, only
  if not only then return end
  local a = { after = familiar_answer("icon") }
  local b = { after = familiar_answer("cutin") }
  if only ~= "all" then a.only, b.only = { [1] = cgs }, { [1] = cgs } end
  local ra = hook("戦闘従魔_アイコン", a)
  local rb = hook("戦闘従魔_カットイン", b)
  fam.remove = function() ra() rb() end
end

-- The def's familiar checked; returns the fields for C's define (subtype, type, effects) and the
-- switches' entry, or raises an error at the mod's call.
local function check_familiar(who, def, level)
  local f = def.familiar
  if type(f) ~= "table" then error(who .. ": familiar must be a table (rq.FamiliarDef)", level) end
  for k in pairs(f) do
    if not FAMILIAR_FIELDS[k] then error(who .. ": familiar: no field " .. tostring(k), level) end
  end
  if def.effects ~= nil then error(who .. ": effects with familiar: the familiar's three effects are its own", level) end
  if def.subtype ~= nil and def.subtype ~= 20 then error(who .. ": a familiar's subtype is 20", level) end
  if def.type ~= nil and def.type ~= "item" then error(who .. ': a familiar\'s type is "item" (the item slot)', level) end
  local monster = f.monster
  if type(monster) == "string" then
    local no = rq.monster.no(monster)
    if not no then
      error(string.format("%s: familiar.monster: no monster with the id %s (define it first)", who, monster), level)
    end
    monster = no
  elseif not int(monster) or monster < 1 or monster > 9999 then
    error(who .. ": familiar.monster must be a monster's number or a defined monster's id", level)
  end
  local class = f.class == nil and 1 or f.class
  if not int(class) or class < 1 or class > 4 then error(who .. ": familiar.class must be 1 to 4", level) end
  local growth = f.growth == nil and 0 or f.growth
  if not int(growth) or growth < 0 or growth > 5000 then error(who .. ": familiar.growth must be 0 to 5000", level) end
  local icon = def.icon
  local entry
  if f.icon ~= nil or f.cutin ~= nil then
    if f.icon == nil or f.cutin == nil then error(who .. ": familiar: give both icon and cutin", level) end
    if icon == nil then
      error(who .. ": familiar: give the item an icon of its own: the game picks the familiar's Flash files by it", level)
    end
    if int(icon) and GAME_FAMILIAR[icon] then
      error(string.format("%s: familiar: the item's icon %d is a game familiar's, which shows that familiar's "
        .. "pictures: give the item an icon of its own", who, icon), level)
    end
    local later = flash_name(who, "familiar.icon", f.icon, level + 1)
    later = flash_name(who, "familiar.cutin", f.cutin, level + 1) or later
    entry = { icon = f.icon, cutin = f.cutin, item = def.id, later = later or nil }
  elseif not (int(icon) and GAME_FAMILIAR[icon]) then
    error(who .. ": familiar: give icon and cutin, the Flash files it shows in a fight (or give the item a game "
      .. "familiar's icon, 6500 to 6516 or 6632, for that familiar's)", level)
  end
  return { monster, class, growth }, entry
end

local c_item_define = rq.item.define
rq.item.define = function(def)
  if type(def) ~= "table" or def.familiar == nil then
    local ok, no = pcall(c_item_define, def)
    if not ok then error(plain(no), 2) end
    -- an item defined again without its familiar shows none of its pictures any more
    local dropped = false
    for c, e in pairs(fam.by_cg) do
      if e.item == def.id then fam.by_cg[c], dropped = nil, true end
    end
    if dropped then place_familiar_hooks() end
    return no
  end
  local who = "rq.item.define"
  local values, entry = check_familiar(who, def, 3)
  local mod = mod_id() or "_"
  if entry then
    -- an icon another item's familiar shows, refused before the item is made: the same CG, or the
    -- same file of the same mod (C gives it the same CG)
    local icon = def.icon
    if type(icon) == "string" then entry.ident = mod .. "|" .. icon
    elseif type(icon) == "table" then entry.ident = mod .. "|" .. tostring(icon.path) .. (icon.scale == 2 and "|2x" or "")
    end
    for c, e in pairs(fam.by_cg) do
      if e.item ~= def.id and ((int(icon) and c == icon) or (entry.ident and e.ident == entry.ident)) then
        error(string.format("%s: familiar: the icon is %s's (mod %s), which shows other pictures: give the item an "
          .. "icon of its own", who, e.item, e.mod), 2)
      end
    end
  end
  local arg = {}
  for k, v in pairs(def) do arg[k] = v end
  arg.familiar = nil
  arg.subtype, arg.type = 20, "item"
  arg.effects = { { kind = 0, value = values[1] }, { kind = 0, value = values[2] }, { kind = 0, value = values[3] } }
  local ok, no = pcall(c_item_define, arg)
  if not ok then error(plain(no), 2) end
  -- C turned a picture file into its CG number in arg (rq_image_resolve_fields)
  local cg = arg.icon
  for c, e in pairs(fam.by_cg) do
    if e.item == def.id then fam.by_cg[c] = nil end
  end
  if entry and int(cg) then
    local other = fam.by_cg[cg]
    if other then
      -- another mod's picture number given as this item's icon: the item stands, its familiar shows
      -- the other's pictures until one of them is defined again
      logf("rq.item.define: familiar %s: its icon %d is %s's too (mod %s): it shows that familiar's pictures", def.id,
        cg, other.item, other.mod)
    else
      entry.mod = mod
      fam.by_cg[cg] = entry
    end
  end
  place_familiar_hooks()
  return no
end

-- ---- classes (2.80.0) ----
-- The game's eight classes: the name and short name from Ｃ職業文字列(ii, fg) (fg 0 and 1; 職業_名前,
-- 職業_短縮名 and the item card call it), the icon from 職業_アイコン (CGs 10081 to 10088; 10086 is also
-- RQ MOD's key icon, kept), the vault's filter buttons CGs 11072 to 11079 (T_LimitJob). After hooks
-- on the two functions, placed by the first rq.chara.class, answer a mod's; the filter is the CG
-- replaced; RQ MOD's own copy of the names in C (rq.chara.get, rq.ui.get) set through
-- priv.class_name. Each mod's last call per class is kept; a field is the last mod's that gives it.
local CLASS_FIELDS = { name = true, short = true, icon = true, filter = true }
local CLASS_ICON0, CLASS_FILTER0 = 10080, 11071
local cls = {
  layers = {},   -- class -> { order = { mod... }, by = { [mod] = { name, short, icon (cg), filter } } }
  now = {},      -- class -> the fields in effect { name, short, icon, filter, filter_mod }
  hooked = false,
}

local function class_hooks()
  if cls.hooked then return end
  cls.hooked = true
  hook("Ｃ職業文字列", { after = function(h)
    local now = cls.now[h.args[1]]
    if not now then return end
    local v
    if h.args[2] == 0 then v = now.name elseif h.args[2] == 1 then v = now.short end
    if v then h.result = v end
  end })
  hook("職業_アイコン", { after = function(h)
    local now = cls.now[h.args[1]]
    if now and now.icon then h.result = now.icon end
  end })
end

local function same_file(a, b)
  if type(a) == "table" and type(b) == "table" then return a.path == b.path and a.scale == b.scale end
  return a == b
end

-- The fields in effect for class n after a change: the names to C, the filter's CG replaced again.
local function class_apply(n)
  local ly = cls.layers[n]
  local out = {}
  if ly then
    for _, mod in ipairs(ly.order) do
      for k, v in pairs(ly.by[mod]) do
        out[k] = v
        if k == "filter" then out.filter_mod = mod end
      end
    end
  end
  local was = cls.now[n] or {}
  priv.class_name(n, out.name)
  if not same_file(was.filter, out.filter) or was.filter_mod ~= out.filter_mod then
    rq.image.restore(CLASS_FILTER0 + n)
    if out.filter then
      local f = out.filter
      local path, opts = f, nil
      if type(f) == "table" then path, opts = f.path, { scale = f.scale } end
      local ok, err = pcall(priv.as_mod, out.filter_mod, rq.image.replace, CLASS_FILTER0 + n, path, opts)
      if not ok then logf("class %d's filter (%s): %s", n, out.filter_mod, plain(err)) end
    end
  end
  cls.now[n] = next(out) and out or nil
end

local function check_picture(who, what, v, level)
  if type(v) == "string" then
    if v == "" then error(who .. ": " .. what .. " must be a file in the mod's folder", level) end
    return
  end
  if type(v) == "table" then
    if type(v.path) ~= "string" or v.path == "" then error(who .. ": " .. what .. ".path must be a text", level) end
    if v.scale ~= nil and v.scale ~= 1 and v.scale ~= 2 then error(who .. ": " .. what .. ".scale must be 1 or 2", level) end
    for k in pairs(v) do
      if k ~= "path" and k ~= "scale" then error(who .. ": " .. what .. ": no field " .. tostring(k), level) end
    end
    return
  end
  error(who .. ": " .. what .. " must be a file in the mod's folder or an rq.ImageFile", level)
end

function chara.class(n, spec)
  local who = "rq.chara.class"
  if not int(n) or n < 1 or n > 8 then error(who .. ": the class must be one of the game's, 1 to 8", 2) end
  local mod = mod_id()
  if not mod then error(who .. ": call it from a mod", 2) end
  local s
  if spec ~= nil then
    if type(spec) ~= "table" then error(who .. ": expected a table (rq.ClassDef) or nil", 2) end
    for k in pairs(spec) do
      if not CLASS_FIELDS[k] then error(who .. ": no field " .. tostring(k), 2) end
    end
    if spec.name ~= nil and (type(spec.name) ~= "string" or spec.name == "" or #spec.name > 40) then
      error(who .. ": name must be a text of 1 to 40 bytes", 2)
    end
    if spec.short ~= nil and (type(spec.short) ~= "string" or spec.short == "" or #spec.short > 8) then
      error(who .. ": short must be a text of 1 to 8 bytes", 2)
    end
    local icon = spec.icon
    if icon ~= nil and not int(icon) then check_picture(who, "icon", icon, 3) end
    if int(icon) and (icon < 1 or not rq.image.info(icon).exists) then
      error(string.format("%s: icon: no picture on CG %d", who, icon), 2)
    end
    if spec.filter ~= nil then check_picture(who, "filter", spec.filter, 3) end
    if not next(spec) then error(who .. ": give a name, short, icon or filter, or nil", 2) end
    s = { name = spec.name, short = spec.short, filter = spec.filter }
    if icon ~= nil and not int(icon) then
      -- a file: added as the mod's at the game icon's size
      local path, scale = icon, nil
      if type(icon) == "table" then path, scale = icon.path, icon.scale end
      local game = rq.image.info(CLASS_ICON0 + n)
      local opts = { fit = "contain", scale = scale }
      if game and game.w and game.h then opts.w, opts.h = game.w, game.h end
      local ok, cg = pcall(rq.image.add, mod .. ":class-" .. n .. "-icon", path, opts)
      if not ok then error(who .. ": icon: " .. plain(cg), 2) end
      icon = cg
    end
    s.icon = icon
    if s.filter ~= nil then
      -- checked now, as the mod: the picture replaces the filter's CG while this mod's is in effect
      local f = s.filter
      local path, opts = f, nil
      if type(f) == "table" then path, opts = f.path, { scale = f.scale } end
      local ok, err = pcall(rq.image.replace, CLASS_FILTER0 + n, path, opts)
      if not ok then error(who .. ": filter: " .. plain(err), 2) end
      rq.image.restore(CLASS_FILTER0 + n)
    end
  end
  local ly = cls.layers[n]
  if not ly then
    if not s then return end
    ly = { order = {}, by = {} }
    cls.layers[n] = ly
  end
  for i, m in ipairs(ly.order) do
    if m == mod then table.remove(ly.order, i) break end
  end
  ly.by[mod] = s
  if s then
    local held = ly.order[#ly.order]
    if held then logf("class %d: %s's in the place of %s's", n, mod, held) end
    ly.order[#ly.order + 1] = mod
  end
  if not next(ly.by) then cls.layers[n] = nil end
  -- the filter in effect may be the same file, now this mod's: replaced again below
  if cls.now[n] then cls.now[n].filter_mod = nil end
  class_apply(n)
  class_hooks()
end

-- The class change the character creator makes (T_StatusCard::setJob): the class, the old class's
-- starting skills taken and the new one's given (ＣＳ職業別基本スキル登録), the character recalculated.
function chara.set_class(iic, class)
  local who = "rq.chara.set_class"
  if not int(iic) then error(who .. ": iic must be a roster slot", 2) end
  if not int(class) or class < 1 or class > 8 then error(who .. ": the class must be one of the game's, 1 to 8", 2) end
  if not running() then error(who .. ": no game is loaded", 2) end
  if priv.in_battle() then error(who .. ": not in a fight", 2) end
  local fine, no = pcall(chara.number, iic)
  if not fine or not int(no) or no < 1 then error(who .. ": no character in roster slot " .. iic, 2) end
  local ok, old = pcall(call, "キャラ_職業", iic)
  if not ok or not int(old) then error(who .. ": no character in roster slot " .. iic, 2) end
  if call("キャラ_職業設定", iic, class) <= 0 then error(who .. ": no character in roster slot " .. iic, 2) end
  local t0 = rq.time_ms()
  call("ＣＳ職業別基本スキル登録", iic, class, old)
  call("キャラ_再計算", iic, true)
  logf("character %d (slot %d): class %d to %d in %d ms", no, iic, old, class, rq.time_ms() - t0)
  return old
end
