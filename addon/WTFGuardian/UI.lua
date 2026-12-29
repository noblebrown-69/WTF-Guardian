-- WTF Guardian: options panel, wipe prompt, and minimap button.

local WG = WTFGuardian

local function noop() end

-- Wipe prompt --------------------------------------------------------------

function WG.ShowWipePrompt(base, reasons)
  if type(StaticPopupDialogs) ~= "table" or type(StaticPopup_Show) ~= "function" then return end
  if not StaticPopupDialogs["WTFGUARDIAN_WIPE"] then
    StaticPopupDialogs["WTFGUARDIAN_WIPE"] = {
      text = "WTF Guardian: your keybinds or macros look like they were reset.\n\n%s\n\nRestore them from the snapshot saved %s?",
      button1 = "Restore",
      button2 = "Not now",
      OnAccept = function()
        WG.Restore(WG.pendingWipeBase or WG.HealthyByRank(1))
      end,
      timeout = 0,
      whileDead = true,
      hideOnEscape = true,
      preferredIndex = 3,
    }
  end
  StaticPopup_Show("WTFGUARDIAN_WIPE", table.concat(reasons or {}, "; "), WG.Stamp(base.t))
end

-- Options panel ------------------------------------------------------------

local function checkbox(parent, label, x, y, get, set, tip)
  local cb = CreateFrame("CheckButton", nil, parent, "UICheckButtonTemplate")
  cb:SetPoint("TOPLEFT", x, y)
  cb:SetSize(26, 26)
  local text = cb:CreateFontString(nil, "ARTWORK", "GameFontHighlight")
  text:SetPoint("LEFT", cb, "RIGHT", 2, 0)
  text:SetText(label)
  cb:SetScript("OnClick", function(self) set(self:GetChecked() and true or false) end)
  cb:SetScript("OnShow", function(self) self:SetChecked(get()) end)
  if tip then
    cb:SetScript("OnEnter", function(self)
      GameTooltip:SetOwner(self, "ANCHOR_RIGHT")
      GameTooltip:SetText(tip, nil, nil, nil, nil, true)
      GameTooltip:Show()
    end)
    cb:SetScript("OnLeave", function() GameTooltip:Hide() end)
  end
  return cb
end

local function button(parent, label, x, y, w, onClick)
  local b = CreateFrame("Button", nil, parent, "UIPanelButtonTemplate")
  b:SetPoint("TOPLEFT", x, y)
  b:SetSize(w or 140, 24)
  b:SetText(label)
  b:SetScript("OnClick", onClick)
  return b
end

