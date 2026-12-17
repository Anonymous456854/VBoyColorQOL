#include "menu/pages/ControllerPresetsPage.h"
#include "menu/pages/SettingsPage.h"
#include "menu/pages/TextInputPage.h"
#include "io/Platform.h"
#include "input/ButtonMapping.h"
#include "menu/pages/AppMenuLayout.h"
#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>

namespace
{
    using namespace ButtonMapper;
constexpr float kWarningX = kContentX + 12.0f, kWarningW = kContentWidth - 24.0f;
constexpr float kWarningY = 64.0f, kWarningH = 111.0f;
constexpr float kWarningButtonY = kWarningY + 86.0f, kWarningButtonW = 78.0f;
constexpr float kWarningNoX = kWarningX + 40.0f, kWarningYesX = kWarningX + kWarningW - 40.0f - kWarningButtonW;
constexpr const char *kWarningLines[] = {
    "This mode is for a real Virtual Boy controller with the",
    "Gamer-Pro Advanced (GPA) USB adapter.",
    "Other adapters have not been tested. Do not use this",
    "mode with other controllers; use standard mode instead.",
    "Are you sure you want to continue?"};

    constexpr size_t kMaxBytes = 65536;
    std::string Fold(std::string s)
    {
        for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }
    bool ValidName(const std::string &name)
    {
        // Small printable ASCII names fit in the settings row. No path
        // characters are ever used to form filenames.
        if (name.empty() || name.size() > 32 || name.front() == ' ' || name.back() == ' ') return false;
        for (unsigned char c : name)
            if (c < 32 || c > 126) return false;
        const auto key = Fold(name);
        return key != "standard" && key != "virtual boy controller mode";
    }
    bool ReadBinding(std::istream &in, MappedButton &out, bool menu, bool vr)
    {
        int set, dev, bit;
        if (!(in >> set >> dev >> bit) || (set != 0 && set != 1)) return false;
        if (!set) { if (dev || bit) return false; out = {}; return true; }
        if (menu)
        {
            if (!ValidShortcut(dev, bit)) return false;
        }
        else if (dev == DeviceKeyboard)
        {
            if (vr || bit < 32 || bit > 348) return false;
        }
        else if (dev < DeviceGamepad || dev > DeviceRightTouch || bit < 0 || bit >= EmuButtonCount ||
                 (!vr && dev != DeviceGamepad)) return false;
        out = {true, dev, bit};
        return true;
    }
    void WriteBinding(std::ostream &out, const MappedButton &b)
    {
        if (b.IsSet) out << "1 " << b.InputDevice << ' ' << b.ButtonIndex << ' ';
        else out << "0 0 0 ";
    }
}

