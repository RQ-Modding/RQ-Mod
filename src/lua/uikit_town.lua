-- The town's parts of the kit (loader 2.81.0): the town tab's buttons on the hub, and a shop of a
-- mod's own (rq.uikit.shop).
--
-- The town tab's buttons: rq.gamebutton's "town" group keeps the entries; while Rance Castle is
-- shut its first shown entry is the castle's column itself (a button of the hub, gamebutton.lua),
-- and the others, or all of them while the castle is open, are buttons of the kit at the column's
-- foot, in the town tabs' look, drawn here from priv.town_buttons. This part's rq.on_frame runs
-- before the mods', so a mod's page drawn on the same update covers them; they are left out on an
-- update after one that drew a page (ui.page marks frame.page_n), and under the kit's cover (the
-- travel map).
--
-- The shop: a page over the hub (ui.page) with the mod's stock as the shop's item rows (item_list's
-- "shop" style: the price in the GOLD box), the keeper's picture and Frostbuy's balloon, BUY and
-- SELL tabs. A click on a row asks first (rq.ui.confirm, or the vault's own question for a sale,
-- rq.item.sell), from a job, so the page stays drawn under the game's dialog.
local rq, ui, kit, priv = ...
local hud = rq.hud
local show, play, id_of = kit.show, kit.play, kit.id_of
local frame, with = kit.frame, kit.with
local H = kit.hub
local floor, max, min = math.floor, math.max, math.min

-- ---- The town tab's buttons ----

-- As the hub's columns: the title plate of the castle's column at rest (11001, its ornaments kept and
-- its plain middle stretched over the castle's name), the castle's bright tab under the mouse (11005).
local town_style

local function style()
  if town_style then return town_style end
  local t = H.style_of("tabs", "town")
  town_style = { normal = { cg = 11001, src = { 4, 8, 248, 45 }, edge = { 32, 0, 32, 0 }, mid = { 36, 4 } },
    hover = t.normal, text = t.text, fit = t.fit, pad = t.pad }
  return town_style
end

-- priv.town_drawn: the buttons drawn on this update, by entry, for rq.gamebutton.groups().
rq.on_frame(function()
  priv.town_drawn = nil
  local list = priv.town_buttons and priv.town_buttons()
  if not list then return end
  if frame.covered then return end
  if frame.page_n and frame.page_n >= frame.n - 1 then return end
  local st = style()
  local drawn = {}
  for _, b in ipairs(list) do
    local id = id_of({ id = b.id }, "button")
    local _, clicked = H.styled(st, b.label, b.x, b.y, b.w, b.h, id, not b.enabled, nil,
      { nav = false, tip = b.tip })
    show("button", b.id, b.label, b.x, b.y, b.w, b.h, { disabled = not b.enabled })
    drawn[b.e] = b
    if clicked then priv.town_click(b.e) end
  end
  priv.town_drawn = drawn
end)

-- ---- A shop of a mod's own ----

-- The page (hub_page: 0,56 to 1024,592, padding 16): the title tab, then on the right the BUY and
-- SELL tabs over three of the shop's item rows (381 + the scroll bar's 22), on the left the keeper
-- standing on the page's foot and the balloon at Frostbuy's place.
local LIST_X, TABS_Y, LIST_Y, SHOWN = 605, 115, 166, 3
local TAB_W = 160
local LEFT_X, LEFT_W, FOOT_Y, TOP_Y = 16, 580, 576, 109
local BALLOON_X, BALLOON_Y = 24, 117
-- The count of an entry, in the black box the item rows' mark uses (+54,+98, 48 × 24).
local COUNT = { x = 54, y = 98, w = 48, h = 24, a = 210 }
local COUNT_TEXT = { font = "game", face = 258, size = 19, bold = true, r = 255, g = 255, b = 255 }
-- The vault (アイテム_存在 7), as rq.item.sell sells from it.
local VAULT = 7
local SPEC = { id = true, title = true, stock = true, keeper = true, say = true, sell = true, on_buy = true,
  on_sell = true }
local ENTRY = { item = true, price = true, count = true }

-- bad <- check or item_no <- ui.shop <- the mod's call
local function bad(msg) error("uikit.shop: " .. msg, 4) end

-- An entry's item number: a number the game has, or a mod item's id.
local function item_no(st, en, i)
  local it = en.item
  local key = it
  local no = st.nos[key]
  if no then return no end
  if math.type(it) == "integer" then
    no = it
  elseif type(it) == "string" and it ~= "" then
    no = rq.item.no(it)
    if not no then bad("stock[" .. i .. "]: no mod defined the item " .. it) end
  else
    bad("stock[" .. i .. "]: item must be an item number or a mod item's id")
  end
  local info = rq.item.info(no)
  if not info then bad("stock[" .. i .. "]: the game has no item " .. tostring(no)) end
  st.nos[key], st.infos[no] = no, info
  return no