function WG.BuildOptions()
  if WG.options then return WG.options end
  local panel = CreateFrame("Frame", "WTFGuardianOptionsPanel")
  panel.name = "WTF Guardian"

  local title = panel:CreateFontString(nil, "ARTWORK", "GameFontNormalLarge")
  title:SetPoint("TOPLEFT", 16, -16)
  title:SetText("WTF Guardian " .. WG.VERSION)

  local sub = panel:CreateFontString(nil, "ARTWORK", "GameFontHighlightSmall")
  sub:SetPoint("TOPLEFT", 16, -42)
  sub:SetWidth(520)
  sub:SetJustifyH("LEFT")
  sub:SetText("Keeps snapshots of your keybindings and macros, and offers to restore them if a patch or crash wipes them. "
    .. "Snapshots are saved inside WTF/ (SavedVariables), so deleting the whole WTF folder deletes them too. "
    .. "The optional WTF Guardian command-line companion keeps copies outside WTF/.")

  local s = function() return WG.db.settings end
  checkbox(panel, "Snapshot automatically on login and logout", 16, -90,
    function() return s().autoSnapshot end, function(v) s().autoSnapshot = v end)
  checkbox(panel, "Hide the minimap button", 16, -118,
    function() return s().hideMinimap end, function(v) s().hideMinimap = v WG.UpdateMinimap() end)
  checkbox(panel, "Weekly reminder to review addon memory", 16, -146,
    function() return s().weeklyReminder end, function(v) s().weeklyReminder = v end)

  local warn = panel:CreateFontString(nil, "ARTWORK", "GameFontHighlight")
  warn:SetPoint("TOPLEFT", 20, -184)
  local function refreshWarn() warn:SetText("Memory warning threshold: " .. WG.FmtKB(s().warnKB)) end
  refreshWarn()
  button(panel, "- 1 MB", 250, -178, 70, function()
    s().warnKB = math.max(1024, s().warnKB - 1024) refreshWarn()
  end)
  button(panel, "+ 1 MB", 326, -178, 70, function()
    s().warnKB = math.min(102400, s().warnKB + 1024) refreshWarn()
  end)

  button(panel, "Snapshot now", 16, -220, 140, function() WG.TakeSnapshot("manual") end)
  button(panel, "Restore newest", 164, -220, 140, function() WG.RestoreByRank(1) end)
  button(panel, "List snapshots", 312, -220, 140, function() WG.ListSnapshots() end)
  button(panel, "Addon memory", 16, -250, 140, function() WG.ReportMemory(true) end)
  button(panel, "Check for wipe", 164, -250, 140, function() WG.ReportCheck() end)

  local help = panel:CreateFontString(nil, "ARTWORK", "GameFontHighlightSmall")
  help:SetPoint("TOPLEFT", 16, -290)
  help:SetWidth(520)
  help:SetJustifyH("LEFT")
  help:SetText("Slash commands: /wtfg or /wtfguardian (add snapshot, list, restore, check, memory, minimap). "
    .. "You can also bind a key to open this panel under Key Bindings > AddOns > WTF Guardian.")

  panel:SetScript("OnShow", refreshWarn)

  -- Register with whichever options API this client has.
  if Settings and type(Settings.RegisterCanvasLayoutCategory) == "function"
      and type(Settings.RegisterAddOnCategory) == "function" then
    local ok, category = pcall(Settings.RegisterCanvasLayoutCategory, panel, "WTF Guardian")
    if ok and category then
      pcall(Settings.RegisterAddOnCategory, category)
      WG.category = category
    end
  end
  if not WG.category and type(InterfaceOptions_AddCategory) == "function" then
    pcall(InterfaceOptions_AddCategory, panel)
    WG.legacyCategory = panel
  end
  WG.options = panel
  return panel
end

function WG.OpenOptions()
  if type(CreateFrame) ~= "function" then return end
  local panel = WG.BuildOptions()
  if WG.category and Settings and type(Settings.OpenToCategory) == "function" then
    local id = WG.category.GetID and WG.category:GetID() or WG.category.ID
    if pcall(Settings.OpenToCategory, id) then return end
  end
  if type(InterfaceOptionsFrame_OpenToCategory) == "function" then
    -- Called twice: the old API sometimes opens the wrong category on the first call.
    pcall(InterfaceOptionsFrame_OpenToCategory, panel)
    pcall(InterfaceOptionsFrame_OpenToCategory, panel)
    return
  end
  WG.Print("could not open the options panel. Use /wtfg snapshot, /wtfg list, /wtfg restore.")
end

-- Minimap button -----------------------------------------------------------

-- LibDBIcon-style placement: the button center sits on the minimap ring
-- (half the minimap size plus a few pixels), like Questie's icon.
local MINIMAP_EDGE = 8

function WG.MinimapRadius()
  local w = Minimap and Minimap.GetWidth and WG.Call(Minimap.GetWidth, Minimap) or nil
  local h = Minimap and Minimap.GetHeight and WG.Call(Minimap.GetHeight, Minimap) or nil
  if type(w) ~= "number" or w <= 0 then w = 140 end
  if type(h) ~= "number" or h <= 0 then h = w end
  return math.min(w, h) / 2 + MINIMAP_EDGE
end

local function placeButton(btn)
  local angle = math.rad(WG.db.settings.minimapAngle or 215)
  local r = WG.MinimapRadius()
  btn:ClearAllPoints()
  btn:SetPoint("CENTER", Minimap, "CENTER", r * math.cos(angle), r * math.sin(angle))
end