std::string ControllerPresetsPage::CollectionFile() const
{
    return "Controller Presets/controller-presets.txt";
}
std::string ControllerPresetsPage::Serialize(const std::vector<Preset> &items) const
{
    std::ostringstream out;
    out << "VBoyColorQOL-controller-presets 3 shared " << items.size() << '\n';
    for (const auto &p : items)
    {
        out << (p.vr ? "vr" : "desktop") << ' ' << std::quoted(p.name) << '\n';
        for (const auto &pair : p.buttons) for (const auto &b : pair.Buttons) WriteBinding(out, b);
        out << '\n';
        for (const auto &pair : p.menuXY) for (const auto &b : pair.Buttons) WriteBinding(out, b);
        out << '\n' << int(p.hotkeysSet) << ' ' << int(p.paintingTools) << ' ';
        for (const auto &h : p.hotkeys) out << h.key << ' ' << h.mods << ' ';
        out << '\n';
    }
    return out.str();
}
bool ControllerPresetsPage::Parse(const std::string &text, std::vector<Preset> &items) const
{
    if (text.empty() || text.size() > kMaxBytes) return false;
    std::istringstream in(text);
    std::string magic, platform;
    int version = 0, count = 0;
    if (!(in >> magic >> version >> platform >> count) || magic != "VBoyColorQOL-controller-presets" ||
        !((version == 1 && (platform == "vr" || platform == "desktop")) || ((version == 2 || version == 3) && platform == "shared")) ||
        count < 0 || count > int(kMaxPresets)) return false;
    std::vector<Preset> parsed;
    for (int i = 0; i < count; ++i)
    {
        Preset p;
        std::string origin = platform;
        if (version >= 2 && !(in >> origin)) return false;
        if (origin != "vr" && origin != "desktop") return false;
        p.vr = origin == "vr";
        if (!(in >> std::quoted(p.name)) || !ValidName(p.name)) return false;
        for (const auto &old : parsed) if (Fold(old.name) == Fold(p.name)) return false;
        for (auto &pair : p.buttons) for (auto &b : pair.Buttons)
            if (!ReadBinding(in, b, false, p.vr)) return false;
        for (int i = 0; i < (version >= 3 ? 3 : 2); ++i)
            for (auto &b : p.menuXY[i].Buttons)
                if (!ReadBinding(in, b, true, p.vr)) return false;
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < i; ++j)
                for (const auto &x : p.menuXY[i].Buttons)
                    for (const auto &y : p.menuXY[j].Buttons)
                        if (x.IsSet && y.IsSet && x.InputDevice == y.InputDevice && x.ButtonIndex == y.ButtonIndex) return false;
        int hotkeys, painting;
        if (!(in >> hotkeys >> painting) || hotkeys < 0 || hotkeys > 1 || painting < 0 || painting > 1) return false;
        p.hotkeysSet = hotkeys != 0;
        p.paintingTools = painting != 0;
        for (auto &h : p.hotkeys)
            if (!(in >> h.key >> h.mods) || (h.key != -1 && (h.key < 32 || h.key > 348)) ||
                h.mods < 0 || h.mods > 7) return false;
        parsed.push_back(p);
    }
    in >> std::ws;
    if (!in.eof()) return false;
    items = std::move(parsed);
    return true;
}
bool ControllerPresetsPage::Commit(const std::vector<Preset> &items)
{
    if (m_readFailed) { Status("Preset file unreadable - not overwritten"); return false; }
    const auto text = Serialize(items);
    std::vector<Preset> validated;
    if (!Parse(text, validated)) { Status("Invalid preset data - not saved"); return false; }
    // Recheck on explicit writes only. Avoid overwriting changes made
    // by the other app since this page was opened (not a cross-app lock).
    if (m_platform->RomsFileExists(CollectionFile(), false) != m_collectionExists ||
        m_platform->ReadRomsFile(CollectionFile(), false) != m_collectionBytes)
    {
        LoadCollection();
        Status("Presets changed in other app - try again");
        Refresh();
        return false;
    }
    if (!m_platform->WriteRomsFile(CollectionFile(), false, text.data(), text.size()))
    {
        Status("Could not save presets"); return false;
    }
    m_presets = std::move(validated);
    m_collectionExists = true;
    m_collectionBytes.assign(text.begin(), text.end());
    return true;
}
bool ControllerPresetsPage::NameAvailable(const std::string &name, int except) const
{
    if (!ValidName(name)) return false;
    for (int i = 0; i < int(m_presets.size()); ++i)
        if (i != except && Fold(name) == Fold(m_presets[i].name)) return false;
    return true;
}
ControllerPresetsPage::Preset ControllerPresetsPage::Snapshot(const std::string &name) const
{
    Preset p; p.name = name; p.vr = m_vr;
    // While VB is active, snapshot the inactive standard profile instead
    // of mislabeling hardware-specific bindings as a standard controller.
    const bool vb = m_settings->virtualBoyControllerMode;
    for (int i = 0; i < 16; ++i) p.buttons[i] = vb ? m_settings->inactiveVbButtons[i] : m_settings->vbButtons[i];
    for (int i = 0; i < 3; ++i) p.menuXY[i] = m_settings->menuXY[i];
    for (int i = 0; i < kHotkeySlots; ++i) p.hotkeys[i] = vb ? m_settings->inactiveHotkeys[i] : m_settings->hotkeys[i];
    p.hotkeysSet = vb ? m_settings->inactiveHotkeysSet : m_settings->hotkeysSet;
    p.paintingTools = vb ? m_settings->inactivePaintingTools : m_settings->paintingTools;
    return p;
}
bool ControllerPresetsPage::CustomSelected() const { return m_selected >= 2 && m_selected - 2 < int(m_presets.size()); }

