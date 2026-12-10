-- rq.lang (loader 2.90.0): language packs, the game's text in another language.
-- A mod's init.lua declares each pack (rq.lang.pack); modloader_lang.c reads the language picked
-- (WindowSetting.json's language) after the mods load and applies it before the game's code runs.
-- Here:
--   the calls: pack, current, list, key, set, on_change;
--   the hooks that keep a save in the game's English, placed once a language is applied: the
--     texts the game holds put back into English before it writes a save (セーブファイル_保存) and
--     changed again after it and after each load (Ｔロード直後処理);
--   a switch's rebuild: the game builds its characters' and items' texts again with its own
--     functions, as it does at each load (RegenerateAllCharacterTextData, RegenerateAllItemText);
--   the first start's question: on the title, once for each language installed, while the game is
--     in English, the game's dialog asks whether to play in it (remembered in the loader's store);
--   rqmod-ctl lang status | set CODE | reload (priv.pipe_lang, answered by scene_file.lua's pipe);
--   2.91.0: a mod's own texts (rq.lang.text), RQ MOD's own (priv.text, the mod "rqmod"), RQ MOD's
--     copies of the game's words (priv.game_text) and its parts' texts made again at a switch
--     (priv.lang_own). A scene file's lines are looked up by scene_file.lua (lang_scene).
-- Run by modloader_battle.c with rq and the loader's private table (lang_pack, lang_current,
-- lang_list, lang_set, lang_held, lang_stats, lang_key, lang_text, lang_scene, lang_scene_text,
-- lang_game_text and lang_en_forget from modloader_lang.c).
local rq, priv = ...

local lang = {}
rq.lang = lang

local hook = rq.ain.hook
local STORE_MOD, ASKED = "rq:loader", "langasked:"
local PACK_KEYS = { code = true, name = true, folder = true, credits = true }

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local function plain(msg)
  return (tostring(msg):gsub("^[^\n:]+:%d+: ", ""))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or nil
end

local function chars(s)
  return utf8.len(s) or #s
end

function lang.pack(spec)
  local mod = mod_id()
  if not mod then error("rq.lang.pack: call it from a mod", 2) end
  if type(spec) ~= "table" then error("rq.lang.pack: expected a table", 2) end
  for k in pairs(spec) do
    if not PACK_KEYS[k] then error("rq.lang.pack: unknown key " .. tostring(k), 2) end
  end
  if type(spec.code) ~= "string" then error("rq.lang.pack: code must be a language's code, as pt-BR", 2) end
  if type(spec.name) ~= "string" or chars(spec.name) < 1 or chars(spec.name) > 40 then
    error("rq.lang.pack: name must be the language's name in itself, 1 to 40 characters", 2)
  end
  if not utf8.len(spec.name) then error("rq.lang.pack: name is not UTF-8", 2) end
  if type(spec.folder) ~= "string" or spec.folder == "" then
    error("rq.lang.pack: folder must be a folder inside the mod", 2)
  end
  if spec.credits ~= nil and (type(spec.credits) ~= "string" or not utf8.len(spec.credits)
      or chars(spec.credits) > 200) then
    error("rq.lang.pack: credits must be a text of up to 200 characters", 2)
  end
  local ok, err = pcall(priv.lang_pack, spec.code, spec.name, spec.folder, spec.credits, mod)
  if not ok then error(plain(err), 2) end
end

function lang.current()
  return (priv.lang_current())
end

function lang.list()
  return priv.lang_list()
end

function lang.key(text)
  if type(text) ~= "string" then error("rq.lang.key: expected a text", 2) end
  local ok, k = pcall(priv.lang_key, text)
  if not ok then error("rq.lang.key: " .. plain(k), 2) end
  return k
end

-- ---- a mod's own texts (2.91.0) ----
-- rq.lang.text: the text in the language applied (a pack's file for the mod, or the mod's own
-- lang/<code>.json), else the default, else the mod's lang/en.json, else the key; each mod's answers
-- kept here until the language changes. RQ MOD's own texts are the mod "rqmod" (priv.text), their
-- English built into the exe.

local KEY_MAX = 128
local found = {}   -- mod -> key -> the text in the language applied, or false
local english = {} -- mod -> key -> its English, or false
-- RQ MOD's own parts that build texts ahead (a picture, a page's rows) add a function here, called
-- with the code at the start in a language and at each switch, before the mods' callbacks; a list on
-- the private table, as some of those parts run before this one.
priv.lang_own = priv.lang_own or {}

