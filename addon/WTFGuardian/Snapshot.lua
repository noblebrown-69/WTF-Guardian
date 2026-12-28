-- WTF Guardian: capturing keybindings and macros, history, wipe detection.

local WG = WTFGuardian
local Call = function(...) return WG.Call(...) end

local MAX_GLOBAL_MACROS = 120
local MAX_CHAR_MACROS = 18

-- Keybindings --------------------------------------------------------------

local function readBindings()
  local out = {}
  local n = Call(GetNumBindings) or 0
  for i = 1, n do
    local cmd, _, k1, k2, k3, k4 = Call(GetBinding, i)
    if type(cmd) == "string" then
      local keys = {}
      for _, k in ipairs({ k1, k2, k3, k4 }) do
        if type(k) == "string" and k ~= "" then keys[#keys + 1] = k end
      end
      out[#out + 1] = { cmd = cmd, keys = keys }
    end
  end
  return out
end

local function boundCount(list)
  local n = 0
  for _, b in ipairs(list or {}) do
    if b.keys and #b.keys > 0 then n = n + 1 end
  end
  return n
end
WG.BoundCount = boundCount

-- Reads the active binding set, and the other set too when the client lets
-- us switch sets outside combat. Always switches back.
function WG.CaptureBindings()
  local current = Call(GetCurrentBindingSet) or WG.SET_ACCOUNT
  local sets = {}
  sets[current] = readBindings()
  if not WG.InCombat() and type(LoadBindings) == "function" and type(GetCurrentBindingSet) == "function" then
    local other = current == WG.SET_ACCOUNT and WG.SET_CHARACTER or WG.SET_ACCOUNT
    if pcall(LoadBindings, other) and Call(GetCurrentBindingSet) == other then
      sets[other] = readBindings()
    end
    if Call(GetCurrentBindingSet) ~= current then
      pcall(LoadBindings, current)
    end
  end
  return sets, current
end

-- Macros -------------------------------------------------------------------

local function readMacroRange(first, last)
  local out = {}
  for i = first, last do
    local name, icon, body = Call(GetMacroInfo, i)
    if type(name) == "string" and name ~= "" then
      out[#out + 1] = { name = name, icon = icon, body = body or "" }
    end
  end
  return out
end

function WG.CaptureMacros()
  local gMax = MAX_ACCOUNT_MACROS or MAX_GLOBAL_MACROS
  local cMax = MAX_CHARACTER_MACROS or MAX_CHAR_MACROS
  return {
    global = readMacroRange(1, gMax),
    char = readMacroRange(gMax + 1, gMax + cMax),
  }
end

function WG.MacroCount(macros)
  if not macros then return 0 end
  return #(macros.global or {}) + #(macros.char or {})
end

-- Snapshots ----------------------------------------------------------------

function WG.Capture(reason)
  local sets, current = WG.CaptureBindings()
  return {
    t = time(),
    reason = reason or "manual",
    char = WG.CharKey(),
    activeSet = current,
    bindings = sets,
    macros = WG.CaptureMacros(),
    healthy = true,
  }
end

-- Newest healthy snapshot, optionally for one character.
function WG.LastHealthy(charKey)
  for _, s in ipairs(WG.db.snapshots) do
    if s.healthy and (not charKey or s.char == charKey) then return s end
  end
  return nil
end

local function sameKeys(a, b)
  if #a ~= #b then return false end
  for i = 1, #a do if a[i] ~= b[i] then return false end end
  return true
end

local function sameBindings(a, b)
  for set, list in pairs(a or {}) do
    local other = b and b[set]
    if not other or #other ~= #list then return false end
    local map = {}
    for _, e in ipairs(other) do map[e.cmd] = e.keys end
    for _, e in ipairs(list) do
      if not map[e.cmd] or not sameKeys(e.keys, map[e.cmd]) then return false end
    end
  end
  for set in pairs(b or {}) do if not (a and a[set]) then return false end end
  return true
end

local function sameMacroList(a, b)
  a, b = a or {}, b or {}
  if #a ~= #b then return false end
  for i = 1, #a do
    if a[i].name ~= b[i].name or a[i].body ~= b[i].body or a[i].icon ~= b[i].icon then return false end
  end
  return true
end

function WG.SameContent(a, b)
  if not a or not b then return false end
  return sameBindings(a.bindings, b.bindings)
    and sameMacroList(a.macros and a.macros.global, b.macros and b.macros.global)
    and sameMacroList(a.macros and a.macros.char, b.macros and b.macros.char)
end

-- Adds a snapshot at the front and trims the history to WG.HISTORY entries.
function WG.Store(snap)
  local list = WG.db.snapshots
  table.insert(list, 1, snap)
  while #list > WG.HISTORY do
    -- Drop the oldest unhealthy copy first so healthy history survives.
    local drop = #list
    for i = #list, 1, -1 do
      if not list[i].healthy then drop = i break end
    end
    table.remove(list, drop)
  end
end

-- Wipe detection -----------------------------------------------------------

-- Returns wiped (boolean), reasons (list of strings).
function WG.DetectWipe(snap, base)
  local reasons = {}
  if not base then return false, reasons end

  local nowMacros = WG.MacroCount(snap.macros)
  local baseMacros = WG.MacroCount(base.macros)
  if baseMacros > 0 and nowMacros == 0 then
    reasons[#reasons + 1] = ("macros dropped from %d to 0"):format(baseMacros)
  elseif baseMacros >= 4 and nowMacros <= baseMacros * 0.25 then
    reasons[#reasons + 1] = ("macros dropped from %d to %d"):format(baseMacros, nowMacros)
  end

  local set = snap.activeSet
  local nowList = snap.bindings and snap.bindings[set]
  local baseList = base.bindings and (base.bindings[set] or base.bindings[base.activeSet])
  if nowList and baseList then
    local baseBound = boundCount(baseList)
    local nowMap = {}
    for _, e in ipairs(nowList) do nowMap[e.cmd] = e.keys end
    local lost = 0
    for _, e in ipairs(baseList) do
      if #e.keys > 0 then
        local now = nowMap[e.cmd]
        if not now or #now == 0 then lost = lost + 1 end
      end
    end
    if baseBound >= 5 and lost >= baseBound * 0.5 then
      reasons[#reasons + 1] = ("%d of %d bound commands lost their keys"):format(lost, baseBound)
    end
  end

  return #reasons > 0, reasons
end

-- Automatic snapshot (login, logout). Never stores a wiped state, and never
-- pushes healthy history out because of one.
function WG.AutoSnapshot(reason)
  if not WG.db.settings.autoSnapshot and reason ~= "manual" then return nil end
  local snap = WG.Capture(reason)
  local base = WG.LastHealthy(snap.char)
  local wiped = WG.DetectWipe(snap, base)
  if wiped then
    WG.wipedNow = true
    return nil, "wiped"
  end
  WG.wipedNow = false
  local newest = WG.db.snapshots[1]
  if newest and newest.char == snap.char and WG.SameContent(newest, snap) then
    newest.t = snap.t
    return newest, "unchanged"
  end
  WG.Store(snap)
  return snap, "stored"
end

function WG.TakeSnapshot(reason)
  local snap = WG.Capture(reason or "manual")
  local base = WG.LastHealthy(snap.char)
  local wiped = WG.DetectWipe(snap, base)
  if wiped then
    WG.Print("current keybinds/macros look wiped, so this was NOT saved as a healthy snapshot. Use /wtfg restore.")
    return nil
  end
  WG.Store(snap)
  WG.Print(("snapshot saved: %d bound commands, %d macros."):format(
    boundCount(snap.bindings[snap.activeSet]), WG.MacroCount(snap.macros)))
  return snap
end

function WG.ListSnapshots()
  local list = WG.db.snapshots
  if #list == 0 then WG.Print("no snapshots yet. Use /wtfg snapshot.") return end
  local rank = 0
  for i, s in ipairs(list) do
    local tag = ""
    if s.healthy then rank = rank + 1; tag = "#" .. rank end
    WG.Print(("  %s %s  %s  %d bound, %d macros  (%s)"):format(
      tag, WG.Stamp(s.t), s.char or "?", boundCount(s.bindings and s.bindings[s.activeSet]),
      WG.MacroCount(s.macros), s.reason or "?"))
  end
  WG.Print("restore with /wtfg restore N. Snapshots are stored inside WTF/, so a full WTF deletion removes them too.")
end

-- Healthy snapshots in rank order (rank 1 = newest healthy).
function WG.HealthyByRank(rank)
  local n = 0
  for _, s in ipairs(WG.db.snapshots) do
    if s.healthy then
      n = n + 1
      if n == rank then return s end
    end
  end
  return nil
end

-- Login --------------------------------------------------------------------

function WG.LoginCheck()
  local snap = WG.Capture("login")
  local base = WG.LastHealthy(snap.char)
  local wiped, reasons = WG.DetectWipe(snap, base)
  if wiped then
    WG.wipedNow = true
    WG.pendingWipeBase = base
    WG.Print("|cffff5555possible wipe detected:|r " .. table.concat(reasons, "; ") .. ".")
    WG.Print("Your last healthy snapshot is from " .. WG.Stamp(base.t) .. ". Use /wtfg restore, or the prompt, to put it back.")
    WG.ShowWipePrompt(base, reasons)
    return true
  end
  if WG.db.settings.autoSnapshot then WG.AutoSnapshot("login") end
  return false
end

function WG.ReportCheck()
  local snap = WG.Capture("check")
  local base = WG.LastHealthy(snap.char)
  if not base then WG.Print("no healthy snapshot for this character yet.") return end
  local wiped, reasons = WG.DetectWipe(snap, base)
  WG.Print(("now: %d bound, %d macros. Last healthy (%s): %d bound, %d macros."):format(
    boundCount(snap.bindings[snap.activeSet]), WG.MacroCount(snap.macros), WG.Stamp(base.t),
    boundCount(base.bindings[base.activeSet]), WG.MacroCount(base.macros)))
  if wiped then
    WG.Print("|cffff5555looks wiped:|r " .. table.concat(reasons, "; "))
  else
    WG.Print("no wipe detected.")
  end
end
