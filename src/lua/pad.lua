-- The gamepad's places that need the game's own code (loader 2.84.0).
--
-- A quest's map: the game walks the party by its arrows as by a mouse held toward one of eight
-- points round the view's middle (T_Player@checkDownArrow starts the walk with
-- ３Ｄキャラ_マウス移動開始, checkClickArrow goes on with it through ３Ｄキャラ_マウス移動中, 100 pixels
-- from 408,308); the walk takes only the point's direction from the middle (CPlayer@CalcMoveVec).
-- The left stick holds those arrows (pad.c), so it walks in the game's eight ways by itself; while
-- it does, an after hook on each function gives the point the stick's own direction, so the party
-- walks the way the stick points.
--
-- A fight: its selection shown the mouse's way (the skills of the one choosing, "Display all
-- actions" off) reads no arrow at all (T_BattleSelect@checkKey reads them only in the other way,
-- which Q or that button turns on). While the pad holds an arrow, a before hook on checkKey turns
-- the selection the keys' way, as Q does, so the arrow moves its cursor at once; the game keeps
-- the choice, as it keeps Q's.
--
-- The hooks stand only while they are needed: rq_pad_tick (modloader_pad.c) calls priv.pad_tick
-- when the left stick comes in and goes out and when the pad's arrows are held and let go, and
-- nothing runs for a pad at rest.
local rq, priv = ...
local call, global, method, hook = rq.ain.call, rq.ain.global, rq.ain.method, rq.ain.hook

local MID_X, MID_Y, REACH = 408, 308, 100

local walk_offs, fight_off = nil, nil

local function aim(h)
  if not h.result then
    return
  end
  local x, y = rq.pad.stick("left")
  local m = math.sqrt(x * x + y * y)
  if m <= 0 then
    return
  end
  call("３Ｄキャラ_マウス移動中", MID_X + math.floor(REACH * x / m + 0.5),
    MID_Y + math.floor(REACH * y / m + 0.5))
end

-- The keys' way, and its first cursor where the game puts it when a selection starts that way
-- (T_BattleSelect@checkSelect: setCursor(0), the skill it defaults to): an arrow moves from a
-- selected button only, so this first arrow shows the cursor, as a menu's first arrow does.
local function keys_way()
  local ok, mode = pcall(global, "g_sBattleSelect", "m_nSkillMode")
  if ok and mode == 0 then
    local sel = { "g_sBattleSelect" }
    method(sel, "T_BattleSelect@setSkillMode", 1)
    local id = method(sel, "T_BattleSelect@setCursor", 0)
    if type(id) == "number" and id > 0 then
      method(sel, "T_BattleSelect@setSelect", id, true)
    end
  end
end

function priv.pad_tick(stick, arrow)
  if stick and not walk_offs then
    walk_offs = {
      hook("T_Player@checkDownArrow", { after = aim }),
      hook("T_Player@checkClickArrow", { after = aim }),
    }
  elseif not stick and walk_offs then
    for _, off in ipairs(walk_offs) do
      off()
    end
    walk_offs = nil
  end
  if arrow and not fight_off then
    fight_off = hook("T_BattleSelect@checkKey", { before = keys_way })
  elseif not arrow and fight_off then
    fight_off()
    fight_off = nil
  end
end