local function show(v)
  if math.type(v) == "float" and v == math.floor(v) and v > -1e15 and v < 1e15 then
    return string.format("%.0f", v)
  end
  return tostring(v)
end

-- {name} takes vars' value, {{ and }} are braces, a name vars lacks stays as written.
local function fill(text, vars)
  if not text:find("[{}]", 1) then return text end
  local out = text:gsub("{{", "\1"):gsub("}}", "\2")
  out = out:gsub("{([%a_][%w_]*)}", function(name)
    local v = vars[name]
    if v == nil then return nil end
    return show(v)
  end)
  return (out:gsub("\1", "{"):gsub("\2", "}"))
end

local function text_of(mod, key, default, vars)
  local f = found[mod]
  if not f then
    f = {}
    found[mod] = f
    english[mod] = {}
  end
  local t = f[key]
  if t == nil then
    local tr, en = priv.lang_text(mod, key)
    t = tr or false
    f[key] = t
    english[mod][key] = en or false
  end
  if not t then
    t = default
    if t == nil then t = english[mod][key] or nil end
  end
  if t == nil then return nil end
  if vars then t = fill(t, vars) end
  return t
end

function lang.text(key, default, vars)
  if type(key) ~= "string" or #key < 1 or #key > KEY_MAX or key:find("%c") then
    error("rq.lang.text: key must be a text of 1 to " .. KEY_MAX .. " bytes, with no control character", 2)
  end
  if type(default) == "table" and vars == nil then default, vars = nil, default end
  if default ~= nil and type(default) ~= "string" then error("rq.lang.text: default must be a text", 2) end
  if vars ~= nil and type(vars) ~= "table" then error("rq.lang.text: vars must be a table of names and values", 2) end
  local mod = mod_id()
  if not mod then error("rq.lang.text: call it from a mod", 2) end
  local t = text_of(mod, key, default, vars)
  if t == nil then
    t = key
    if vars then t = fill(t, vars) end
  end
  return t
end

-- RQ MOD's own text by its key (xsystem4/lang/en.json); a key it lacks shows as itself, logged once.
local missing = {}
function priv.text(key, vars)
  local t = text_of("rqmod", key, nil, vars)
  if t == nil then
    if not missing[key] then
      missing[key] = true
      logf("rq.lang: RQ MOD has no English for the key %s", key)
    end
    return key
  end
  return t
end

-- One of the game's own words as RQ MOD copies it: a pack's text for it by the game's key, else the
-- English given.
function priv.game_text(english_text)
  if priv.lang_current() == "en" then return english_text end
  return priv.lang_game_text(english_text) or english_text
end

local function forget_texts()
  for k in pairs(found) do found[k] = nil end
  for k in pairs(english) do english[k] = nil end
end

local function own_again(code)
  for _, fn in ipairs(priv.lang_own) do
    local ok, err = pcall(fn, code)
    if not ok then logf("rq.lang: RQ MOD's own texts again: %s", plain(err)) end
  end
end

-- ---- on_change ----

local changes = {}

