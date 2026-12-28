-- WTF Guardian: addon memory watch and weekly review reminder.
-- The game only exposes each addon's Lua memory use, not file sizes on disk.
-- The companion command-line tool measures SavedVariables file sizes in WTF/.

local WG = WTFGuardian
local Call = function(...) return WG.Call(...) end

local function numAddOns()
  if C_AddOns and C_AddOns.GetNumAddOns then return Call(C_AddOns.GetNumAddOns) or 0 end
  return Call(GetNumAddOns) or 0
end

local function addOnName(i)
  if C_AddOns and C_AddOns.GetAddOnInfo then return Call(C_AddOns.GetAddOnInfo, i) end
  return Call(GetAddOnInfo, i)
end

local function updateMemory()
  if C_AddOns and C_AddOns.UpdateAddOnMemoryUsage then return Call(C_AddOns.UpdateAddOnMemoryUsage) ~= nil or true end
  if type(UpdateAddOnMemoryUsage) == "function" then Call(UpdateAddOnMemoryUsage) return true end
  return false
end

local function memoryKB(i)
  if C_AddOns and C_AddOns.GetAddOnMemoryUsage then return Call(C_AddOns.GetAddOnMemoryUsage, i) end
  return Call(GetAddOnMemoryUsage, i)
end

-- Returns sorted list { {name=, kb=}, ... }, total KB, or nil if unsupported.
function WG.MemoryUsage()
  if not updateMemory() then return nil end
  local list, total = {}, 0
  for i = 1, numAddOns() do
    local kb = memoryKB(i)
    if type(kb) == "number" then
      list[#list + 1] = { name = addOnName(i) or ("#" .. i), kb = kb }
      total = total + kb
    end
  end
  table.sort(list, function(a, b) return a.kb > b.kb end)
  return list, total
end

local function fmtKB(kb)
  if kb >= 1024 then return ("%.1f MB"):format(kb / 1024) end
  return ("%d KB"):format(kb)
end
WG.FmtKB = fmtKB

-- Returns list of addons over the threshold.
function WG.OverThreshold(list)
  local over = {}
  local limit = WG.db.settings.warnKB or 5120
  for _, e in ipairs(list or {}) do
    if e.kb >= limit then over[#over + 1] = e end
  end
  return over
end

function WG.ReportMemory(verbose)
  local list, total = WG.MemoryUsage()
  if not list then
    WG.Print("this client does not expose addon memory usage.")
    return
  end
  WG.db.settings.lastReview = time()
  WG.Print(("addon Lua memory: %s across %d addons. Warn threshold: %s."):format(
    fmtKB(total), #list, fmtKB(WG.db.settings.warnKB)))
  local shown = verbose and math.min(#list, 10) or math.min(#list, 3)
  for i = 1, shown do
    local e = list[i]
    local flag = e.kb >= WG.db.settings.warnKB and " |cffff5555(over threshold)|r" or ""
    WG.Print(("  %d. %s  %s%s"):format(i, e.name, fmtKB(e.kb), flag))
  end
  WG.Print("Memory is not file size. For SavedVariables file sizes in WTF/, use the companion WTF Guardian command-line tool.")
end

function WG.WeeklyReminder()
  local s = WG.db.settings
  if not s.weeklyReminder then return end
  local week = 7 * 24 * 3600
  if time() - (s.lastReview or 0) < week then return end
  s.lastReview = time()
  local list = WG.MemoryUsage()
  local over = WG.OverThreshold(list)
  if #over > 0 then
    WG.Print(("weekly check: %d addon(s) over %s of memory, largest %s (%s). /wtfg memory for details."):format(
      #over, fmtKB(s.warnKB), over[1].name, fmtKB(over[1].kb)))
  else
    WG.Print("weekly check: time to review addon memory. /wtfg memory shows the biggest users.")
  end
end
