-- rq.scene.credits (loader 2.79.0): a roll of the mod's own, in the look and the time of the game's
-- staff roll (CStaffRoll, played by エンドロール at the game's endings).
--
-- The game's roll: its background (CG 10600, or 10601 without Magnum) fades in over 10 s on a
-- black screen while music 104 plays once; from 15.5 s a page every 10.1 s, each sliding in for
-- 1050 ms (eased out, a quartic), held 8000 ms and sliding out for 1050 ms (eased in): the staff on
-- the right (x 550, up from the bottom), a character on the left (x 173, down from the top), the
-- character's text fading in from 500 ms into the hold. A staff entry is a name in the game's font
-- 257 at 34 px, green (140, 255, 100) over "≪name≫―――" in (0, 190, 100) a pixel down and right,
-- then its lines 48 px in and 62 px down, 34 px apart (30 px when a line is over 25 bytes); a page
-- holds its entries centred, each 62 + 34 a line + 56 px high. A left click asks "Abridge staff
-- roll?" and stops the clock while it asks; the game's skip mode runs it 100 ms a frame faster.
-- At the end, a second's wait, the logo sliding in, 10 s held, the music faded out.
--
-- Here the pages are built from the mod's sections, the character beside each page from its cast,
-- drawn on the HUD's top layer by the callback below while the roll's own loop runs the game's
-- frame (UpdateView, as CStaffRoll does), so it waits as a scene's step waits: in a scene, a job,
-- a quest's run or any callback the game waits under, not straight in rq.on_frame.
local rq, priv = ...
local call = rq.ain.call
local hud = rq.hud

local W, H = 1024, 768
local INTRO, PAGE = 15500, 10100           -- the first page's start, a page's length (ms)
local SLIDE, HOLD_END = 1050, 9050         -- a slide's length; the hold's end in a page
local STAFF_X, CAST_X = 550, 173
local GREEN = { 140, 255, 100 }
local SHADE = { r = 0, g = 190, b = 100 }
local BACK_TAIL = "≫―――――――――――――"
local ROOM = W - STAFF_X - 48 - 8          -- a line's width before it is made smaller
local MAX_LINES = 14                       -- a section's lines on one page
local MAX_PAGE_H = 640                     -- a page's entries, at most
local MAX_ENTRIES = 4                      -- the game's pages hold up to four
local TEXT_W, TEXT_H, TEXT_SIZE, TEXT_SPACE = 478, 305, 32, -4
local ASK = "Abridge staff roll?"          -- the game's own question

local roll                                -- what the callback draws; nil when no roll plays

local function int(v) return math.type(v) == "integer" end

-- The bytes a text takes in the game's code (Shift JIS): one for ASCII and the half-width kana,
-- two for the rest; the game makes a staff entry's lines smaller past 25.
local function game_bytes(s)
  local n = 0
  for _, cp in utf8.codes(s) do
    n = n + ((cp < 0x80 or (cp >= 0xFF61 and cp <= 0xFF9F)) and 1 or 2)
  end
  return n
end

local function lines_of(v, who)
  local out = {}
  local function add(s)
    for line in (s .. "\n"):gmatch("(.-)\r?\n") do out[#out + 1] = line end
  end
  if type(v) == "string" then
    add(v)
  elseif type(v) == "table" then
    for i, s in ipairs(v) do
      if type(s) ~= "string" then error(who .. "[" .. i .. "] must be a text", 0) end
      add(s)
    end
  else
    error(who .. " must be a text or a list of texts", 0)
  end
  return out
end

local function text_ok(s, who, most)
  if type(s) ~= "string" then error(who .. " must be a text", 0) end
  if #s > most then error(who .. " is over " .. most .. " bytes", 0) end
  if not utf8.len(s) then error(who .. " is not UTF-8", 0) end
end

local function game_style(face, size, extra)
  local st = { font = "game", face = face, size = size }
  if extra then for k, v in pairs(extra) do st[k] = v end end
  return st
end

-- The game draws the staff and the logo as parts texts, each letter at the font's own advance:
-- narrower than its letter-by-letter texts at spacing 1, its full-width letters 22 px apart at 34
-- px (the line of dashes solid). These two come near it in the game's font (measured on the
-- game's roll: its lines' widths within 3%).
local STAFF_SPACE, STAFF_SPACING = -12, 0.5

local function staff_style(size, extra)
  local st = game_style(257, size, extra)
  st.space, st.spacing = math.floor(STAFF_SPACE * size / 34 + 0.5), STAFF_SPACING
  return st
end

-- A size at which every line fits `room`, from `size` down to 16.
local function fit(lines, size, room)
  local widest = 0
  for _, s in ipairs(lines) do
    local w = hud.text_width(s, staff_style(size))
    if w > widest then widest = w end
  end
  if widest <= room then return size end
  return math.max(16, math.floor(size * room / widest))
end

-- ---- a character's text, as the game's text box lays it out ----
--
-- CCharcterSlider's box is a T_DrawText of 478 by 305 at font 256, 32 px, line space -4, its
-- texts wrapped by the game's WordWrapText (a line that fits at spacing 1 keeps it; one that fits
-- at 0.5 is spaced to fit; else it breaks after the last word that fits at 0.5 and is spaced to
-- fill up to 1.5), the font made 2 px smaller while the lines are more than GetMaxLines allows, the
-- lines centred in the box by the font's optical top and bottom. The measures are the game's
-- MeasureText and MeasureTextUntilPixel over its kerning tables (Advances256), in Lua, with the
-- game's 32-bit floats; without the tables, the game's MeasureText through rq.hud.text_width.

