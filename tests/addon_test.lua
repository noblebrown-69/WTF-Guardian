-- Offline tests for the WTF Guardian addon with stubbed WoW API functions.
-- Run from the repository root: lua5.1 tests/addon_test.lua

local DIR = "addon/WTFGuardian/"

-- Fake game state ----------------------------------------------------------
local Game = {}

local function resetGame()
  Game.combat = false
  Game.set = 1
  Game.char = "Nobuo"
  Game.bindings = {
    [1] = {},
    [2] = {},
  }
  -- commands: name -> {key1, key2}
  Game.macros = {} -- index -> {name, icon, body}
  Game.now = 1000000
  Game.messages = {}
  Game.popups = {}
  Game.created = 0
end

local COMMANDS = {}
for i = 1, 12 do COMMANDS[i] = "ACTIONBUTTON" .. i end
COMMANDS[13] = "TOGGLEAUTORUN"
COMMANDS[14] = "OPENALLBAGS"

local function keysOf(set, cmd)
  local k = Game.bindings[set][cmd]
  return k or {}
end

function GetNumBindings() return #COMMANDS end
function GetBinding(i)
  local cmd = COMMANDS[i]
  local k = keysOf(Game.set, cmd)
  return cmd, "category", k[1], k[2]
end
function GetCurrentBindingSet() return Game.set end
function LoadBindings(set) Game.set = set end
function SaveBindings(set) Game.saved = set end
function SetBinding(key, cmd)
  local b = Game.bindings[Game.set]
  for c, keys in pairs(b) do
    for j = #keys, 1, -1 do if keys[j] == key then table.remove(keys, j) end end
  end
  if cmd then
    b[cmd] = b[cmd] or {}
    table.insert(b[cmd], key)
  end
  return true
end
function GetBindingKey(cmd)
  local k = keysOf(Game.set, cmd)
  return k[1], k[2]
end

function GetMacroInfo(i)
  local m = Game.macros[i]
  if m then return m.name, m.icon, m.body end
  return nil
end
function GetNumMacros()
  local g, c = 0, 0
  for i, m in pairs(Game.macros) do if i <= 120 then g = g + 1 else c = c + 1 end end
  return g, c
end
function CreateMacro(name, icon, body, perChar)
  local first, last = 1, 120
  if perChar then first, last = 121, 138 end
  for i = first, last do
    if not Game.macros[i] then
      Game.macros[i] = { name = name, icon = icon, body = body }
      Game.created = Game.created + 1
      return i
    end
  end
  return nil
end
function EditMacro(i, name, icon, body)
  if not Game.macros[i] then error("no macro") end
  Game.macros[i] = { name = name or Game.macros[i].name, icon = icon or Game.macros[i].icon, body = body or Game.macros[i].body }
  return i
end

function InCombatLockdown() return Game.combat end
function UnitName() return Game.char end
function GetRealmName() return "Realm" end
time = function() Game.now = Game.now + 60 return Game.now end
date = function(fmt, t) return "stamp" .. tostring(t) end

DEFAULT_CHAT_FRAME = { AddMessage = function(_, msg) table.insert(Game.messages, msg) end }
SlashCmdList = {}

-- Addon memory stubs (classic globals)
local ADDONS = { { "Questie", 12000 }, { "Auctionator", 3000 }, { "WTFGuardian", 80 } }
function GetNumAddOns() return #ADDONS end
function GetAddOnInfo(i) return ADDONS[i][1] end
function UpdateAddOnMemoryUsage() end
function GetAddOnMemoryUsage(i) return ADDONS[i][2] end

-- Frame stubs ---------------------------------------------------------------
local function newWidget()
  local w = { shown = true, scripts = {} }
  local methods = {
    "SetPoint", "SetSize", "SetWidth", "SetJustifyH", "SetText", "SetFrameStrata", "SetFrameLevel",
    "RegisterForClicks", "RegisterForDrag", "SetMovable", "SetTexture", "SetTexCoord", "ClearAllPoints",
    "SetHighlightTexture", "RegisterEvent", "SetChecked", "GetChecked", "SetOwner", "AddLine", "Hide", "Show",
  }
  for _, m in ipairs(methods) do w[m] = function() end end
  w.SetScript = function(self, name, fn) self.scripts[name] = fn end
  w.CreateFontString = function() return newWidget() end
  w.CreateTexture = function() return newWidget() end
  w.SetPoint = function(self, ...) self.points = { ... } end
  w.Hide = function(self) self.shown = false end
  w.Show = function(self) self.shown = true end
  return w