function lang.on_change(fn)
  if type(fn) ~= "function" then error("rq.lang.on_change: expected a function", 2) end
  local h = { fn = fn, mod = mod_id() }
  changes[#changes + 1] = h
  return function()
    for i, x in ipairs(changes) do
      if x == h then table.remove(changes, i) return end
    end
  end
end

-- ---- the hooks that keep a save in English ----

local hooked = false

local function held(mode)
  local ok, changed, seen, ms = pcall(priv.lang_held, mode)
  if not ok then
    logf("rq.lang: the held texts (%s): %s", mode, plain(changed))
  elseif seen > 0 and mode == "load" then
    logf("rq.lang: %s: after the load, %d of the %d texts the game holds changed in %d ms",
      priv.lang_current(), changed, seen, ms)
  end
end

local function place_hooks()
  if hooked then return end
  hooked = true
  hook("セーブファイル_保存", {
    before = function() held("save") end,
    after = function() held("saved") end,
  })
  hook("Ｔロード直後処理", { after = function() held("load") end })
end

-- ---- a switch ----

-- The game's own rebuild of its characters' and items' texts, as at each load (a save is loaded).
local function rebuild()
  if not rq.world.current() then return end
  local t0 = os.clock()
  local ok, err = pcall(rq.ain.call, "RegenerateAllCharacterTextData")
  if ok then ok, err = pcall(rq.ain.call, "RegenerateAllItemText") end
  if not ok then
    logf("rq.lang: the game's texts built again: %s", plain(err))
  else
    logf("rq.lang: the characters' and items' texts built again in %.1f ms", (os.clock() - t0) * 1000)
  end
end

local function after_switch(from, code)
  if code ~= "en" then place_hooks() end
  rebuild()
  forget_texts()
  own_again(code)
  local ctx = { code = code, from = from }
  for _, h in ipairs(changes) do
    local ok, err
    if h.mod then
      ok, err = pcall(priv.as_mod, h.mod, h.fn, ctx)
    else
      ok, err = pcall(h.fn, ctx)
    end
    if not ok then logf("rq.lang.on_change (%s): %s", tostring(h.mod), plain(err)) end
  end
end

-- The switch itself, with the game's own quest fields under the mods' patches taken along.
local function switch(code, again)
  pcall(priv.quests_unpatch)
  local ok, why = priv.lang_set(code, again)
  pcall(priv.quests_repatch)
  return ok, why
end

function lang.set(code)
  if type(code) ~= "string" then error("rq.lang.set: expected a language's code", 2) end
  local from, setting = priv.lang_current()
  if code == from then
    -- English while the pick names a pack no longer installed: English kept as the pick.
    if setting ~= code then priv.lang_set(code) end
    return
  end
  local ok, why = switch(code)
  if not ok then error("rq.lang.set: " .. tostring(why), 2) end
  after_switch(from, code)
end

local function reload()
  local cur = priv.lang_current()
  priv.lang_en_forget()
  local ok, why = switch(cur, true)
  if not ok then return nil, why end
  after_switch(cur, cur)
  return true
end

-- The language applied at the start: its hooks from the first frame on.
local started = false
rq.on_frame(function()
  if started then return end
  started = true
  -- 2.91.0: texts asked at the top level of an init.lua were answered before the language was applied
  forget_texts()
  if priv.lang_current() ~= "en" then
    place_hooks()
    own_again(priv.lang_current())
  end
end)

-- ---- the first start's question ----

local function store(fn, ...)
  return pcall(priv.as_mod, STORE_MOD, fn, ...)
end

local asked_now = false

-- Called by title.lua when the title first shows.
function priv.lang_title()
  if asked_now then return end
  asked_now = true
  if priv.lang_current() ~= "en" then return end
  for i, row in ipairs(priv.lang_list()) do
    if i > 1 then
      local ok, was = store(rq.store.global.get, ASKED .. row.code)
      if not (ok and was) then
        store(rq.store.global.set, ASKED .. row.code, 1)
        local q = priv.text("lang.question", { language = row.name })
        local shown, yes = pcall(rq.ui.confirm, q)
        if not shown then
          logf("rq.lang: the question: %s", plain(yes))
        elseif yes then
          local done, err = pcall(lang.set, row.code)
          if not done then logf("rq.lang: %s", plain(err)) end
        end
        logf("rq.lang: asked about %s on the title: %s", row.code, shown and (yes and "yes" or "no") or "not shown")
        return
      end
    end
  end
end

-- ---- rqmod-ctl lang ----

function priv.pipe_lang(w)
  local sub = w[1] or "status"
  if sub == "status" then
    local s = priv.lang_stats()
    local cur, setting = priv.lang_current()
    local codes = {}
    for _, row in ipairs(priv.lang_list()) do codes[#codes + 1] = row.code end
    local out = {
      "ok",
      "current " .. cur,
      "setting " .. setting,
      "languages " .. table.concat(codes, ","),
    }
    for _, k in ipairs({ "files", "bad", "keys_lines", "keys_texts", "lines", "texts", "missing", "refused",
        "unused", "named", "read_ms", "walk_ms", "apply_ms", "held_changed", "held_seen", "held_ms",
        "mod_texts", "mod_lines", "mods_absent" }) do
      if s[k] then out[#out + 1] = k .. " " .. tostring(s[k]) end
    end
    return table.concat(out, "\n")
  elseif sub == "set" then
    if not w[2] then return "err usage: lang set CODE" end
    local ok, err = pcall(lang.set, w[2])
    if not ok then return "err " .. plain(err) end
    return "ok " .. priv.lang_current()
  elseif sub == "reload" then
    local ok, why = reload()
    if not ok then return "err " .. tostring(why) end
    return "ok " .. priv.lang_current()
  end
  return "err usage: lang status | set CODE | reload"
end