void ControllerPresetsPage::Init(UiRenderer &ui, const UiMenuResources &resources)
{
    m_settings = resources.settings;
    m_platform = resources.platform;
    m_vr = resources.buttonMappingProfile == ButtonMappingProfile::Vr;
    m_list = MakeList(ui, resources);
    m_list->AddHeader("Controller profiles");
    m_active = m_list->AddEntry("Working profile");
    m_choice = m_list->AddEntry("Preset", [this](MenuItem *) { Cycle(1); },
        [this](MenuItem *) { Cycle(-1); }, [this](MenuItem *) { Cycle(1); }, UiIconId::Mapping);
    m_apply = m_list->AddEntry("Apply selected", [this](MenuItem *) { Apply(); });
    m_status = m_list->AddEntry("Choose a preset");
    m_status->dim = true;
    m_list->AddHeader("Custom presets");
    m_save = m_list->AddEntry("Save standard profile as new", [this](MenuItem *) { EditName(false); }, nullptr, nullptr, UiIconId::Save);
    m_update = m_list->AddEntry("Update selected from standard", [this](MenuItem *) { UpdateSelected(); });
    m_rename = m_list->AddEntry("Rename selected", [this](MenuItem *) { EditName(true); });
    m_delete = m_list->AddEntry("Delete selected", [this](MenuItem *) { DeleteSelected(); });
    m_list->AddHeader("Import / export");
    m_list->AddEntry("Import presets...", [this](MenuItem *) { PickImport(); });
    m_list->AddEntry("Export all custom presets", [this](MenuItem *) { Export(false, true); });
    m_export = m_list->AddEntry("Export selected preset", [this](MenuItem *) { Export(false); });
    auto paste = m_list->AddEntry("Paste preset", [this](MenuItem *) { Import(true); });
    m_copy = m_list->AddEntry("Copy preset", [this](MenuItem *) { Export(true); });
    paste->Visible = m_platform && m_platform->HasClipboard();
    m_menu.MenuItems.push_back(m_list);
    m_menu.BackPress = [this]() { if (settingsPage) Navigate(settingsPage, -1); };
    m_menu.Init();
    Refresh();
}
void ControllerPresetsPage::LoadCollection()
{
    m_collectionExists = m_platform->RomsFileExists(CollectionFile(), false);
    m_collectionBytes = m_platform->ReadRomsFile(CollectionFile(), false);
    std::vector<Preset> items;
    m_readFailed = m_collectionBytes.empty() ? m_collectionExists :
        !Parse(std::string(m_collectionBytes.begin(), m_collectionBytes.end()), items);
    if (!m_readFailed && !m_collectionExists && m_collectionBytes.empty())
    {
        // First use: merge both legacy collections, keeping their source
        // platform and leaving original files untouched.
        for (const char *file : {"controller-presets.txt", "controller-presets-vr.txt"})
        {
            const auto bytes = m_platform->ReadRomsFile(file, true);
            if (bytes.empty() && !m_platform->RomsFileExists(file, true)) continue;
            std::vector<Preset> legacy;
            if (!Parse(std::string(bytes.begin(), bytes.end()), legacy)) { m_readFailed = true; break; }
            for (auto &p : legacy)
            {
                const std::string base = p.name;
                int suffix = 1;
                while (std::any_of(items.begin(), items.end(), [&](const Preset &old) { return Fold(old.name) == Fold(p.name); }))
                {
                    const std::string tail = " (" + std::string(p.vr ? "VR " : "PC ") + std::to_string(suffix++) + ")";
                    p.name = base.substr(0, 32 - tail.size()) + tail;
                }
                items.push_back(p);
            }
        }
        if (items.size() > kMaxPresets) m_readFailed = true;
        if (!m_readFailed)
        {
            const auto text = Serialize(items);
            if (m_platform->WriteRomsFile(CollectionFile(), false, text.data(), text.size()))
            {
                m_collectionExists = true;
                m_collectionBytes.assign(text.begin(), text.end());
            }
            else m_readFailed = true;
        }
    }
    if (!m_readFailed) m_presets = std::move(items);
    else
    {
        m_presets.clear();
        Status("Preset storage unavailable - not overwritten");
    }
    m_selected = std::clamp(m_selected, 0, int(m_presets.size()) + 1);
}
void ControllerPresetsPage::OnShow()
{
    if (!m_platform || !m_settings) return;
    DismissOverlay();
    m_warningPointerConsumed = false;
    LoadCollection();
    m_deleteConfirm = false;
    Refresh();
}
void ControllerPresetsPage::Status(const std::string &text, bool success)
{
    if (m_status) { m_status->SetText(text); m_status->accent = success; }
}
void ControllerPresetsPage::Refresh()
{
    if (!m_settings || !m_choice) return;
    m_active->SetValue(m_settings->virtualBoyControllerMode ? "Virtual Boy" : "Standard");
    m_choice->SetValue(m_selected == 0 ? "Standard" : m_selected == 1 ? "Virtual Boy controller mode" :
                      CustomSelected() ? m_presets[m_selected - 2].name : "Standard");
    const bool custom = CustomSelected();
    m_update->Visible = m_rename->Visible = m_delete->Visible = custom;
    m_export->Visible = custom;
    m_copy->Visible = custom && m_platform && m_platform->HasClipboard();
    m_delete->SetText(m_deleteConfirm ? "Confirm delete selected" : "Delete selected");
}
void ControllerPresetsPage::Cycle(int delta)
{
    m_selected = (m_selected + delta + int(m_presets.size()) + 2) % (int(m_presets.size()) + 2);
    m_deleteConfirm = false;
    Status("Choose Apply selected");
    Refresh();
}
void ControllerPresetsPage::Apply()
{
    if (!m_settings || !m_platform) return;
    m_deleteConfirm = false;
    if (m_selected == 1)
    {
        if (!m_settings->virtualBoyControllerMode && !m_settings->virtualBoyModeWarningAccepted)
        {
            m_controllerWarning = true;
            m_warningYes = false;
            return;
        }
    }
    AppSettings previous = *m_settings;
    m_settings->SetControllerMode(m_selected == 1);
    if (CustomSelected())
    {
        const auto &p = m_presets[m_selected - 2];
        for (int i = 0; i < 16; ++i)
        {
            if (p.vr == m_vr) m_settings->vbButtons[i] = p.buttons[i];
            else
            {
                // Preserve receiver-specific keyboard/Touch bindings. Replace
                // the gamepad part with the source preset, using available slots.
                ButtonMapper::MappedButtons merged{};
                int n = 0;
                for (const auto &b : m_settings->vbButtons[i].Buttons)
                    if (b.IsSet && b.InputDevice != ButtonMapper::DeviceGamepad && n < 2) merged.Buttons[n++] = b;
                for (const auto &b : p.buttons[i].Buttons)
                    if (b.IsSet && b.InputDevice == ButtonMapper::DeviceGamepad && n < 2) merged.Buttons[n++] = b;
                m_settings->vbButtons[i] = merged;
            }
            // A snapshot describes the complete mapping. Empty slots in
            // its existing file format are intentional, even after restart.
            for (auto &b : m_settings->vbButtons[i].Buttons)
                if (!b.IsSet) b = ButtonMapper::ClearedBinding;
        }
        for (int i = 0; i < 3; ++i)
        {
            auto &target = m_settings->menuXY[i];
            if (p.vr == m_vr) target = p.menuXY[i];
            else
            {
                ButtonMapper::MappedButtons merged{};
                int n = 0;
                for (const auto &b : target.Buttons)
                    if (b.IsSet && b.InputDevice != ButtonMapper::DeviceGamepad) merged.Buttons[n++] = b;
                for (const auto &b : p.menuXY[i].Buttons)
                    if (b.IsSet && b.InputDevice == ButtonMapper::DeviceGamepad && n < 2) merged.Buttons[n++] = b;
                target = merged;
            }
        }
        if (!m_vr && !p.vr)
        {
            for (int i = 0; i < kHotkeySlots; ++i) m_settings->hotkeys[i] = p.hotkeys[i];
            m_settings->hotkeysSet = p.hotkeysSet;
            m_settings->paintingTools = p.paintingTools;
        }
    }
    if (!m_settings->Save(*m_platform)) { *m_settings = previous; Status("Could not save settings"); }
    else Status("Preset applied", true);
    Refresh();
}
void ControllerPresetsPage::EditName(bool rename)
{
    if (!textInput || m_readFailed || (rename && !CustomSelected())) return;
    if (!rename && m_presets.size() >= kMaxPresets) { Status("Preset limit reached"); return; }
    const int index = rename ? m_selected - 2 : -1;
    m_deleteConfirm = false;
    textInput->back = this;
    textInput->sidebarItem = sidebarItem;
    textInput->Open(rename ? "Rename preset" : "Name controller preset", rename ? m_presets[index].name : "", false,
        [this, index](const std::string &name)
        {
            if (!NameAvailable(name, index)) { Status("Invalid or duplicate name (1-32 ASCII characters)"); return; }
            auto items = m_presets;
            if (index >= 0) items[index].name = name;
            else items.push_back(Snapshot(name));
            if (Commit(items))
            {
                m_selected = index >= 0 ? index + 2 : int(items.size()) + 1;
                Status("Preset saved");
            }
            Refresh();
        });
    Navigate(textInput, 1);
}
void ControllerPresetsPage::UpdateSelected()
{
    if (!CustomSelected()) return;
    auto items = m_presets;
    const int index = m_selected - 2;
    items[index] = Snapshot(items[index].name);
    m_deleteConfirm = false;
    if (Commit(items)) Status("Preset updated");
    Refresh();
}
void ControllerPresetsPage::DeleteSelected()
{
    if (!CustomSelected()) return;
    if (!m_deleteConfirm) { m_deleteConfirm = true; Status("Press Delete again to confirm"); Refresh(); return; }
    auto items = m_presets;
    items.erase(items.begin() + m_selected - 2);
    if (Commit(items)) { m_selected = 0; Status("Preset deleted"); m_choice->Select(); }
    m_deleteConfirm = false;
    Refresh();
}
void ControllerPresetsPage::Notice(const std::string &title, const std::string &detail)
{
    m_notice = title;
    m_detail = detail;
    Status(title);
}

