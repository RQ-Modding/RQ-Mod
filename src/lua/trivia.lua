-- Trivia's entries of a mod's own (loader 2.82.0):
--   rq.trivia.add(def)           an entry in the game's Trivia: its title, text, picture, kind, order
--   rq.trivia.unlock(id, opts)   unlocked in the loaded save; opts.show asks, as the game does, to
--                                read it now
--   rq.trivia.lock(id)           locked again in the loaded save
--   rq.trivia.entries()          the mods' entries with their numbers and state in the loaded save
--
-- The game's Trivia (C_まめ知識.jaf, T_Knowledge): MM[no] (1 unlocked), MMp[no] (1 read), MMcg (the
-- page's picture), MM絞り込み (its filter: 1 Important, 2 Profiles, 3 Information) and MM文字 (the
-- title) are in the save, MMソート (the order) is not, all arrays of 1001. マメ知識／起動時登録
-- writes the game's 90 rows (numbers 1 to 93) when the game starts (Ｔ初期化, before the title; a
-- new game goes on from there, and the title's Return restarts the game), after each load
-- (Ｔロード直後処理) and after quests 18, 20, 21 and 77. An entry's text is マメ知識文字列(no), "$" a
-- line break and "@@@@@@@@@" the start of its lower part, drawn from y 323 under the page's picture
-- band. マメ知識表示選択(no) unlocks one and asks to read it now. The list is every number from 1
-- to 1000 with MM above 0, the unread first, then by MMソート, then by number, 24 rows a page.
--
-- The mods' entries take numbers from 94 in each save, kept by their key ("<mod>:<id>") in the
-- loader's part of rq.savedata, written there again before each save (Ｔセーブ直前処理), as the title
-- empties rq.savedata: an after hook on マメ知識／起動時登録 writes their rows (MMソート too, as the
-- game's), an after hook on マメ知識文字列 gives their text. A number whose key no mod added
-- this time is hidden (MM 0), its MM and MMp kept beside the save until its mod is back; a number
-- past 93 no key holds is cleared. A new game of a mod's own (rq.game.own) leaves the game's
-- entries 1 and 2 locked, which Ｔ初期化 unlocks; a save the game unlocked others in keeps them.
local rq, priv = ...
local call, hook, global, set_global = rq.ain.call, rq.ain.hook, rq.ain.global, rq.ain.set_global

local function logf(fmt, ...)
  rq.log(string.format(fmt, ...))
end

local function mod_id()
  local ok, id = pcall(function() return rq.mod and rq.mod.id and rq.mod.id() end)
  return ok and id or nil
end

local function int(v)
  return math.type(v) == "integer"
end

local function plain(msg)
  return (tostring(msg):gsub("^[%w_%.]+:%d+: ", ""))
end

local trivia = {}
rq.trivia = trivia

local GAME_LAST = 93     -- the game's entries are 1 to 93
local LAST_NO = 1000     -- the game's arrays hold 1 to 1000
local SAVE_MOD, SAVE_KEY = "rq:loader", "trivia"
local ID_CHARS = "^[%w_%-%.]+$"
local SPLIT = "@@@@@@@@@"
local KINDS = { important = 1, profile = 2, information = 3 }
local KIND_NAME = { "important", "profile", "information" }
local DEFAULT_SORT = 400 -- after the game's (0 to 350) in each filter

local entries, order = {}, {} -- key -> entry; the keys in the order they came
local by_no = {}              -- number -> entry, in the game's arrays now
local state                   -- { nos, hidden }: the numbers the game's arrays hold now
local ready = false           -- the game has made its Trivia (Ｔ初期化 ran) and the entries their rows

local function owner()
  local ok, o = pcall(function() return rq.game.owner and rq.game.owner() end)
  return ok and o or nil
end

-- ======================================================================================
-- The save's numbers: { nos = { [key] = no }, hidden = { [key] = { mm, mmp } } } in the loader's
-- part of rq.savedata
-- ======================================================================================

local function read_state()
  local ok, v = pcall(priv.as_mod, SAVE_MOD, rq.savedata.get, SAVE_KEY)
  local st = { nos = {}, hidden = {} }
  if not ok or type(v) ~= "table" then return st end
  if type(v.nos) == "table" then
    for k, no in pairs(v.nos) do
      no = math.tointeger(no)
      if type(k) == "string" and no and no > GAME_LAST and no <= LAST_NO then st.nos[k] = no end
    end
  end
  if type(v.hidden) == "table" then
    for k, h in pairs(v.hidden) do
      if type(k) == "string" and type(h) == "table" then
        st.hidden[k] = { math.tointeger(h[1]) or 0, math.tointeger(h[2]) or 0 }
      end
    end
  end
  return st
end

local function write_state(st)
  local ok, err = pcall(priv.as_mod, SAVE_MOD, rq.savedata.set, SAVE_KEY, st)
  if not ok then logf("trivia: cannot keep the numbers beside the save: %s", plain(err)) end
end

-- ======================================================================================
-- Writing the rows
-- ======================================================================================

local function set_row(no, title, cg, kind, sort)
  set_global("MM文字", no, title)
  set_global("MMcg", no, cg)
  set_global("MM絞り込み", no, kind)
  set_global("MMソート", no, sort)
end

local function clear_row(no)
  set_global("MM", no, 0)
  set_global("MMp", no, 0)
  set_row(no, "", 0, 0, 0)
end

-- The mods' entries numbered in the loaded save and their rows written; the gone ones hidden.
local function register()
  local t0 = rq.time_ms and rq.time_ms() or 0
  local st = read_state()
  local changed = false
  local used = {}
  for k, no in pairs(st.nos) do
    if used[no] then
      st.nos[k] = nil -- two keys on one number (a file changed by hand): the second loses it
      changed = true
    else
      used[no] = k
    end
  end
  local function free()
    for no = GAME_LAST + 1, LAST_NO do
      if not used[no] then return no end
    end
    return nil
  end
  by_no = {}
  local full = 0
  for _, k in ipairs(order) do
    local e = entries[k]
    local no = st.nos[k]
    if not no then
      no = free()
      if no then
        st.nos[k], used[no] = no, k
        changed = true
      else
        full = full + 1
      end
    end
    e.no = no
    if no then
      by_no[no] = e
      set_row(no, e.title, e.cg, e.kind, e.sort)
      local h = st.hidden[k]
      if h then
        -- Its mod is back: what the save had for it.
        set_global("MM", no, h[1])
        set_global("MMp", no, h[2])
        st.hidden[k] = nil
        changed = true
      end
    end
  end
  if full > 0 then
    logf("trivia: %d of the mods' entries have no number in this save (94 to 1000 all taken)", full)
  end
  -- A number no entry holds this time: hidden (its state kept) when a key holds it, else cleared.
  local hid = 0
  for no = GAME_LAST + 1, LAST_NO do
    if not by_no[no] then
      local k = used[no]
      local mm, mmp = global("MM", no), global("MMp", no)
      if k then
        if mm ~= 0 or mmp ~= 0 then
          st.hidden[k] = { mm, mmp }
          changed = true
          hid = hid + 1
        end
        if mm ~= 0 or mmp ~= 0 or global("MM文字", no) ~= "" then clear_row(no) end
      elseif mm ~= 0 or mmp ~= 0 or global("MM文字", no) ~= "" then
        clear_row(no)
      end
    end
  end
  state = st
  if changed then write_state(st) end
  ready = true
  if #order > 0 or hid > 0 then
    logf("trivia: %d mods' entries written, %d hidden (their mod gone), in %d ms", #order - full, hid,
      (rq.time_ms and rq.time_ms() or 0) - t0)
  end
end

-- After the game's own rows, at a new game, after each load and after quests 18, 20, 21 and 77.
hook("マメ知識／起動時登録", { after = function()
  if #order == 0 and next(read_state().nos) == nil then
    -- No mod has entries and the save kept none: nothing to write or hide.
    state = nil
    ready = true
    return
  end
  register()
end })

-- Ｔ初期化 (a new game) unlocks the game's entries 1 and 2 after its registration.
hook("Ｔ初期化", { after = function()
  if owner() then
    set_global("MM", 1, 0)
    set_global("MM", 2, 0)
  end
end })

-- The numbers beside each save the game writes: the title emptied rq.savedata, and a new game goes
-- on from the rows written when the game started.
hook("Ｔセーブ直前処理", { before = function()
  if state then write_state(state) end
end })

-- The text of a mod's entry, as the game's Trivia shows it.
local text_hooked = false
local function hook_text()
  if text_hooked then return end
  text_hooked = true
  hook("マメ知識文字列", { after = function(h)
    local e = by_no[h.args[1]]
    if not e then return end
    local top, below = e.text, e.below
    if type(top) == "function" then
      local ok, r = pcall(priv.as_mod, e.mod, top, { id = e.id, no = e.no })
      if ok and type(r) == "string" then
        top = r
      else
        if not e.told then
          e.told = true
          logf("rq.trivia: %s's entry %s: its text: %s", e.mod, e.id,
            ok and "the function gave no text" or plain(r))
        end
        top = ""
      end
    end
    if below and below ~= "" then
      -- The game splits at the mark only past the text's first character.
      h.result = (top ~= "" and top or " ") .. SPLIT .. below
    else
      h.result = top
    end
  end })
end

-- ======================================================================================
-- rq.trivia.add
-- ======================================================================================

local function bad(msg, level)
  error("rq.trivia.add: " .. msg, level or 3)
end

local function text_ok(v, what, max)
  if type(v) ~= "string" or v == "" then bad(what .. " is a text") end
  local n = utf8.len(v)
  if not n then bad(what .. " is not UTF-8") end
  if max and n > max then bad(("%s is %d characters at most"):format(what, max)) end
end

local FIELDS = { id = true, title = true, text = true, below = true, cg = true, kind = true, sort = true }

function trivia.add(def)
  if type(def) ~= "table" then bad("expected a table { id, title, text, below, cg, kind, sort }") end
  for k in pairs(def) do
    if not FIELDS[k] then bad("no field " .. tostring(k) .. ": id, title, text, below, cg, kind and sort") end
  end
  local id = def.id
  if type(id) ~= "string" or #id < 1 or #id > 64 or not id:find(ID_CHARS) then
    bad("the id must be 1 to 64 letters, digits, _, - or .")
  end
  local mod = mod_id()
  if not mod then bad("call it from a mod") end
  text_ok(def.title, "title", 40)
  if def.title:find(SPLIT, 1, true) then bad("title holds Trivia's mark " .. SPLIT) end
  local text = def.text
  if type(text) == "string" then
    if not utf8.len(text) then bad("text is not UTF-8") end
    if #text > 8000 then bad("text is 8000 bytes at most") end
    if text:find(SPLIT, 1, true) then bad("text holds Trivia's mark " .. SPLIT .. "; give the lower part as below") end
  elseif type(text) ~= "function" then
    bad("text is a text, or a function that gives one")
  end
  local below = def.below
  if below ~= nil then
    if type(below) ~= "string" or not utf8.len(below) then bad("below is a text") end
    if #below > 8000 then bad("below is 8000 bytes at most") end
    if below:find(SPLIT, 1, true) then bad("below holds Trivia's mark " .. SPLIT) end
  end
  local kind = 3
  if def.kind ~= nil then
    kind = KINDS[def.kind]
    if not kind then bad("kind is \"important\", \"profile\" or \"information\"") end
  end
  local sort = DEFAULT_SORT
  if def.sort ~= nil then
    if not int(def.sort) or def.sort < 0 or def.sort > 9999 then bad("sort is a whole number from 0 to 9999") end
    sort = def.sort
  end
  local cg = 800 -- the game's plain page
  if def.cg ~= nil then
    if int(def.cg) then
      if def.cg <= 0 then bad("cg is a CG number above 0 or a path in the mod's folder") end
      cg = def.cg
    elseif type(def.cg) == "string" and def.cg ~= "" then
      local ok, r = pcall(rq.image.add, mod .. ":trivia:" .. id, def.cg)
      if not ok then bad("cg: " .. plain(r)) end
      cg = r
    else
      bad("cg is a CG number or a path in the mod's folder")
    end
  end
  local key = mod .. ":" .. id
  local e = entries[key]
  if not e then
    if #order >= LAST_NO - GAME_LAST then bad("Trivia holds at most 907 entries of the mods") end
    e = { mod = mod, id = id, key = key }
    entries[key] = e
    order[#order + 1] = key
  end
  e.title, e.text, e.below, e.cg, e.kind, e.sort = def.title, text, below, cg, kind, sort
  e.told = nil
  hook_text()
  if ready then register() end
end

-- ======================================================================================
-- unlock, lock, entries
-- ======================================================================================

local function own_entry(what, id)
  if type(id) ~= "string" or id == "" then error(what .. ": expected an entry's id", 3) end
  local mod = mod_id()
  if not mod then error(what .. ": call it from a mod", 3) end
  local e = entries[mod .. ":" .. id]
  if not e then error(what .. ": the mod has no entry " .. id .. " (rq.trivia.add makes one)", 3) end
  if not ready then error(what .. ": the game has not made its Trivia yet (it does once init.lua has run)", 3) end
  if not e.no then error(what .. ": the entry " .. id .. " has no number in this save (94 to 1000 all taken)", 3) end
  return e
end

function trivia.unlock(id, opts)
  if opts ~= nil and type(opts) ~= "table" then error("rq.trivia.unlock: opts is a table { show }", 2) end
  if opts then
    for k in pairs(opts) do
      if k ~= "show" then error("rq.trivia.unlock: no option " .. tostring(k) .. ": show", 2) end
    end
  end
  local e = own_entry("rq.trivia.unlock", id)
  if global("MM", e.no) == 1 then return false end
  if opts and opts.show then
    -- The game's question: it unlocks the entry, tells the player and offers to open it.
    local function ask() call("マメ知識表示選択", e.no) end
    if (priv.scene_depth and priv.scene_depth() or 0) > 0 then
      ask()
    else
      rq.scene.play(ask)
    end
    if global("MM", e.no) ~= 1 then set_global("MM", e.no, 1) end
  else
    set_global("MM", e.no, 1)
  end
  return true
end

function trivia.lock(id)
  local e = own_entry("rq.trivia.lock", id)
  local was = global("MM", e.no) ~= 0
  set_global("MM", e.no, 0)
  set_global("MMp", e.no, 0)
  return was
end

function trivia.entries()
  local out = {}
  for _, k in ipairs(order) do
    local e = entries[k]
    local no = ready and e.no or nil
    out[#out + 1] = {
      mod = e.mod, id = e.id, no = no, title = e.title, kind = KIND_NAME[e.kind], sort = e.sort, cg = e.cg,
      unlocked = no and global("MM", no) == 1 or false,
      read = no and global("MMp", no) == 1 or false,
    }
  end
  return out
end
