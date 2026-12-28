-- WTF Guardian: restoring keybindings and macros from a snapshot.

local WG = WTFGuardian
local Call = function(...) return WG.Call(...) end

local function unbind(key)
  -- Omitting the command unbinds the key; fall back to nil if that errors.
  if not pcall(SetBinding, key) then pcall(SetBinding, key, nil) end
end

-- Replaces the keys of one binding set with the snapshot's keys.
local function applyBindings(list)
  local changed, failed = 0, 0
  -- Clear keys that are bound now but were not in the snapshot.
  local keep = {}
  for _, e in ipairs(list) do
    for _, k in ipairs(e.keys) do keep[k] = true end
  end
  local n = Call(GetNumBindings) or 0
  local toClear = {}
  for i = 1, n do
    local _, _, k1, k2, k3, k4 = Call(GetBinding, i)
    for _, k in ipairs({ k1, k2, k3, k4 }) do
      if type(k) == "string" and k ~= "" and not keep[k] then toClear[#toClear + 1] = k end
    end
  end
  for _, k in ipairs(toClear) do unbind(k) end

  for _, e in ipairs(list) do
    for _, k in ipairs(e.keys) do
      local ok = pcall(SetBinding, k, e.cmd)
      if ok then changed = changed + 1 else failed = failed + 1 end
    end
  end
  return changed, failed
end

function WG.RestoreBindings(snap)
  if type(SetBinding) ~= "function" then return 0, 0, "SetBinding unavailable" end
  local current = Call(GetCurrentBindingSet) or WG.SET_ACCOUNT
  local total, failed = 0, 0
  local sets = snap.bindings or {}

  local order = { current }
  for set in pairs(sets) do
    if set ~= current then order[#order + 1] = set end
  end

  for _, set in ipairs(order) do
    local list = sets[set]
    if list then
      if set ~= current and type(LoadBindings) == "function" then
        pcall(LoadBindings, set)
      end
      if set == current or Call(GetCurrentBindingSet) == set or type(GetCurrentBindingSet) ~= "function" then
        local c, f = applyBindings(list)
        total, failed = total + c, failed + f
        if type(SaveBindings) == "function" then pcall(SaveBindings, set) end
      end
    end
  end
  if type(LoadBindings) == "function" and Call(GetCurrentBindingSet) ~= current then
    pcall(LoadBindings, current)
  end
  return total, failed
end

local function findMacro(name, first, last)
  for i = first, last do
    local n = Call(GetMacroInfo, i)
    if n == name then return i end
  end
  return nil
end

local function restoreMacroList(list, first, last, perChar)
  local restored, skipped = 0, 0
  for _, m in ipairs(list or {}) do
    local idx = findMacro(m.name, first, last)
    local ok
    if idx then
      ok = pcall(EditMacro, idx, m.name, m.icon, m.body)
    elseif type(CreateMacro) == "function" then
      local newIdx = Call(CreateMacro, m.name, m.icon, m.body, perChar)
      ok = newIdx ~= nil
      if ok and m.body and m.body ~= "" then
        -- Some clients ignore the body on create; make sure it is set.
        local _, _, body = Call(GetMacroInfo, newIdx)
        if body ~= m.body then pcall(EditMacro, newIdx, m.name, m.icon, m.body) end
      end
    end
    if ok then restored = restored + 1 else skipped = skipped + 1 end
  end
  return restored, skipped
end

function WG.RestoreMacros(snap)
  local gMax = MAX_ACCOUNT_MACROS or 120
  local cMax = MAX_CHARACTER_MACROS or 18
  local macros = snap.macros or {}
  local r1, s1 = restoreMacroList(macros.global, 1, gMax, false)
  local r2, s2 = 0, 0
  local note
  if snap.char == WG.CharKey() then
    r2, s2 = restoreMacroList(macros.char, gMax + 1, gMax + cMax, true)
  elseif #(macros.char or {}) > 0 then
    note = "character macros belong to " .. tostring(snap.char) .. " and were skipped"
  end
  return r1 + r2, s1 + s2, note
end

-- Public restore. Never runs in combat; it waits for combat to end.
function WG.Restore(snap)
  if not snap then WG.Print("no snapshot to restore.") return false end
  if WG.InCombat() then
    WG.pendingRestore = snap
    WG.Print("in combat: restore will run when combat ends.")
    return false
  end
  -- Keep a copy of the current state first, so a restore done by mistake can be undone.
  -- only when it looks wiped, so a mistaken restore can be undone.
  local before = WG.Capture("pre-restore")
  local base = WG.LastHealthy(before.char)
  before.healthy = not WG.DetectWipe(before, base)
  -- Skip the copy when the current state is the wiped one: it holds nothing worth undoing.
  if before.healthy then WG.Store(before) end

  local keys, keyFail = WG.RestoreBindings(snap)
  local macros, macroSkip, note = WG.RestoreMacros(snap)
  WG.wipedNow = false
  WG.Print(("restored %d key bindings and %d macros from %s."):format(keys, macros, WG.Stamp(snap.t)))
  if keyFail > 0 then WG.Print(keyFail .. " key bindings could not be set.") end
  if macroSkip > 0 then WG.Print(macroSkip .. " macros could not be restored (slots full?).") end
  if note then WG.Print(note .. ".") end
  WG.Print("If something looks wrong, /wtfg list shows the pre-restore copy.")
  return true
end

function WG.RunPendingRestore()
  local snap = WG.pendingRestore
  if snap and not WG.InCombat() then
    WG.pendingRestore = nil
    WG.Restore(snap)
  end
end

function WG.RestoreByRank(rank)
  local snap = WG.HealthyByRank(rank or 1)
  if not snap then WG.Print("no healthy snapshot #" .. tostring(rank or 1) .. ".") return end
  WG.Restore(snap)
end
