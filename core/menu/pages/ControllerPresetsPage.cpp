#include "menu/pages/ControllerPresetsPage.h"
#include "menu/pages/SettingsPage.h"
#include "menu/pages/TextInputPage.h"
#include "io/Platform.h"
#include "input/ButtonMapping.h"
#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>

namespace
{
    using namespace ButtonMapper;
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
            if (dev != DeviceGamepad || !IsMenuShortcutButton(bit)) return false;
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
    return m_vr ? "controller-presets-vr.txt" : "controller-presets.txt";
}
std::string ControllerPresetsPage::TransferFile(bool importing) const
{
    return std::string(importing ? "controller-preset-import" : "controller-preset-export") + (m_vr ? "-vr.txt" : ".txt");
}
std::string ControllerPresetsPage::Serialize(const std::vector<Preset> &items) const
{
    std::ostringstream out;
    out << "VBoyColorQOL-controller-presets 1 " << (m_vr ? "vr" : "desktop") << ' ' << items.size() << '\n';
    for (const auto &p : items)
    {
        out << std::quoted(p.name) << '\n';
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
        version != 1 || platform != (m_vr ? "vr" : "desktop") || count < 0 || count > int(kMaxPresets)) return false;
    std::vector<Preset> parsed;
    for (int i = 0; i < count; ++i)
    {
        Preset p;
        if (!(in >> std::quoted(p.name)) || !ValidName(p.name)) return false;
        for (const auto &old : parsed) if (Fold(old.name) == Fold(p.name)) return false;
        for (auto &pair : p.buttons) for (auto &b : pair.Buttons)
            if (!ReadBinding(in, b, false, m_vr)) return false;
        for (auto &pair : p.menuXY) for (auto &b : pair.Buttons)
            if (!ReadBinding(in, b, true, m_vr)) return false;
        for (const auto &x : p.menuXY[0].Buttons)
            for (const auto &y : p.menuXY[1].Buttons)
                if (x.IsSet && y.IsSet && x.ButtonIndex == y.ButtonIndex) return false;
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
    if (!m_platform->WriteRomsFile(CollectionFile(), true, text.data(), text.size()))
    {
        Status("Could not save presets"); return false;
    }
    m_presets = std::move(validated);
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
    Preset p; p.name = name;
    // While VB is active, snapshot the inactive standard profile instead
    // of mislabeling hardware-specific bindings as a standard controller.
    const bool vb = m_settings->virtualBoyControllerMode;
    for (int i = 0; i < 16; ++i) p.buttons[i] = vb ? m_settings->inactiveVbButtons[i] : m_settings->vbButtons[i];
    for (int i = 0; i < 2; ++i) p.menuXY[i] = m_settings->menuXY[i];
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
    m_list->AddHeader("Custom presets");
    m_save = m_list->AddEntry("Save standard profile as new", [this](MenuItem *) { EditName(false); }, nullptr, nullptr, UiIconId::Save);
    m_update = m_list->AddEntry("Update selected from standard", [this](MenuItem *) { UpdateSelected(); });
    m_rename = m_list->AddEntry("Rename selected", [this](MenuItem *) { EditName(true); });
    m_delete = m_list->AddEntry("Delete selected", [this](MenuItem *) { DeleteSelected(); });
    m_list->AddHeader("Import / export");
    m_list->AddEntry("Import preset file", [this](MenuItem *) { Import(false); });
    m_export = m_list->AddEntry("Export preset file", [this](MenuItem *) { Export(false); });
    auto paste = m_list->AddEntry("Paste preset", [this](MenuItem *) { Import(true); });
    m_copy = m_list->AddEntry("Copy preset", [this](MenuItem *) { Export(true); });
    paste->Visible = m_platform && m_platform->HasClipboard();
    m_list->AddSpacer(6.0f);
    m_status = m_list->AddEntry("Choose a preset");
    m_status->dim = true;
    m_menu.MenuItems.push_back(m_list);
    m_menu.BackPress = [this]() { if (settingsPage) Navigate(settingsPage, -1); };
    m_menu.Init();
    Refresh();
}
void ControllerPresetsPage::OnShow()
{
    if (!m_platform || !m_settings) return;
    auto bytes = m_platform->ReadRomsFile(CollectionFile(), true);
    std::vector<Preset> items;
    m_readFailed = bytes.empty() ? m_platform->RomsFileExists(CollectionFile(), true) :
                                  !Parse(std::string(bytes.begin(), bytes.end()), items);
    if (!m_readFailed) m_presets = std::move(items);
    else
    {
        // Do not display/apply a stale collection from another data folder.
        m_presets.clear();
        Status("Preset file unreadable - not overwritten");
    }
    m_selected = std::clamp(m_selected, 0, int(m_presets.size()) + 1);
    m_deleteConfirm = false;
    Refresh();
}
void ControllerPresetsPage::Status(const std::string &text) { if (m_status) m_status->SetText(text); }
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
            if (settingsPage)
            {
                Navigate(settingsPage, -1);
                settingsPage->SelectVirtualBoyPreset();
            }
            return;
        }
    }
    AppSettings previous = *m_settings;
    m_settings->SetControllerMode(m_selected == 1);
    if (CustomSelected())
    {
        const auto &p = m_presets[m_selected - 2];
        for (int i = 0; i < 16; ++i) m_settings->vbButtons[i] = p.buttons[i];
        for (int i = 0; i < 2; ++i) m_settings->menuXY[i] = p.menuXY[i];
        if (!m_vr)
        {
            for (int i = 0; i < kHotkeySlots; ++i) m_settings->hotkeys[i] = p.hotkeys[i];
            m_settings->hotkeysSet = p.hotkeysSet;
            m_settings->paintingTools = p.paintingTools;
        }
    }
    if (!m_settings->Save(*m_platform)) { *m_settings = previous; Status("Could not save settings"); }
    else Status("Preset applied");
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
void ControllerPresetsPage::Import(bool clipboard)
{
    m_deleteConfirm = false;
    if (m_readFailed || m_presets.size() >= kMaxPresets) { Status("Cannot import - preset storage unavailable or full"); return; }
    std::string text;
    if (clipboard) text = m_platform->GetClipboardText();
    else
    {
        const auto bytes = m_platform->ReadRomsFile(TransferFile(true), true);
        text.assign(bytes.begin(), bytes.end());
    }
    std::vector<Preset> imported;
    if (!Parse(text, imported) || imported.size() != 1) { Status("Invalid or missing preset (wrong platform?)"); return; }
    if (!NameAvailable(imported[0].name)) { Status("A preset with this name already exists"); return; }
    auto items = m_presets;
    items.push_back(imported[0]);
    if (Commit(items)) { m_selected = int(items.size()) + 1; Status("Preset imported - choose Apply"); }
    Refresh();
}
void ControllerPresetsPage::Export(bool clipboard)
{
    m_deleteConfirm = false;
    if (!CustomSelected()) return;
    const auto text = Serialize({m_presets[m_selected - 2]});
    if (clipboard) { m_platform->SetClipboardText(text, false); Status("Preset copied"); }
    else if (m_platform->WriteRomsFile(TransferFile(false), true, text.data(), text.size()))
        Status("Exported: " + TransferFile(false));
    else Status("Could not export preset");
    Refresh();
}
