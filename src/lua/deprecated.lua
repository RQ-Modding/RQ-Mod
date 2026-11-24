-- The calls rq.lua marks ---@deprecated (loader 2.70.0). Each keeps working as before; the first
-- time a mod calls one, priv.deprecated writes one line to rqmod.log with the mod, the call and what
-- to use instead (the log file only: the console shows a player mods they did not write).
--
-- A deprecated call stays in every 2.x. 3.0.0 removes only calls deprecated first, and keeps each
-- working where it can as a shim: the same note, on the console too.
--
-- This wraps the deprecated calls written in C. It runs last when rq is built, after
-- guard_game_calls (which wraps C functions only) and before any mod, so every mod sees the
-- wrapped calls. A C function's errors carry no position, so the wrap changes none. A call written
-- in Lua calls priv.deprecated itself (lua/skilllist.lua), so that its errors still point at the
-- mod's line.
local rq, priv = ...

local note = priv.deprecated

local function wrap(module, name, instead)
  local t = rq[module]
  local fn = t and t[name]
  if type(fn) ~= "function" then
    rq.log(string.format("deprecated: rq.%s.%s is missing", module, name))
    return
  end
  local call = "rq." .. module .. "." .. name
  t[name] = function(...)
    note(call, instead)
    return fn(...)
  end
end

-- The installs that only place hooks: since 2.35.0 each call that needs a hook places it.
local NOT_NEEDED = "no longer needed, the first call that needs its hook places it (2.35.0); remove the call"
for _, c in ipairs({
  { "chest", "install" }, { "orb", "install" }, { "skill", "install" }, { "chara", "install" },
  { "combat", "install" }, { "counter", "install" }, { "shop", "install" }, { "battle", "install" },
  { "battle", "install_flame" },
}) do
  wrap(c[1], c[2], NOT_NEEDED)
end
wrap("saves", "install", "no longer needed, the engine places its hook when the game starts; remove the call")

-- rq.orb's older names for rq.party and rq.chara (2.35.0).
wrap("orb", "roster", "use rq.party.roster, whose rows call max_hp hp_max")
wrap("orb", "get_state", "use rq.party.state")
wrap("orb", "set_state", "use rq.party.set_state, which checks the move")
wrap("orb", "set_status", "use rq.chara.set(iic, { status = n })")
wrap("orb", "get_hp", "use rq.chara.get(iic).hp")
wrap("orb", "get_max_hp", "use rq.chara.get(iic).hp_max")
wrap("orb", "set_hp", "use rq.chara.set(iic, { hp = n })")
wrap("orb", "full_heal", "use rq.chara.heal, after rq.chara.set(iic, { status = 0 }) for a downed character")