void ControllerPresetsPage::PickImport()
{
    m_deleteConfirm = false;
    Refresh();
    m_files.clear();
    for (const auto &name : m_platform->ListRomsSubfolder("Controller Presets"))
    {
        const auto key = Fold(name);
        if (key.size() > 4 && key.substr(key.size() - 4) == ".txt" &&
            key != "controller-presets.txt" && name.find_first_of("/\\:") == std::string::npos)
            m_files.push_back(name);
    }
    if (m_files.empty())
    {
        Notice("No preset files found", "Put a .txt export in the Controller Presets folder.");
        return;
    }
    m_fileIndex = 0;
    CycleFile(0);
}

void ControllerPresetsPage::CycleFile(int delta)
{
    m_fileIndex = (m_fileIndex + m_files.size() + delta) % m_files.size();
    m_detail = "File " + std::to_string(m_fileIndex + 1) + " of " + std::to_string(m_files.size());
}

void ControllerPresetsPage::Import(bool clipboard)
{
    m_deleteConfirm = false;
    Refresh();
    std::string text;
    if (clipboard) text = m_platform->GetClipboardText();
    else
    {
        const auto bytes = m_platform->ReadLimitedRomsFile("Controller Presets/" + m_files[m_fileIndex], kMaxBytes);
        m_files.clear();
        text.assign(bytes.begin(), bytes.end());
    }
    std::vector<Preset> imported;
    if (!Parse(text, imported) || imported.empty() || (clipboard && imported.size() != 1))
    {
        Notice("Import failed", "Invalid, empty or unreadable preset data.");
        return;
    }
    auto items = m_presets;
    for (const auto &p : imported)
        if (NameAvailable(p.name)) items.push_back(p);
    const size_t added = items.size() - m_presets.size();
    if (!added) { Notice("Nothing imported", "All preset names already exist."); return; }
    if (items.size() > kMaxPresets) { Notice("Import failed", "48 preset limit exceeded. Nothing added."); return; }
    if (!Commit(items))
    {
        m_notice = "Import failed";
        m_detail = "Check preset storage and reload the collection.";
        return;
    }
    m_selected = int(items.size() - added) + 2;
    Notice("Import successful", "Added " + std::to_string(added) + "   Skipped " +
           std::to_string(imported.size() - added) + "   No presets applied");
    Refresh();
}

