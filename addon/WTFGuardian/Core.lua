-- WTF Guardian: in-game addon core.
-- Snapshots keybindings and macros into SavedVariables, spots a wipe on login,
-- and offers a one-click restore. Snapshots live inside WTF/ too, so the
-- companion command-line tool is what protects against losing the whole folder.

local ADDON = "WTFGuardian"
WTFGuardian = WTFGuardian or {}
local WG = WTFGuardian

WG.VERSION = "0.2.0"
WG.HISTORY = 5
WG.SET_ACCOUNT = 1
WG.SET_CHARACTER = 2

local defaults = {
  autoSnapshot = true,
  hideMinimap = false,
  minimapAngle = 215,
  warnKB = 5120,        -- 5 MB of Lua memory for one addon
  weeklyReminder = true,
  lastReview = 0,
}

-- Every API call goes through here so a missing or renamed function on a
-- given client never breaks the addon.
function WG.Call(fn, ...)
  if type(fn) ~= "function" then return nil end
  local ok, a, b, c, d, e, f = pcall(fn, ...)
  if not ok then return nil end
  return a, b, c, d, e, f
end

function WG.Print(...)
  local msg = "|cff66ccffWTF Guardian|r: " .. table.concat({ ... }, " ")
  if DEFAULT_CHAT_FRAME then DEFAULT_CHAT_FRAME:AddMessage(msg) else print(msg) end
end

function WG.After(seconds, fn)
  if C_Timer and type(C_Timer.After) == "function" then
    C_Timer.After(seconds, fn)
  else
    fn()
  end
end

function WG.InCombat()
  return WG.Call(InCombatLockdown) == true
end

function WG.CharKey()
  local name = WG.Call(UnitName, "player") or "Unknown"
  local realm = WG.Call(GetRealmName) or ""
  return name .. "-" .. realm
end

function WG.Stamp(t)
  return WG.Call(date, "%Y-%m-%d %H:%M", t) or tostring(t)
end

local function copyDefaults(dst, src)
  for k, v in pairs(src) do
    if dst[k] == nil then dst[k] = v end
  end
end

function WG.InitDB()
  if type(WTFGuardianDB) ~= "table" then WTFGuardianDB = {} end
  local db = WTFGuardianDB
  db.settings = db.settings or {}
  copyDefaults(db.settings, defaults)
  db.snapshots = db.snapshots or {}
  db.version = WG.VERSION
  WG.db = db
  return db
end

-- Slash commands -----------------------------------------------------------

local function usage()
  WG.Print("commands:")
  WG.Print("  /wtfg              open the options panel")
  WG.Print("  /wtfg snapshot     save keybinds and macros now")
  WG.Print("  /wtfg list         list saved snapshots")
  WG.Print("  /wtfg restore [N]  restore snapshot N (1 = newest healthy)")
  WG.Print("  /wtfg check        compare current keybinds and macros with the last healthy snapshot")
  WG.Print("  /wtfg memory       show addon memory use")
  WG.Print("  /wtfg minimap      show or hide the minimap button")
end

function WG.Slash(input)
  input = (input or ""):gsub("^%s+", ""):gsub("%s+$", "")
  local cmd, arg = input:match("^(%S*)%s*(.-)$")
  cmd = (cmd or ""):lower()
  if cmd == "" or cmd == "options" or cmd == "config" then
    WG.OpenOptions()
  elseif cmd == "snapshot" or cmd == "save" then
    WG.TakeSnapshot("manual")
  elseif cmd == "list" then
    WG.ListSnapshots()
  elseif cmd == "restore" then
    WG.RestoreByRank(tonumber(arg) or 1)
  elseif cmd == "check" then
    WG.ReportCheck()
  elseif cmd == "memory" or cmd == "mem" or cmd == "bloat" then
    WG.ReportMemory(true)
  elseif cmd == "minimap" then
    WG.db.settings.hideMinimap = not WG.db.settings.hideMinimap
    WG.UpdateMinimap()
    WG.Print(WG.db.settings.hideMinimap and "minimap button hidden." or "minimap button shown.")
  else
    usage()
  end
end

-- Events -------------------------------------------------------------------

local loginDone = false

local function onLoginReady()
  if loginDone then return end
  loginDone = true
  WG.LoginCheck()
  WG.WeeklyReminder()
end

local function onEvent(self, event, arg1)
  if event == "ADDON_LOADED" then
    if arg1 ~= ADDON then return end
    WG.InitDB()
    WG.BuildUI()
  elseif event == "PLAYER_LOGIN" or event == "PLAYER_ENTERING_WORLD" then
    if not WG.db then WG.InitDB() end
    -- Bindings and macros can finish loading a moment after login.
    WG.After(3, onLoginReady)
  elseif event == "PLAYER_LOGOUT" then
    if WG.db and WG.db.settings.autoSnapshot then WG.AutoSnapshot("logout") end
  elseif event == "PLAYER_REGEN_ENABLED" then
    WG.RunPendingRestore()
  end
end

if type(CreateFrame) == "function" then
  local f = CreateFrame("Frame")
  f:RegisterEvent("ADDON_LOADED")
  f:RegisterEvent("PLAYER_LOGIN")
  f:RegisterEvent("PLAYER_ENTERING_WORLD")
  f:RegisterEvent("PLAYER_LOGOUT")
  f:RegisterEvent("PLAYER_REGEN_ENABLED")
  f:SetScript("OnEvent", onEvent)
  WG.eventFrame = f

  SLASH_WTFGUARDIAN1 = "/wtfg"
  SLASH_WTFGUARDIAN2 = "/wtfguardian"
  SlashCmdList.WTFGUARDIAN = WG.Slash
end

BINDING_NAME_WTFGUARDIAN_PANEL = "Open WTF Guardian panel"

-- Called from Bindings.xml.
function WTFGuardian_Toggle()
  WG.OpenOptions()
end
