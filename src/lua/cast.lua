-- The cast's lines and events (loader 2.80.0):
--   rq.chara.lines(who, lines, opts)   a character's lines in pools by kind, the game's own too
--   rq.chara.events(who, list)         scenes a character plays at the map's moment for one
--   rq.chara.define's lines by kind and its events; rq.chara.edit's lines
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
