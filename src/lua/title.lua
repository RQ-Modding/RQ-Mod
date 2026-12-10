-- The RQ MOD Discord server from the title screen (loader 2.59.2): the engine's own, with or without
-- mods. A small Discord icon right of the version banner, at the bottom left of the main menu, while
-- the title waits for a choice (the banner's own rule). A click asks in the game's dialog
-- (rq.ui.confirm) whether to open the server's invite in the browser: Yes opens it, No leaves the
-- title as it was. Agents see the icon as the kit's button `button-rqmod-discord`.
-- "Update available" (2.85.0): while RQ Manager's file of what is newer (modloader_updates.c) names a
-- newer RQ MOD or a newer release of a mod found, the words right of the banner in the theme's
-- accent, with a tip naming what is newer, and the icon right of them; agents see `text-rqmod-update`.
-- The file is looked at again each time the title shows (read again only when it changed).
-- A language pack installed and not yet offered (2.90.0): asked once when the title first shows.
-- Run by modloader_uikit.c with rq, the kit (rq.uikit), its internals (title_banner: the banner's
-- box, or nil away from the title; discord_icon: the icon's CG number, 22 by 22, from
-- res/discord.png in the exe; open_url; interact and show) and the loader's private table
-- (updates_look and updates_note, set by modloader_updates.c after this part runs; lang_title,
-- set by lua/lang.lua).
local rq, ui, kit, priv = ...

local URL = "https://discord.gg/maCKqfTGne"
local QUESTION = "Open the official RQ MOD Discord server\nin your browser?\n" .. URL
local BOX = 24 -- the button; the icon is 22 by 22 in its middle
local GAP = 8  -- from the banner's text to the button
local UPDATE = "Update available"
local SIZE = 14 -- the banner's

local asking = false
local shown = false -- the title showed on the last update

rq.on_frame(function()
  local bx, by, bw, bh = kit.title_banner()
  if not bx then
    shown = false
    return
  end
  if not shown then
    shown = true
    if priv.updates_look then priv.updates_look() end
    -- 2.90.0: a language installed and not yet offered, asked once in the game's dialog
    -- (lua/lang.lua); the icon waits as while its own question shows.
    if priv.lang_title then
      asking = true
      local ok, err = pcall(priv.lang_title)
      asking = false
      if not ok then error(err, 0) end
    end
  end
  local x = bx + bw + GAP
  local note = priv.updates_note and priv.updates_note()
  if note then
    local a = ui.theme.accent or ui.themes.config.accent
    local style = { size = SIZE, r = a.r, g = a.g, b = a.b }
    local w = math.ceil(rq.hud.text_width(UPDATE, style))
    rq.hud.text(x, by, UPDATE, style)
    if not asking then
      kit.interact("rqmod-update", x, by, w, bh, false, { nav = false, tip = { header = UPDATE, text = note } })
    end
    kit.show("text", "rqmod-update", UPDATE, x, by, w, bh, { tip = note })
    x = x + w + GAP
  end
  local icon = kit.discord_icon()
  if icon == 0 then return end
  local y = by + (bh - BOX) // 2
  if asking then
    -- The game's dialog shows, and its loop runs every rq.on_frame callback: the icon stays, as a
    -- picture only.
    rq.hud.cg(x + 1, y + 1, icon)
    return
  end
  if ui.icon_button(icon, { x = x, y = y, w = BOX, h = BOX, id = "rqmod-discord", label = "RQ MOD Discord",
      tip = "The official RQ MOD server on Discord." }) then
    asking = true
    local ok, yes = pcall(rq.ui.confirm, QUESTION)
    asking = false
    if not ok then error(yes, 0) end -- the HUD logs it; the icon works again on the next click
    if yes then kit.open_url(URL) end
  end
end)
