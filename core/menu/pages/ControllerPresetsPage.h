#pragma once
#include "menu/MenuPage.h"
#include "io/Settings.h"
#include <memory>
#include <string>
#include <vector>

class SettingsPage;
class TextInputPage;
class Platform;

// Named snapshots of the standard controller profile. The VB mode remains
// a protected, independent working profile, with its existing hardware warning.
class ControllerPresetsPage : public MenuPage
{
public:
    SettingsPage *settingsPage = nullptr;
    TextInputPage *textInput = nullptr;
    void Init(UiRenderer &ui, const UiMenuResources &resources) override;
    void OnShow() override;
    void Update(uint32_t *buttonState, uint32_t *lastButtonState, float deltaSeconds) override;
    void SetFocused(bool focused) override;
    bool DismissOverlay() override;
    std::vector<MenuHint> Hints() const override;
    void Draw(UiRenderer &ui, int dx, int dy, float progress, float dist, float alpha) override;
    void HandlePointer(const MenuPointer &pointer) override;
    std::string Title() const override { return "Controller presets"; }
private:
    struct Preset
    {
        std::string name;
        bool vr = false; // platform of the saved bindings
        ButtonMapper::MappedButtons buttons[16]{};
        ButtonMapper::MappedButtons menuXY[3] = {
            {}, {}, {{{true, ButtonMapper::DeviceGamepad, ButtonMapper::EmuButton_LThumb}, {}}}
        };
        Hotkey hotkeys[kHotkeySlots]{};
        bool hotkeysSet = false;
        bool paintingTools = false;
    };
    static constexpr size_t kMaxPresets = 48;
    std::string CollectionFile() const;
    void PickImport();
    void CycleFile(int delta);
    void Notice(const std::string &title, const std::string &detail);
    std::vector<std::string> m_files;
    size_t m_fileIndex = 0;
    std::string m_notice, m_detail;
    std::string Serialize(const std::vector<Preset> &items) const;
    bool Parse(const std::string &text, std::vector<Preset> &items) const;
    bool Commit(const std::vector<Preset> &items);
    bool NameAvailable(const std::string &name, int except = -1) const;
    Preset Snapshot(const std::string &name) const;
    bool CustomSelected() const;
    void Refresh();
    void Cycle(int delta);
    void Apply();
    void EditName(bool rename);
    void UpdateSelected();
    void DeleteSelected();
    void Import(bool clipboard);
    void Export(bool clipboard, bool all = false);
    void Status(const std::string &text, bool success = false);
    void FinishControllerWarning(bool yes);
    void LoadCollection();
    bool m_controllerWarning = false, m_warningYes = false, m_warningPointerConsumed = false;
    bool m_collectionExists = false;
    std::vector<uint8_t> m_collectionBytes;
    AppSettings *m_settings = nullptr;
    Platform *m_platform = nullptr;
    bool m_vr = false;
    bool m_readFailed = false;
    int m_selected = 0; // Standard, VB, then custom records
    bool m_deleteConfirm = false;
    std::vector<Preset> m_presets;
    std::shared_ptr<MenuList> m_list;
    std::shared_ptr<MenuList::Entry> m_choice, m_active, m_status, m_apply, m_save, m_update, m_rename, m_delete, m_copy, m_export;
};