void ControllerPresetsPage::Export(bool clipboard, bool all)
{
    m_deleteConfirm = false;
    Refresh();
    if (m_presets.empty()) { Notice("Nothing to export", "Save a custom preset first."); return; }
    if (!all && !CustomSelected()) return;
    const auto text = all ? Serialize(m_presets) : Serialize({m_presets[m_selected - 2]});
    if (clipboard) { m_platform->SetClipboardText(text, false); Status("Preset copied"); return; }
    const std::string name = all ? "controller-presets-export.txt" : "controller-preset-export.txt";
    if (m_platform->WriteRomsFile("Controller Presets/" + name, false, text.data(), text.size()))
        Notice("Export successful", "Controller Presets/" + name);
    else Notice("Export failed", "Could not write the preset file.");
}

void ControllerPresetsPage::Update(uint32_t *buttonState, uint32_t *lastButtonState, float deltaSeconds)
{
    if (m_warningPointerConsumed)
    {
        m_warningPointerConsumed = false;
        return;
    }
    if (m_controllerWarning || !m_notice.empty() || !m_files.empty())
    {
        using namespace ButtonMapper;
        auto fresh = [&](int device, int button) {
            return (buttonState[device] & ButtonMapping[button]) && !(lastButtonState[device] & ButtonMapping[button]);
        };
        auto any = [&](int button) { return fresh(DeviceGamepad, button) || fresh(DeviceLeftTouch, button) || fresh(DeviceRightTouch, button); };
        if (!m_notice.empty() || !m_files.empty())
        {
            if (any(EmuButton_B)) DismissOverlay();
            else if (any(EmuButton_A))
            {
                if (m_files.empty()) DismissOverlay();
                else Import(false);
            }
            else if (!m_files.empty())
            {
                if (any(EmuButton_Left) || fresh(DeviceGamepad, EmuButton_LeftStickLeft)) CycleFile(-1);
                else if (any(EmuButton_Right) || fresh(DeviceGamepad, EmuButton_LeftStickRight)) CycleFile(1);
            }
            return;
        }
        if (any(EmuButton_B)) FinishControllerWarning(false);
        else if (any(EmuButton_A)) FinishControllerWarning(m_warningYes);
        else if (any(EmuButton_Left) || fresh(DeviceGamepad, EmuButton_LeftStickLeft)) m_warningYes = false;
        else if (any(EmuButton_Right) || fresh(DeviceGamepad, EmuButton_LeftStickRight)) m_warningYes = true;
        return;
    }
    MenuPage::Update(buttonState, lastButtonState, deltaSeconds);
    if (m_controllerWarning) return;
}