local function dragUpdate(btn)
  local mx, my = Minimap:GetCenter()
  local scale = Minimap:GetEffectiveScale()
  local cx, cy = GetCursorPosition()
  cx, cy = cx / scale, cy / scale
  WG.db.settings.minimapAngle = math.deg(math.atan2(cy - my, cx - mx))
  placeButton(btn)
end

local function hotkeyLine()
  local key = WG.Call(GetBindingKey, "WTFGUARDIAN_PANEL")
  if key then return "Hotkey: |cffffffff" .. key .. "|r" end
  return "Hotkey: not bound. Set one in |cffffffffKey Bindings > AddOns > WTF Guardian|r."
end

function WG.BuildMinimap()
  if WG.minimapButton or type(Minimap) ~= "table" and type(Minimap) ~= "userdata" then return end
  if not Minimap then return end
  local btn = CreateFrame("Button", "WTFGuardianMinimapButton", Minimap)
  btn:SetSize(31, 31)
  btn:SetFrameStrata("MEDIUM")
  btn:SetFrameLevel(8)
  btn:RegisterForClicks("LeftButtonUp", "RightButtonUp")
  btn:RegisterForDrag("LeftButton")
  btn:SetMovable(true)

  local icon = btn:CreateTexture(nil, "BACKGROUND")
  icon:SetTexture("Interface\\Icons\\INV_Misc_Gear_01")
  icon:SetSize(20, 20)
  icon:SetPoint("CENTER", 0, 1)
  icon:SetTexCoord(0.08, 0.92, 0.08, 0.92)

  local border = btn:CreateTexture(nil, "OVERLAY")
  border:SetTexture("Interface\\Minimap\\MiniMap-TrackingBorder")
  border:SetSize(53, 53)
  border:SetPoint("TOPLEFT")

  btn:SetHighlightTexture("Interface\\Minimap\\UI-Minimap-ZoomButton-Highlight")

  btn:SetScript("OnClick", function(_, mouse)
    if mouse == "RightButton" then WG.TakeSnapshot("manual") else WG.OpenOptions() end
  end)
  btn:SetScript("OnDragStart", function(self) self:SetScript("OnUpdate", dragUpdate) end)
  btn:SetScript("OnDragStop", function(self) self:SetScript("OnUpdate", nil) end)
  btn:SetScript("OnEnter", function(self)
    GameTooltip:SetOwner(self, "ANCHOR_LEFT")
    GameTooltip:AddLine("WTF Guardian")
    GameTooltip:AddLine("Left-click: open options", 1, 1, 1)
    GameTooltip:AddLine("Right-click: snapshot now", 1, 1, 1)
    GameTooltip:AddLine("Drag: move around the minimap", 1, 1, 1)
    GameTooltip:AddLine(hotkeyLine(), 0.8, 0.8, 0.8)
    GameTooltip:AddLine("Slash: /wtfg or /wtfguardian", 0.8, 0.8, 0.8)
    local base = WG.LastHealthy()
    if base then GameTooltip:AddLine("Last healthy snapshot: " .. WG.Stamp(base.t), 0.6, 0.8, 1) end
    if WG.wipedNow then GameTooltip:AddLine("Possible wipe detected. /wtfg restore", 1, 0.3, 0.3) end
    GameTooltip:Show()
  end)
  btn:SetScript("OnLeave", function() GameTooltip:Hide() end)

  WG.minimapButton = btn
  placeButton(btn)
  if Minimap.HookScript then
    pcall(Minimap.HookScript, Minimap, "OnSizeChanged", function() placeButton(btn) end)
  end
  WG.UpdateMinimap()
end

function WG.UpdateMinimap()
  local btn = WG.minimapButton
  if not btn then return end
  if WG.db.settings.hideMinimap then btn:Hide() else btn:Show() end
end

function WG.BuildUI()
  if type(CreateFrame) ~= "function" then return end
  local ok, err = pcall(WG.BuildOptions)
  if not ok then WG.Print("options panel unavailable: " .. tostring(err)) end
  ok, err = pcall(WG.BuildMinimap)
  if not ok then WG.Print("minimap button unavailable: " .. tostring(err)) end
end

local _ = noop
