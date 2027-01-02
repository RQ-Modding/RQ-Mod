-- Config's RQ MOD page (loader 2.85.0): the first page of the Mods tab, always there, so the tab is
-- there with no mod page too. RQ MOD's version and stage and, from RQ Manager's file of what is newer
-- (modloader_updates.c: rq-manager\updates.json in the game folder, read at the start and again here
-- when it changed), a newer RQ MOD; each mod found in the mods folder with its version and what is
-- newer for it, or why it did not load; when RQ Manager last looked; and "Open RQ Manager", which
-- asks with the game's dialog and starts the RQ Manager the file names (named rq-manager.exe, and
-- there) on this game folder. The page's rows are built when it opens or the file was read again,
-- and only drawn while it shows.
-- Run by modloader_updates.c with rq and the loader's private table (updates_look, updates_found,
-- updates_day, updates_problem, manager_exe, open_manager, rq_stage, and config.lua's config_engine_page).
local rq, priv = ...
local ui = rq.uikit

local ERROR = { 255, 140, 120 }

-- 2.91.0: the page's words are RQ MOD's own by key (xsystem4/lang/en.json), the rows built again at a
-- switch of language.
local function T(key, vars) return priv.text(key, vars) end

-- Why a mod did not load, as the loader words it (modloader.c's note_skips and load_mods), by key; a
-- Lua error from the mod's own files stays as Lua words it.
local WHY = {
  { "^it needs RQ MOD (.+)$", "updates.why.version", "version" },
  { "^its loader '(.*)' is not a version$", "updates.why.loader", "loader" },
  { "^it conflicts with (.+)$", "updates.why.conflict", "mod" },
  { "^it needs the mod (.+)$", "updates.why.dependency", "mod" },
  { "^another folder has its id$", "updates.why.duplicate" },
  { "^its dependencies go round in a circle$", "updates.why.cycle" },
  { "^skipped$", "updates.why.skipped" },
  { "^its mod%.json could not be read$", "updates.why.manifest" },
  { "^a list in its mod%.json names more than 16 mods$", "updates.why.list" },
  { "^it has no init%.lua$", "updates.why.no-init" },
  { "^RQ MOD loads at most (%d+) mods$", "updates.why.full", "most" },
}

local function why_text(why)
  for _, w in ipairs(WHY) do
    local v = why:match(w[1])
    if v then return T(w[2], w[3] and { [w[3]] = v } or nil) end
  end
  return why
end

local view -- what the page shows, built by build()
local asking = false

local function accent()
  local a = ui.theme.accent or ui.themes.config.accent
  return { a.r, a.g, a.b }
end

local function day(text)
  return text and priv.updates_day(text) or nil
end

local function newer(a, b)
  local function parts(v)
    local x, y, z = tostring(v or ""):match("^(%d+)%.(%d+)%.?(%d*)$")
    if not x then return nil end
    return { tonumber(x), tonumber(y), tonumber(z) or 0 }
  end
  local p, q = parts(a), parts(b)
  if not p or not q then return false end
  for i = 1, 3 do
    if p[i] ~= q[i] then return p[i] > q[i] end
  end
  return false
end

-- A mod's row: its name and version, then what is newer for it or why it did not load.
local function mod_row(m)
  local text = m.name .. (m.version and (" " .. m.version) or "")
  local color, rank
  if m.latest then
    local d = day(m.published)
    local out = T(d and "updates.row.newer-day" or "updates.row.newer", { mod = text, latest = m.latest, day = d })
    if m.latest_loader and newer(m.latest_loader, rq.version) then
      out = T("updates.row.needs", { row = out, loader = m.latest_loader })
    end
    text, color, rank = out, accent(), 1
  elseif not m.loaded and m.why then
    text, color, rank = T("updates.row.failed", { mod = text, why = why_text(m.why) }), ERROR, 2
  else
    rank = 3
  end
  local tip = {}
  if m.author then tip[#tip + 1] = T("updates.by", { author = m.author }) end
  if m.description then tip[#tip + 1] = m.description end
  if m.notes then tip[#tip + 1] = T("updates.notes", { notes = m.notes }) end
  return { text = text, id = m.id, color = color, tip = #tip > 0 and table.concat(tip, "\n") or nil,
    rank = rank, key = m.name:lower() }
end

local function build()
  local v = { rows = {}, newer = 0, failed = 0 }
  local up = rq.mod.updates()
  v.file = up ~= nil
  if up then
    local d = day(up.checked)
    v.checked = T(up.from_cache and "updates.looked-saved" or "updates.looked",
      { day = d or up.checked or T("updates.no-day") })
    if up.rqmod then
      local r = up.rqmod
      local pd = day(r.published)
      v.rqmod = T(pd and "updates.rqmod.out-day" or "updates.rqmod.out", { version = r.latest, day = pd })
      v.rqmod_notes = r.notes and T("updates.notes", { notes = r.notes }) or nil
    else
      v.rqmod_same = T("updates.rqmod.same")
    end
  else
    local problem = priv.updates_problem()
    if problem then
      v.checked = T("updates.not-read", { problem = problem })
    else
      v.checked = T("updates.not-looked")
    end
  end
  for _, id in ipairs(priv.updates_found()) do
    local m = rq.mod.info(id)
    if m then
      local row = mod_row(m)
      if row.rank == 1 then v.newer = v.newer + 1 elseif row.rank == 2 then v.failed = v.failed + 1 end
      v.rows[#v.rows + 1] = row
    end
  end
  table.sort(v.rows, function(a, b)
    if a.rank ~= b.rank then return a.rank < b.rank end
    return a.key < b.key
  end)
  local n = #v.rows
  local parts = { n == 1 and T("updates.count.one") or T("updates.count.many", { n = n }) }
  if v.newer > 0 then parts[#parts + 1] = T("updates.count.newer", { n = v.newer }) end
  if v.failed > 0 then parts[#parts + 1] = T("updates.count.failed", { n = v.failed }) end
  v.summary = n == 0 and T("updates.none") or table.concat(parts, ", ") .. "."
  v.manager = priv.manager_exe()
  view = v
end

-- A path in lines cut after its separators, as the game's dialog cuts a long word anywhere.
local function path_lines(path)
  local lines, line = {}, ""
  for part in path:gmatch("[^\\/]*[\\/]?") do
    if part ~= "" then
      if #line > 0 and #line + #part > 38 then
        lines[#lines + 1] = line
        line = ""
      end
      line = line .. part
    end
  end
  if line ~= "" then lines[#lines + 1] = line end
  return table.concat(lines, "\n")
end

local function open_manager(path)
  if asking then return end
  asking = true
  local ok, yes = pcall(rq.ui.confirm, T("updates.question") .. "\n" .. path_lines(path))
  asking = false
  if not ok then
    rq.log("updates: the question: " .. tostring(yes))
    return
  end
  if not yes then return end
  local started, why = priv.open_manager()
  if not started then
    pcall(rq.ui.notice, T("updates.not-started", { why = tostring(why) }))
  end
end

local function draw(_, box)
  if not view then build() end
  local x, y, w = box.x, box.y, box.w
  local bottom = box.y + box.h
  ui.label("RQ MOD " .. rq.version .. (priv.rq_stage ~= "" and (" " .. priv.rq_stage) or ""),
    { x = x, y = y, size = 18, id = "rqmod-version" })
  y = y + 26
  if view.rqmod then
    ui.label(view.rqmod, { x = x, y = y, size = 18, color = accent(), id = "rqmod-latest" })
    y = y + 26
    if view.rqmod_notes then
      ui.label(view.rqmod_notes, { x = x, y = y, size = 15, id = "rqmod-notes" })
      y = y + 22
    end
  elseif view.rqmod_same then
    ui.label(view.rqmod_same, { x = x, y = y, size = 16, dim = true, id = "rqmod-same" })
    y = y + 26
  end
  y = y + 8
  ui.label(view.summary, { x = x, y = y, size = 16, id = "rqmod-mods" })
  y = y + 26
  local foot = 46
  local items = {}
  for i, r in ipairs(view.rows) do
    items[i] = { text = r.text, id = r.id, color = r.color, tip = r.tip }
  end
  if #items > 0 then
    ui.list(items, nil, { id = "mods", x = x, y = y, w = w, h = bottom - foot - 8 - y, row_h = 26 })
  end
  local fy = bottom - foot + 3
  if view.manager then
    local bw = 220
    ui.label(view.checked, { x = x, y = fy, w = w - bw - 16, h = 40, size = 15, id = "rqmod-checked" })
    if ui.button(T("updates.open"), { x = x + w - bw, y = fy, w = bw, id = "open-manager",
        tip = T("updates.open.tip", { path = view.manager }) }) then
      open_manager(view.manager)
    end
  else
    ui.label(view.checked, { x = x, y = fy, w = w, h = 40, size = 15, id = "rqmod-checked" })
  end
end

-- A switch of language builds the rows again when the page next draws.
priv.lang_own = priv.lang_own or {}
table.insert(priv.lang_own, function() view = nil end)

priv.config_engine_page({
  id = "rqmod",
  title = "RQ MOD",
  draw = draw,
  on_open = function()
    priv.updates_look()
    build()
  end,
})