bool ControllerPresetsPage::DismissOverlay()
{
    if (!m_notice.empty() || !m_files.empty())
    {
        m_notice.clear();
        m_files.clear();
        return true;
    }
    if (!m_controllerWarning) return false;
    FinishControllerWarning(false);
    return true;
}

void ControllerPresetsPage::SetFocused(bool focused)
{
    if (!focused) DismissOverlay();
    MenuPage::SetFocused(focused);
}

std::vector<MenuHint> ControllerPresetsPage::Hints() const
{
    if (!m_notice.empty()) return {{UiIconId::ButtonA, "OK"}};
    if (!m_files.empty()) return {{UiIconId::ButtonA, "Import"}, {UiIconId::ButtonB, "Cancel"}};
    return m_controllerWarning ? std::vector<MenuHint>{{UiIconId::ButtonA, "Select"}, {UiIconId::ButtonB, "Cancel"}} : MenuPage::Hints();
}

void ControllerPresetsPage::HandlePointer(const MenuPointer &pointer)
{
    if (!m_notice.empty() || !m_files.empty())
    {
        if (!pointer.clicked) return;
        m_warningPointerConsumed = true;
        const float cx = kWarningX + kWarningW/2;
        if (!m_files.empty() && pointer.y >= kWarningY+55 && pointer.y < kWarningY+72)
        {
            if (pointer.x >= kWarningNoX && pointer.x < kWarningNoX+kWarningButtonW) CycleFile(-1);
            if (pointer.x >= kWarningYesX && pointer.x < kWarningYesX+kWarningButtonW) CycleFile(1);
        }
        if (pointer.y >= kWarningButtonY && pointer.y < kWarningButtonY+17)
        {
            if (m_files.empty())
            {
                if (pointer.x >= cx-39 && pointer.x < cx+39) DismissOverlay();
            }
            else if (pointer.x >= kWarningNoX && pointer.x < kWarningNoX+kWarningButtonW) DismissOverlay();
            else if (pointer.x >= kWarningYesX && pointer.x < kWarningYesX+kWarningButtonW) Import(false);
        }
        return;
    }
    if (!m_controllerWarning)
    {
        MenuPage::HandlePointer(pointer);
        if ((m_controllerWarning || !m_notice.empty() || !m_files.empty()) && pointer.clicked) m_warningPointerConsumed = true;
        return;
    }
    if (pointer.y >= kWarningButtonY && pointer.y < kWarningButtonY + 17.0f)
    {
        const bool no = pointer.x >= kWarningNoX && pointer.x < kWarningNoX + kWarningButtonW;
        const bool yes = pointer.x >= kWarningYesX && pointer.x < kWarningYesX + kWarningButtonW;
        if ((no || yes) && (pointer.moved || pointer.clicked)) m_warningYes = yes;
        if ((no || yes) && pointer.clicked)
        {
            m_warningPointerConsumed = true;
            FinishControllerWarning(yes);
        }
    }
}