end

local function check(spec)
  if type(spec) ~= "table" then bad("spec must be a table") end
  for k in pairs(spec) do
    if not SPEC[k] then
      bad("no field " .. tostring(k) .. ": id, title, stock, keeper, say, sell, on_buy and on_sell")
    end
  end
  if type(spec.stock) ~= "table" then bad("stock must be a list of entries") end
  if spec.title ~= nil and type(spec.title) ~= "string" then bad("title must be a text") end
  if spec.say ~= nil and type(spec.say) ~= "string" then bad("say must be a text") end
  if spec.keeper ~= nil and not (math.type(spec.keeper) == "integer" and spec.keeper > 0) then
    bad("keeper must be a CG number")
  end
  if spec.sell ~= nil and type(spec.sell) ~= "boolean" then bad("sell must be true or false") end
  if spec.on_buy ~= nil and type(spec.on_buy) ~= "function" then bad("on_buy must be a function") end
  if spec.on_sell ~= nil and type(spec.on_sell) ~= "function" then bad("on_sell must be a function") end
  for i, en in ipairs(spec.stock) do
    if type(en) ~= "table" then bad("stock[" .. i .. "] must be a table") end
    for k in pairs(en) do
      if not ENTRY[k] then bad("stock[" .. i .. "]: no field " .. tostring(k) .. ": item, price and count") end
    end
    if en.price ~= nil and not (math.type(en.price) == "integer" and en.price >= 0) then
      bad("stock[" .. i .. "]: price must be a whole number of 0 or more")
    end
    if en.count ~= nil and not (math.type(en.count) == "integer" and en.count >= 0) then
      bad("stock[" .. i .. "]: count must be a whole number of 0 or more")
    end
  end
end

-- For rq.town's places (town.lua): a shop's spec checked when the town is defined.
kit.shop_check = check

-- The BUY rows, made again when an entry's item changes; whether each can be bought, every update.
local function buy_rows(st, stock, gold)
  local rows = st.buy
  if not rows or #rows ~= #stock then
    rows = {}
    st.buy = rows
  end
  for i, en in ipairs(stock) do
    local no = item_no(st, en, i)
    local r = rows[i]
    if not r or r.no ~= no then
      local info = st.infos[no]
      r = { no = no, name = info.name, level = info.level, info = info.info, icon = info.icon,
        rank = info.rank, kind = info.kind, classes = info.classes, discard = info.discard }
      rows[i] = r
    end
    r.price = en.price or st.infos[no].price
    r.disabled = (en.count ~= nil and en.count <= 0) or gold < r.price
  end
  return rows
end