local function f32(v) return (string.unpack("f", string.pack("f", v))) end
local function trunc(v) return v >= 0 and math.floor(v) or math.ceil(v) end
local function tdiv(a, b) return trunc(a / b) end

local fonts = {}
local function game_font(face)
  local f = fonts[face]
  if f ~= nil then return f end
  local g = rq.ain.global
  local ok, got = pcall(function()
    local t = { size = g("DefaultFontSize" .. face), spacing = g("DefaultSpacing" .. face),
      top = g("OpticalTop" .. face), bottom = g("OpticalBottom" .. face), adv = {} }
    for i = 0, 96 * 96 - 1 do t.adv[i] = g("Advances" .. face, i) end
    return t
  end)
  f = ok and got or false
  if not ok then rq.log("rq.scene.credits: the game's kerning tables were not read: " .. tostring(got)) end
  fonts[face] = f
  return f
end

-- The text as the game's characters: an ASCII code, a half-width kana's byte (0xA5 read as 'e',
-- as GetCharFromText does), else 256 for a full-width one.
local function game_chars(s)
  local out = {}
  for _, cp in utf8.codes(s) do
    local c
    if cp < 0x80 then c = cp
    elseif cp >= 0xFF61 and cp <= 0xFF9F then c = cp - 0xFF61 + 0xA1
    else c = 256 end
    if c == 0xA5 then c = 101 end
    out[#out + 1] = c
  end
  return out
end

local function chars_text(s, from, to)
  local a = utf8.offset(s, from)
  local b = utf8.offset(s, to + 1)
  return s:sub(a, b and b - 1 or -1)
end

-- The game's MeasureText(text, true) (excl = true) at the font, size and spacing given.
local function measure(f, size, spacing, s, ch)
  if not f then
    return hud.text_width(s, { font = "game", face = 256, size = size, space = 0, spacing = spacing,
      measure = true })
  end
  local n = #ch
  if n == 0 then return 0 end
  local scale = f32(size / f.size)
  local sp = f32(spacing * f.spacing)
  local x = 0
  local c = ch[1]
  if c >= 32 and c < 127 then x = x - trunc(f32(f.adv[95 + (c - 32) * 96] * scale)) end
  for i = 1, n do
    local nc = ch[i + 1] or 32
    if c >= 32 and c <= 127 then
      local idx = (nc >= 32 and nc < 127) and ((c - 32) + (nc - 32) * 96) or (c - 32)
      local a = f32(f.adv[idx] + sp)
      if i == n then a = f32(a - sp) end
      x = x + trunc(f32(f32(a * scale) + 0.5))
    elseif c > 127 then
      x = x + ((c >= 161 and c <= 223) and size // 2 or size)
    end
    c = nc
  end
  return x
end

-- The game's MeasureTextUntilPixel: how many characters fit in max_w.
local function until_pixel(f, size, spacing, s, ch, max_w)
  local n = #ch
  if n == 0 then return 0 end
  if not f then
    local k = 0
    while k < n and measure(nil, size, spacing, chars_text(s, 1, k + 1)) <= max_w do k = k + 1 end
    return k
  end
  local scale = f32(size / f.size)
  local sp = f32(spacing * f.spacing)
  local x = 0
  local c = ch[1]
  if c >= 32 and c < 127 then x = x - trunc(f32(f.adv[95 + (c - 32) * 96] * scale)) end
  for i = 1, n do
    local nc = ch[i + 1] or 32
    local ia = 0
    if c >= 32 and c <= 127 then
      local idx = (nc >= 32 and nc < 127) and ((c - 32) + (nc - 32) * 96) or (c - 32)
      local a = f32(f.adv[idx] + sp)
      if i == n then a = f32(a - sp) end
      ia = trunc(f32(f32(a * scale) + 0.5))
    elseif c > 127 then
      ia = (c >= 161 and c <= 223) and size // 2 or size
    end
    if x + ia > max_w then return i - 1 end
    x = x + ia
    c = nc
  end
  return n
end

-- FitText3: the widest spacing in twentieths from min_s to max_s at which the text fits.
local function fit_spacing(f, size, s, ch, max_w, max_s, min_s)
  local s1, s2 = math.floor(min_s * 20 + 0.5), math.floor(max_s * 20 + 0.5)
  while true do
    local si = (s1 + s2) // 2
    if si == s1 then return si / 20 end
    if measure(f, size, si / 20, s, ch) <= max_w then s1 = si else s2 = si end
  end
end

-- WordWrapText2 on one line of the text, into lines and their spacings.
local function wrap_line(f, size, text, lines, spacings, max_w)
  while true do
    local ch = game_chars(text)
    local n = #ch
    local fit1 = until_pixel(f, size, 1.0, text, ch, max_w)
    if fit1 == n then
      lines[#lines + 1], spacings[#spacings + 1] = text, 1.0
      return
    end
    local fit05 = until_pixel(f, size, 0.5, text, ch, max_w)
    if fit05 == n then
      lines[#lines + 1], spacings[#spacings + 1] = text, fit_spacing(f, size, text, ch, max_w, 1.0, 0.5)
      return
    end
    local i = math.max(0, fit05 - 1)           -- 0-based, as the game's
    local c = ch[i + 1]
    while c > 32 and c < 128 and i > 0 do i = i - 1; c = ch[i + 1] end
    while c <= 32 and i > 0 do i = i - 1; c = ch[i + 1] end
    if i == 0 then i = fit05 - 1 end
    i = math.max(1, i + 1)                     -- a letter wider than the box still goes on
    local line = chars_text(text, 1, i)
    lines[#lines + 1] = line
    spacings[#spacings + 1] = fit_spacing(f, size, line, game_chars(line), max_w, 1.5, 0.5)
    while i < n and ch[i + 1] <= 32 do i = i + 1 end
    if i >= n then return end
    text = chars_text(text, i + 1, n)
  end
end

local function wrap_text(f, size, text, max_w)
  local lines, spacings = {}, {}
  for part in (text .. "\n"):gmatch("(.-)\n") do wrap_line(f, size, part, lines, spacings, max_w) end
  return lines, spacings
end

-- The box's lines: each { text, spacing, y } from the box's top, and the font size.
local function text_box(text)
  local f = game_font(256)
  text = text:gsub("\r\n", "\n"):gsub("%-%-", "―")
  local top, bottom = f and f.top or 11.941, f and f.bottom or 39.247
  local fsize = f and f.size or 48.0
  local function optical(size)
    return f32(top * size / fsize), f32(bottom * size / fsize)
  end
  local size, lines, spacings, most, ls
  for s = TEXT_SIZE, 12, -2 do
    ls = tdiv(TEXT_SPACE * s, TEXT_SIZE)
    local ot, ob = optical(s)
    local oh = trunc(ob + 0.5) - trunc(ot + 0.5)
    most = tdiv(TEXT_H + ls + (s - oh), s + ls)
    lines, spacings = wrap_text(f, s, text, TEXT_W)
    size = s
    if #lines <= most then break end
  end
  local h = select(2, hud.text_width(" ", { font = "game", face = 256, size = size, space = 0 })) or size
  local out, y = {}, 0
  for i, line in ipairs(lines) do
    out[i] = { text = line, spacing = spacings[i] }
    y = y + h + ls
    if y > TEXT_H or i >= most then break end
  end
  local ot, ob = optical(size)
  local oT, oB = trunc(ot + 0.5), trunc(ob + 0.5)
  local nh = h * #out + TEXT_SPACE * (#out - 1)
  local y2 = tdiv(TEXT_H - (nh - oT - (size - oB)) + 1, 2) - oT
  for _, l in ipairs(out) do
    l.y = y2
    y2 = y2 + h + ls
  end
  return { size = size, lines = out }
end

-- The pages: each a list of entries (a title and its lines, its size and its height) and its
-- cast entry. A section past MAX_LINES lines goes on over pages under the same title.
local function build(sections, cast)
  local pages, page, used = {}, nil, 0
  local function new_page()
    page = { entries = {} }
    pages[#pages + 1] = page
    used = 0
  end
  for _, s in ipairs(sections) do
    local chunks = {}
    for first = 1, math.max(1, #s.lines), MAX_LINES do
      local chunk = {}
      for k = first, math.min(#s.lines, first + MAX_LINES - 1) do chunk[#chunk + 1] = s.lines[k] end
      chunks[#chunks + 1] = chunk
    end
    local tsize = fit({ "　" .. s.title }, 34, W - STAFF_X - 8)
    for ci, chunk in ipairs(chunks) do
      local long = false
      for _, l in ipairs(chunk) do
        if game_bytes(l) > 25 then long = true end
      end
      local base = long and 30 or 34          -- the game's size for a section with a long line
      local size = fit(chunk, base, ROOM)
      local h = 62 + 34 * #chunk + 56
      if not page or (#page.entries > 0 and ((ci == 1 and s.page) or #page.entries >= MAX_ENTRIES
          or used + h > MAX_PAGE_H)) then
        new_page()
      end
      page.entries[#page.entries + 1] = { title = s.title, lines = chunk, size = size, step = base, tsize = tsize, h = h }
      used = used + h
    end
  end
  for i = #pages + 1, #cast do pages[i] = { entries = {} } end
  for i, c in ipairs(cast) do
    pages[i].cast = { face = c.face, name = c.name, box = c.text and c.text ~= "" and text_box(c.text) }
  end
  for _, p in ipairs(pages) do
    local total = 0
    for _, e in ipairs(p.entries) do total = total + e.h end
    local y = (H - total) // 2
    for _, e in ipairs(p.entries) do
      e.y = y
      y = y + e.h
    end
  end
  return pages
end

local function check(spec)
  if type(spec) ~= "table" then error("expected a table: { sections = { ... } }", 0) end
  local known = { sections = true, cast = true, background = true, music = true, logo = true,
    speed = true, skip = true }
  for k in pairs(spec) do
    if not known[k] then error("no field " .. tostring(k) .. " (sections, cast, background, music, "
      .. "logo, speed, skip)", 0) end
  end
  local sections, cast = {}, {}
  if spec.sections ~= nil then
    if type(spec.sections) ~= "table" then error("sections must be a list", 0) end
    if #spec.sections > 500 then error("sections: at most 500", 0) end
    for i, s in ipairs(spec.sections) do
      local who = "sections[" .. i .. "]"
      if type(s) ~= "table" then error(who .. " must be a table: { title, names }", 0) end
      for k in pairs(s) do
        if k ~= "title" and k ~= "names" and k ~= "page" then
          error(who .. ": no field " .. tostring(k) .. " (title, names, page)", 0)
        end
      end
      text_ok(s.title, who .. ".title", 200)
      if s.title == "" then error(who .. ".title is empty", 0) end
      local lines = s.names == nil and {} or lines_of(s.names, who .. ".names")
      if #lines > 200 then error(who .. ".names: at most 200 lines", 0) end
      for k, l in ipairs(lines) do text_ok(l, who .. ".names[" .. k .. "]", 200) end
      if s.page ~= nil and type(s.page) ~= "boolean" then error(who .. ".page must be true or false", 0) end
      sections[i] = { title = s.title, lines = lines, page = s.page == true }
    end
  end
  if spec.cast ~= nil then
    if type(spec.cast) ~= "table" then error("cast must be a list", 0) end
    if #spec.cast > 500 then error("cast: at most 500", 0) end
    for i, c in ipairs(spec.cast) do
      local who = "cast[" .. i .. "]"
      if type(c) ~= "table" then error(who .. " must be a table: { face, name, text }", 0) end
      for k in pairs(c) do
        if k ~= "face" and k ~= "name" and k ~= "text" then
          error(who .. ": no field " .. tostring(k) .. " (face, name, text)", 0)
        end
      end
      if c.face ~= nil and (not int(c.face) or c.face < 1) then
        error(who .. ".face must be a CG number (a game face or rq.image.add's)", 0)
      end
      if c.face and not hud.cg_size(c.face) then error(who .. ".face: no CG " .. c.face, 0) end
      if c.name ~= nil then text_ok(c.name, who .. ".name", 200) end
      if c.text ~= nil then text_ok(c.text, who .. ".text", 2000) end
      cast[i] = { face = c.face, name = c.name, text = c.text }
    end
  end
  if #sections == 0 and #cast == 0 then error("nothing to roll: give sections or cast", 0) end
  local bg = spec.background
  if bg == nil then bg = 10600 end
  if bg ~= false then
    if not int(bg) or bg < 1 then error("background must be a CG number or false", 0) end
    if not hud.cg_size(bg) then error("background: no CG " .. bg, 0) end
  end
  local music = spec.music
  if music == nil then music = 104 end
  if music ~= false then
    if not int(music) and type(music) ~= "string" then
      error("music must be a track number, a path in the mod's folder or false", 0)
    end
    local ok, r = pcall(priv.fight_music_check, music)
    if not ok then error("music: " .. tostring(r), 0) end
    music = r
  end
  if spec.logo ~= nil then
    text_ok(spec.logo, "logo", 200)
    if spec.logo == "" then error("logo is empty", 0) end
  end
  local speed = spec.speed
  if speed == nil then speed = 1 end
  if type(speed) ~= "number" or speed ~= speed or speed < 0.25 or speed > 10 then
    error("speed must be a number from 0.25 to 10", 0)
  end
  if spec.skip ~= nil and type(spec.skip) ~= "boolean" then error("skip must be true or false", 0) end
  return { sections = sections, cast = cast, bg = bg, music = music, logo = spec.logo,
    speed = speed + 0.0, skip = spec.skip ~= false }
end

local function track_now()
  local ok, no = pcall(call, "音楽再生中番号取得")
  return ok and int(no) and no > 0 and no or nil
end

-- ---- drawing ----

-- Eased out (等減速): from 768 down to 0 over a slide; eased in (等加速): from 0 up to 768.
local function ease_in(u) return math.floor(768 * (1 - u / SLIDE) ^ 4) end
local function ease_out(u) return math.floor(768 * (u / SLIDE) ^ 4) end

local function draw_entry(e, dy, a)
  local y = e.y + dy
  if y > H or y + e.h < 0 then return end
  local st = staff_style(e.tsize, { r = SHADE.r, g = SHADE.g, b = SHADE.b, a = a })
  hud.text(STAFF_X + 1, y + 1, "≪" .. e.title .. BACK_TAIL, st)
  st.r, st.g, st.b = GREEN[1], GREEN[2], GREEN[3]
  hud.text(STAFF_X, y, "　" .. e.title, st)
  local ls = staff_style(e.size, { r = GREEN[1], g = GREEN[2], b = GREEN[3], a = a,
    shadow = { x = 1, y = 1, r = SHADE.r, g = SHADE.g, b = SHADE.b } })
  for k, line in ipairs(e.lines) do
    if line ~= "" then hud.text(STAFF_X + 48, y + 62 + e.step * (k - 1), line, ls) end
  end
end

local function draw_cast(c, dy, a, ta)
  local y = dy
  if c.face then hud.cg(CAST_X + 13, y + 177, c.face, { alpha = a }) end
  hud.cg(CAST_X + 1, y + 165, 50006, { alpha = a })
  hud.cg(CAST_X, y + 416, 50007, { alpha = a })
  if c.name and c.name ~= "" then
    hud.text(CAST_X + 111 - 150, y + 436 - 20, c.name, game_style(256, 26,
      { r = 255, g = 245, b = 100, a = a, w = 300, h = 40, align = "center", valign = "center" }))
  end
  if ta > 0 and c.box then
    local st = game_style(256, c.box.size, { r = 240, g = 255, b = 215, a = math.floor(ta * a / 255),
      space = 0 })
    for _, line in ipairs(c.box.lines) do
      if line.text ~= "" then
        st.spacing = line.spacing
        hud.text(45, y + 460 + line.y, line.text, st)
      end
    end
  end
end

local function draw()
  local r = roll
  local a = r.alpha
  hud.capture_mouse()
  if r.black > 0 then hud.rect(0, 0, W, H, 0, 0, 0, math.floor(r.black * a / 255)) end
  if r.bg and r.bg_alpha > 0 then
    hud.cg(0, 0, r.bg, { alpha = math.floor(r.bg_alpha * a / 255) })
  end
  local p = r.page and r.pages[r.page]
  if p then
    if p.cast then draw_cast(p.cast, r.cast_dy, a, r.text_alpha) end
    for _, e in ipairs(p.entries) do draw_entry(e, r.staff_dy, a) end
  end
  if r.logo_dy then
    local y = (H - 40) // 2 + r.logo_dy
    local st = staff_style(40, { r = SHADE.r, g = SHADE.g, b = SHADE.b, a = a })
    hud.text(STAFF_X + 2, y + 2, r.logo, st)
    st.r, st.g, st.b = GREEN[1], GREEN[2], GREEN[3]
    hud.text(STAFF_X, y, r.logo, st)
  end
end

rq.on_frame(function()
  if roll then hud.top(draw) end
end)

-- ---- the roll ----

-- Where the roll is at time t (ms of the game's roll): the page, its slides and the fades.
local function place(r, t)
  r.black = t < 1000 and math.floor(255 * t / 1000) or 255
  r.bg_alpha = math.min(255, math.floor(0.0255 * t))
  r.page, r.logo_dy = nil, nil
  if t < INTRO then return "intro" end
  local n = math.floor((t - INTRO) / PAGE)
  if n < #r.pages then
    local u = t - INTRO - n * PAGE
    r.page = n + 1
    if u < SLIDE then
      local y = ease_in(u)
      r.staff_dy, r.cast_dy, r.text_alpha = y, -y, 0
    elseif u < HOLD_END then
      local f = (u - SLIDE) / 16 - 500 / 16
      r.staff_dy, r.cast_dy = 0, 0
      r.text_alpha = math.max(0, math.min(255, math.floor(8.5 * f)))
    else
      local y = ease_out(u - HOLD_END)
      r.staff_dy, r.cast_dy, r.text_alpha = -y, y, 255
    end
    return "pages"
  end
  local e = t - INTRO - #r.pages * PAGE
  if not r.logo then return e < 1000 and "after" or "done" end
  if e < 1000 then return "after" end
  e = e - 1000
  r.logo_dy = e < SLIDE and ease_in(e) or 0
  if e < SLIDE + 10000 then return "logo" end
  return "done"
end

function rq.scene.credits(spec)
  if roll then error("rq.scene.credits: a roll already plays", 2) end
  -- Straight in an rq.on_frame callback, the game's frame would run that callback again inside
  -- the roll; a coroutine (a job, a mod's own) or a scene is left where it is while the roll runs.
  local _, main = coroutine.running()
  if main and priv.frame_direct() and priv.scene_depth() == 0 then
    error("rq.scene.credits: it waits in the game: call it in a scene, a job from rq.spawn or a "
      .. "quest's run, not straight from rq.on_frame", 2)
  end
  local ok, s = pcall(check, spec)
  if not ok then error("rq.scene.credits: " .. tostring(s), 2) end
  local t0 = rq.time_ms()
  local pages = build(s.sections, s.cast)
  local r = { pages = pages, bg = s.bg ~= false and s.bg or nil, logo = s.logo, alpha = 255,
    black = 0, bg_alpha = 0, staff_dy = 0, cast_dy = 0, text_alpha = 0 }
  local built = rq.time_ms() - t0
  local before = s.music and track_now()
  local played, skipped, reached = true, false, 0
  roll = r
  local run_ok, err = pcall(function()
    if s.music then priv.music_once(s.music, 104) end
    local start = rq.time_ms()
    local extra, paused = 0.0, 0
    local function now()
      return (rq.time_ms() - start - paused) * s.speed + extra
    end
    while true do
      local t = now()
      local at = place(r, t)
      if r.page and r.page > reached then reached = r.page end
      if at == "done" then break end
      call("UpdateView", true)
      if at == "pages" then
        if call("未読スキップ中確認") then extra = extra + 100 end
        local _, _, _, _, pressed = rq.input.mouse()
        if pressed and s.skip then
          local asked = rq.time_ms()
          local yes = call("選択_確認", priv.game_text(ASK), 2, priv.game_text("Yes"), priv.game_text("No"), -1, -1, false)
          paused = paused + (rq.time_ms() - asked)
          if yes then
            played, skipped = false, true
            break
          end
        end
      end
    end
    -- A second's fade out of everything, with the music.
    if s.music then pcall(call, "音楽", 0, 1, math.floor(1000 / s.speed)) end
    local from = rq.time_ms()
    while true do
      local e = (rq.time_ms() - from) * s.speed
      if e >= 1000 then break end
      r.alpha = math.floor(255 * (1 - e / 1000))
      call("UpdateView", true)
    end
  end)
  roll = nil
  if s.music and before and track_now() ~= before then pcall(call, "音楽", before, -1, -1) end
  if not run_ok then error(err, 0) end
  rq.log(string.format("rq.scene.credits: pages %d (laid out in %d ms), %s at page %d after %.1f s",
    #pages, built, skipped and "skipped" or "played", reached, (rq.time_ms() - t0) / 1000))
  return played
end