void ControllerPresetsPage::Draw(UiRenderer &ui, int dx, int dy, float progress, float dist, float a)
{
    MenuPage::Draw(ui, dx, dy, progress, dist, a);
    if ((!m_controllerWarning && m_notice.empty() && m_files.empty()) || !m_resources) return;
    const float ox = dx * progress * dist, oy = dy * progress * dist;
    auto fade = [a](XrColor4f c) { c.a *= a; return c; };
    const float x = kWarningX + ox, y = kWarningY + oy;
    ui.DrawQuad(kContentX + ox, kContentTop + oy, kContentWidth, kContentHeight, {0.02f,0.02f,0.03f,0.72f*a});
    ui.DrawQuadRounded(x-1, y-1, kWarningW+2, kWarningH+2, fade(kMenuLineColor), 6.0f);
    ui.DrawQuadRounded(x, y, kWarningW, kWarningH, fade(kMenuSidebarColor), 5.0f);
    auto centered = [&](UiFontHandle font, const char *text, float cx, float cy, XrColor4f ink)
    {
        const float tw = ui.GetTextWidth(font, text);
        const float scale = tw > kWarningW-16.0f ? (kWarningW-16.0f)/tw : 1.0f;
        ui.DrawText(font, text, cx-tw*scale/2, cy-(ui.GetFontPHeight(font)/2+ui.GetFontPStart(font))*scale, scale, fade(ink));
    };
    if (!m_notice.empty() || !m_files.empty())
    {
        const float cx = x+kWarningW/2;
        auto button = [&](float bx, float by, const char *label, bool primary)
        {
            ui.DrawQuadRounded(bx, by, kWarningButtonW, 17, fade(primary ? kMenuSelectionFillColor : kMenuCardColor), 4);
            centered(m_resources->bodyFont, label, bx+kWarningButtonW/2, by+8.5f, primary ? kMenuSelectionColor : kMenuTextColor);
        };
        if (m_files.empty())
        {
            centered(m_resources->bodyBoldFont, m_notice.c_str(), cx, y+24, kMenuSelectionColor);
            centered(m_resources->cardFont, m_detail.c_str(), cx, y+50, kMenuTextColor);
            button(cx-kWarningButtonW/2, kWarningButtonY+oy, "OK", true);
        }
        else
        {
            centered(m_resources->bodyBoldFont, "Import presets", cx, y+11, kMenuSelectionColor);
            centered(m_resources->cardFont, m_detail.c_str(), cx, y+25, kMenuTextColor);
            centered(m_resources->bodyFont, m_files[m_fileIndex].c_str(), cx, y+41, kMenuTextColor);
            button(kWarningNoX+ox, y+55, "< Previous", false);
            button(kWarningYesX+ox, y+55, "Next >", false);
            button(kWarningNoX+ox, kWarningButtonY+oy, "Cancel", false);
            button(kWarningYesX+ox, kWarningButtonY+oy, "Import", true);
        }
        return;
    }
    centered(m_resources->bodyBoldFont, "Virtual Boy controller mode", x+kWarningW/2, y+11, kMenuSelectionColor);
    for (int i = 0; i < 5; ++i)
        centered(m_resources->cardFont, kWarningLines[i], x+kWarningW/2, y+26+i*11, kMenuTextColor);
    for (int i = 0; i < 2; ++i)
    {
        const bool yes = i == 1, selected = yes == m_warningYes;
        const float bx = (yes ? kWarningYesX : kWarningNoX) + ox, by = kWarningButtonY + oy;
        ui.DrawQuadRounded(bx, by, kWarningButtonW, 17, fade(selected ? kMenuSelectionFillColor : kMenuCardColor), 4);
        centered(selected ? m_resources->bodyBoldFont : m_resources->bodyFont, yes ? "Yes" : "No",
                 bx+kWarningButtonW/2, by+8.5f, selected ? kMenuSelectionColor : kMenuTextColor);
    }
}

void ControllerPresetsPage::FinishControllerWarning(bool yes)
{
    if (!m_controllerWarning) return;
    m_controllerWarning = false;
    if (!yes) return;
    const AppSettings previous = *m_settings;
    m_settings->virtualBoyModeWarningAccepted = true;
    m_settings->SetControllerMode(true);
    if (!m_settings->Save(*m_platform)) { *m_settings = previous; Status("Could not save settings"); }
    else Status("Preset applied", true);
    Refresh();
}