-- The vault's items the game lets go and the vault does not lock, as the stores sort them, with
-- what a sale gives for each (rq.item.sell: 100 for an item priced over 1000, else 10).
local function sell_rows(st)
  if st.sell_list and not st.sell_dirty then return st.sell_list end
  local call = rq.ain.call
  local list = {}
  for ii = 1, call("アイテム_数") do
    if call("アイテム_存在", ii) == VAULT and not call("アイテム_ＬＯＣＫ中", ii) and call("アイテム_破棄可能", ii) then
      list[#list + 1] = ii
    end
  end
  local mode = call("アイテムソートモード")
  if not (mode == 1 or (math.type(mode) == "integer" and mode > 10 and mode <= 28)) then mode = 1 end
  pcall(ui.item_sort, list, mode)
  local rows = {}
  for _, ii in ipairs(list) do
    local d = ui.item_data(ii)
    if d then
      local r = {}
      for k, v in pairs(d) do r[k] = v end
      r.ii = ii
      r.price = call("Ｉ価格", ii, -1) > 1000 and 100 or 10
      rows[#rows + 1] = r
    end
  end
  st.sell_list, st.sell_dirty = rows, false
  return rows
end

-- The count of each shown BUY row with one, over its icon.
local function counts(st, key, stock, x, y)
  local top = ui.state("itemlist:" .. key).top or 0
  for i = 1, SHOWN do
    local en = stock[top + i]
    if en and en.count ~= nil then
      local ry = y + (i - 1) * 128
      hud.rect(x + COUNT.x, ry + COUNT.y, COUNT.w, COUNT.h, 0, 0, 0, COUNT.a)
      hud.text(x + COUNT.x, ry + COUNT.y, "×" .. en.count,
        with(COUNT_TEXT, { w = COUNT.w, h = COUNT.h, align = "center", valign = "center" }))
    end
  end
end

-- As Frostbuy buys (T_EquipItem's purchase, T_Shop::buyItem): the question, the money taken and
-- counted as spent, the money bar's number blinking, the purchase sound.
local function buy(spec, st, en, row)
  local price = row.price
  if not rq.ui.confirm(priv.text("shop.purchase", { name = row.name })) then return end
  -- What may have changed while the question showed.
  if en.count ~= nil and en.count <= 0 then return end
  if rq.game.gold() < price then
    rq.ui.notice(priv.text("shop.no-money"))
    return
  end
  local ii, why = rq.item.give(row.no)
  if not ii then
    rq.log("rq.uikit.shop: " .. row.name .. " was not given: " .. tostring(why))
    return
  end
  rq.game.add_gold(-price)
  local call = rq.ain.call
  pcall(call, "消費金額＋", price)
  pcall(call, "数値点滅_開始")
  pcall(call, "効果音_アイテム購入")
  if en.count ~= nil then en.count = en.count - 1 end
  st.sell_dirty = true
  if spec.on_buy then spec.on_buy(en, ii) end
end

local function sell(spec, st, row)
  local ii, price = row.ii, row.price
  if not rq.item.sell(ii) then return end
  st.sell_dirty = true
  if spec.on_sell then spec.on_sell(ii, price) end
end

-- A purchase or a sale, in a job: the page stays drawn and takes nothing else meanwhile.
local function run(st, fn, ...)
  st.busy = true
  local args = table.pack(...)
  rq.spawn(function()
    local ok, err = pcall(fn, table.unpack(args, 1, args.n))
    st.busy = false
    if not ok then rq.log("rq.uikit.shop: " .. tostring(err)) end
  end)
end

---A shop of the mod's own over the hub. See rq.lua.
function ui.shop(spec)
  check(spec)
  local pid = spec.id ~= nil and spec.id or "shop"
  local st = ui.state("shop:" .. tostring(pid))
  st.nos, st.infos = st.nos or {}, st.infos or {}
  -- Each entry's item, at the call (kept by its value, so only a new one is looked up).
  for i, en in ipairs(spec.stock) do item_no(st, en, i) end
  local key = "shop-" .. tostring(pid)
  local stock = spec.stock
  local gold = rq.game.gold()
  local open = ui.page({ id = pid, title = spec.title or priv.text("shop.title") }, function()
    -- The keeper, shrunk to fit the left side (never grown), standing on the page's foot.
    if spec.keeper then
      local w, h = hud.cg_size(spec.keeper)
      if w and w > 0 and h > 0 then
        local s = min(1, LEFT_W / w, (FOOT_Y - TOP_Y) / h)
        local dw, dh = max(1, floor(w * s + 0.5)), max(1, floor(h * s + 0.5))
        hud.cg(LEFT_X + floor((LEFT_W - dw) / 2), FOOT_Y - dh, spec.keeper, { w = dw, h = dh })
      end
    end
    if spec.say and spec.say ~= "" then
      ui.balloon(spec.say, { x = BALLOON_X, y = BALLOON_Y, id = key .. "-say" })
    end
    local selling = false
    local list_y = LIST_Y
    if spec.sell ~= false then
      local tab = st.tab or 1
      local changed
      tab, changed = ui.tabs({ priv.text("shop.buy"), priv.text("shop.sell") }, tab, { x = LIST_X, y = TABS_Y, w = TAB_W, style = "town",
        id = key .. "-tab" })
      if changed then
        st.tab = tab
        if tab == 2 then st.sell_dirty = true end
      end
      selling = tab == 2
    end
    if selling then
      local rows = sell_rows(st)
      if #rows == 0 then
        ui.label(priv.text("shop.nothing-to-sell"), { x = LIST_X + 20, y = list_y + 20, w = 361 })
      end
      local i, _, _, _, chosen = ui.item_list(rows, st.sell_at, { x = LIST_X, y = list_y, shown = SHOWN,
        style = "shop", id = key .. "-sell", keys = true })
      st.sell_at = i
      if chosen and i and rows[i] and not st.busy then run(st, sell, spec, st, rows[i]) end
    else
      local rows = buy_rows(st, stock, gold)
      local i, _, _, _, chosen = ui.item_list(rows, st.buy_at, { x = LIST_X, y = list_y, shown = SHOWN,
        style = "shop", id = key .. "-buy", keys = true })
      st.buy_at = i
      counts(st, key .. "-buy", stock, LIST_X, list_y)
      if chosen and i and rows[i] and not rows[i].disabled and not st.busy then
        run(st, buy, spec, st, stock[i], rows[i])
      end
    end
  end)
  if not open then
    st.tab, st.buy, st.sell_list, st.buy_at, st.sell_at = nil, nil, nil, nil, nil
    st.nos, st.infos = {}, {}
  end
  return open
end