end
function CreateFrame() return newWidget() end
Minimap = newWidget()
Minimap.GetCenter = function() return 100, 100 end
Minimap.GetEffectiveScale = function() return 1 end
function GetCursorPosition() return 150, 100 end
GameTooltip = newWidget()
StaticPopupDialogs = {}
function StaticPopup_Show(name, a, b) table.insert(Game.popups, { name = name, a = a, b = b }) end

local registered = {}
Settings = {
  RegisterCanvasLayoutCategory = function(panel, name) return { GetID = function() return 7 end, name = name } end,
  RegisterAddOnCategory = function(cat) registered.settings = cat end,
  OpenToCategory = function(id) registered.opened = id end,
}

-- Load addon ------------------------------------------------------------------
resetGame()
local files = { "Core.lua", "Snapshot.lua", "Restore.lua", "Bloat.lua", "UI.lua" }
for _, f in ipairs(files) do assert(loadfile(DIR .. f))() end
local WG = WTFGuardian

local function fire(event, arg)
  WG.eventFrame.scripts.OnEvent(WG.eventFrame, event, arg)
end

-- Helpers ---------------------------------------------------------------------
local passed, failed = 0, 0
local function check(cond, label)
  if cond then passed = passed + 1 print("  ok   " .. label)
  else failed = failed + 1 print("  FAIL " .. label) end
end

local function customBindings()
  Game.bindings[1] = {}
  for i = 1, 12 do Game.bindings[1]["ACTIONBUTTON" .. i] = { "F" .. i } end
  Game.bindings[1]["TOGGLEAUTORUN"] = { "CTRL-R" }
  Game.bindings[1]["OPENALLBAGS"] = { "B" }
  Game.bindings[2] = { ACTIONBUTTON1 = { "NUMPAD1" } }
end

local function defaultBindings()
  Game.bindings[1] = {}
  for i = 1, 9 do Game.bindings[1]["ACTIONBUTTON" .. i] = { tostring(i) } end
  Game.bindings[1]["ACTIONBUTTON10"] = { "0" }
  Game.bindings[2] = {}
end

local function fillMacros()
  Game.macros = {}
  for i = 1, 5 do Game.macros[i] = { name = "Global" .. i, icon = 1000 + i, body = "/say global " .. i } end
  Game.macros[121] = { name = "Char1", icon = 2001, body = "/cast Heal" }
  Game.macros[122] = { name = "Char2", icon = 2002, body = "/cast Renew" }
end

-- Tests -----------------------------------------------------------------------
print("WTF Guardian addon tests")

fire("ADDON_LOADED", "WTFGuardian")
check(WG.db ~= nil, "SavedVariables initialised on ADDON_LOADED")
check(WG.options ~= nil, "options panel built")
check(registered.settings ~= nil, "options registered through the Settings API")
check(WG.minimapButton ~= nil, "minimap button built")
do
  local btn = WG.minimapButton
  local w = (Minimap.GetWidth and Minimap:GetWidth()) or 140
  local pt = btn.points
  local px, py = pt and pt[4] or 0, pt and pt[5] or 0
  local dist = math.sqrt(px * px + py * py)
  check(math.abs(dist - (w / 2 + 8)) < 0.01, ("minimap button center sits on the minimap edge (distance %.1f)"):format(dist))
end
check(SlashCmdList.WTFGUARDIAN == WG.Slash, "slash commands registered")

customBindings()
fillMacros()
local snap = WG.TakeSnapshot("manual")
check(snap ~= nil and #WG.db.snapshots == 1, "manual snapshot stored")
check(snap.bindings[1] and snap.bindings[2], "both binding sets captured")
check(Game.set == 1, "active binding set restored after capture")
check(#snap.macros.global == 5 and #snap.macros.char == 2, "global and character macros captured")
check(snap.macros.char[1].body == "/cast Heal", "macro body captured")

-- logout with unchanged content refreshes instead of duplicating
WG.AutoSnapshot("logout")
check(#WG.db.snapshots == 1, "unchanged logout does not duplicate the snapshot")

-- a real change adds a snapshot
Game.macros[6] = { name = "Global6", icon = 1006, body = "/say six" }
WG.AutoSnapshot("logout")
check(#WG.db.snapshots == 2, "changed state adds a snapshot")

-- history limit
for i = 7, 14 do
  Game.macros[i] = { name = "Global" .. i, icon = 1000 + i, body = "/say " .. i }
  WG.AutoSnapshot("logout")
end
check(#WG.db.snapshots == WG.HISTORY, "history trimmed to " .. WG.HISTORY)

-- wipe: macros gone, bindings back to defaults
local healthyBefore = WG.LastHealthy("Nobuo-Realm")
local healthyCount = #WG.db.snapshots
Game.macros = {}
defaultBindings()
local wiped = WG.LoginCheck()
check(wiped == true, "wipe detected on login")
check(#Game.popups == 1 and Game.popups[1].name == "WTFGUARDIAN_WIPE", "restore prompt shown")
check(WG.LastHealthy("Nobuo-Realm") == healthyBefore, "healthy snapshot kept")
WG.AutoSnapshot("logout")
check(WG.LastHealthy("Nobuo-Realm") == healthyBefore, "logout while wiped does not replace healthy snapshot")
check(#WG.db.snapshots == healthyCount, "wiped state not stored")
check(WG.TakeSnapshot("manual") == nil, "manual snapshot refuses wiped state")

-- restore from the prompt
StaticPopupDialogs["WTFGUARDIAN_WIPE"].OnAccept()
check(Game.bindings[1]["ACTIONBUTTON12"][1] == "F12", "account binding restored")
check(Game.bindings[1]["TOGGLEAUTORUN"][1] == "CTRL-R", "custom binding restored")
check(Game.bindings[1]["ACTIONBUTTON1"][1] == "F1", "default key replaced by snapshot key")
check(Game.bindings[2]["ACTIONBUTTON1"] and Game.bindings[2]["ACTIONBUTTON1"][1] == "NUMPAD1", "character binding set restored")
check(Game.set == 1, "active set restored after restore")
local g, c = GetNumMacros()
check(c == 2, "character macros restored (" .. c .. ")")
check(g == #(healthyBefore.macros.global), "global macros restored (" .. g .. " of " .. #(healthyBefore.macros.global) .. ")")
local again = WG.Capture("check")
check(not WG.DetectWipe(again, WG.LastHealthy("Nobuo-Realm")), "state healthy after restore")

-- combat lockdown defers restore
Game.macros = {}
defaultBindings()
Game.combat = true
local target = WG.LastHealthy("Nobuo-Realm")
check(WG.Restore(target) == false and WG.pendingRestore == target, "restore deferred in combat")
check(GetNumMacros() == 0, "nothing restored during combat")
Game.combat = false
WG.RunPendingRestore()
check(select(2, GetNumMacros()) == 2 and WG.pendingRestore == nil, "deferred restore runs after combat")

-- macro slot limits
Game.macros = {}
for i = 1, 120 do Game.macros[i] = { name = "Other" .. i, icon = 1, body = "" } end
local r, skipped = WG.RestoreMacros(target)
check(skipped > 0, "full macro slots reported as skipped (" .. skipped .. ")")

-- character macros from another character are skipped
fillMacros()
Game.macros[121], Game.macros[122] = nil, nil
Game.char = "Alt"
local _, _, note = WG.RestoreMacros(target)
check(note ~= nil and select(2, GetNumMacros()) == 0, "other character's macros skipped")
Game.char = "Nobuo"

-- small changes are not wipes
fillMacros()
customBindings()
WG.TakeSnapshot("manual")
Game.bindings[1]["OPENALLBAGS"] = {}
local s2 = WG.Capture("check")
check(not WG.DetectWipe(s2, WG.LastHealthy("Nobuo-Realm")), "losing one binding is not a wipe")

-- bloat watch
local list, total = WG.MemoryUsage()
check(list and list[1].name == "Questie" and total == 15080, "addon memory sorted largest first")
check(#WG.OverThreshold(list) == 1, "threshold flags the 12 MB addon")
WG.db.settings.lastReview = 0
local before = #Game.messages
WG.WeeklyReminder()
check(#Game.messages > before, "weekly reminder printed")
before = #Game.messages
WG.WeeklyReminder()
check(#Game.messages == before, "weekly reminder not repeated within a week")

-- slash commands do not error
for _, cmd in ipairs({ "list", "check", "memory", "minimap", "help", "restore 1" }) do
  local ok = pcall(WG.Slash, cmd)
  check(ok, "/wtfg " .. cmd)
end
check(WG.db.settings.hideMinimap == true and WG.minimapButton.shown == false, "/wtfg minimap hides the button")

-- legacy options API path
print(("%d passed, %d failed"):format(passed, failed))
os.exit(failed == 0 and 0 or 1)
