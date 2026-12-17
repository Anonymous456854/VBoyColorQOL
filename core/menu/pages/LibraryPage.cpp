#include "menu/pages/LibraryPage.h"
#include "menu/pages/GameControlsPage.h"
#include "menu/pages/TextInputPage.h"
#include "emu/Emulator.h"
#include "io/Platform.h"
#include "io/Settings.h"
#include "menu/AppMenu.h"
#include "menu/ThumbnailLibrary.h"
#include "menu/pages/AppMenuLayout.h"
#include "menu/pages/LibraryGrid.h"

#include <algorithm>
#include <cmath>

namespace
{
    // The list/cards switch, top right, the sort chip left of it, and the
    // filter (all games / only those with a color pack) left of that.
    constexpr float kChipW = 36.0f, kChipH = 13.0f;
    constexpr float kChipX = kContentRight - kChipW;
    constexpr float kChipY = kPageTitleY + (kPageTitleHeight - kChipH) / 2.0f;
    constexpr float kSortW = 50.0f; // Room for the "Unreleased" sort label
    constexpr float kSortX = kChipX - 4.0f - kSortW;
    constexpr float kFilterW = 40.0f;
    constexpr float kFilterX = kSortX - 4.0f - kFilterW;
    // On headsets with passthrough: AR (the room around the screen) on/off,
    // left of the filter.
    constexpr float kArW = 32.0f;
    constexpr float kArX = kFilterX - 4.0f - kArW;
    constexpr const char *kArLabel = "AR";
    constexpr const char *kFilterAll = "All";
    constexpr const char *kNoPacks = "None of these games has a color pack";
    constexpr const char *kLookingForPacks = "Looking for color packs\xE2\x80\xA6";
    constexpr const char *kSortAz = "A\xE2\x80\x93Z";
    constexpr const char *kSortRecent = "Recent";
    using SortMode = ThumbnailLibrary::SortMode;
    // Logical entries 1 and 2 share a single visual row. All other entries
    // occupy the full width. Search lives solely in the header.
    constexpr SortMode kSortModes[] = {SortMode::Az, SortMode::US, SortMode::JP, SortMode::Official,
                                       SortMode::Unreleased, SortMode::Homebrew, SortMode::Score};
    constexpr const char *kSortNames[] = {kSortAz, "US", "JP", "Official", "Unreleased", "Homebrew", "High to low score"};
    constexpr int kSortCount = 7;
    constexpr int kPickerCount = kSortCount + 1;
    constexpr int kRegionRow = 1;
    constexpr int kPickerRows = kPickerCount - 1;
    constexpr bool IsRegionChoice(int i) { return i == 1 || i == 2; }
    constexpr int PickerRow(int i) { return i >= 2 ? i - 1 : i; }
    constexpr int PickerIndex(int row, bool right) { return row == kRegionRow ? (right ? 2 : 1) : row > kRegionRow ? row + 1 : row; }
    constexpr float kSearchW = 16.0f;
    constexpr float kOverviewW = 16.0f;
    constexpr float kPopupX = kContentX + 119.0f, kPopupW = 96.0f, kPopupRow = 15.0f;
    constexpr float kPopupBottom = kContentBottom - 2.0f;
    constexpr float kPopupY = kPopupBottom - kPopupRow * kPickerRows - 8.0f;
    constexpr const char *kMakingText = " \xC2\xB7 making thumbnails\xE2\x80\xA6";
    constexpr const char *kDownloadingText = " \xC2\xB7 loading covers\xE2\x80\xA6";

    XrColor4f WithAlpha(XrColor4f c, float alpha)
    {
        c.a *= alpha;
        return c;
    }
} // namespace

void LibraryPage::Init(UiRenderer &ui, const UiMenuResources &resources)
{
    m_library = resources.thumbnails;
    m_emulator = resources.emulator;
    m_appMenu = resources.appMenu;
    m_settings = resources.settings;
    m_platform = resources.platform;
    ui.EnsureGlyphsForText(resources.cardFont, kMakingText);
    ui.EnsureGlyphsForText(resources.cardFont, kDownloadingText);
    if (m_recentView)
        ui.EnsureGlyphsForText(resources.bodyFont, "No recently played games yet");

    if (HasGames())
    {
        m_grid = std::make_shared<LibraryGrid>(ui, resources, *m_library, kContentX, kContentTop, kContentWidth,
                                               kContentHeight);
        m_grid->SetListView(m_settings && m_settings->libraryListView);
        m_grid->onPlay = [this](int game) { Play(game); };
        m_grid->onOptions = [this](int game)
        {
            if (!gameControlsPage || !m_library)
                return;
            const auto games = m_library->Games();
            if (game < 0 || game >= static_cast<int>(games.size()))
                return;
            // The next Library OnShow comes from Game details, not a new
            // visit from gameplay. The grid already retains ROM selection
            // and its scroll offset.
            m_returningFromGameDetails = true;
            m_grid->SetSelectedGame(game, false); // explicitly anchor the edited ROM
            // The same details page is used by both Library and Recently
            // played; Back must return to whichever page opened it.
            gameControlsPage->libraryPage = this;
            gameControlsPage->sidebarItem = sidebarItem;
            gameControlsPage->Open(games[game].rom.name, games[game].title);
            Navigate(gameControlsPage, 1);
        };
        m_menu.MenuItems.push_back(m_grid);
        // GPA's real Virtual Boy right trigger = R shoulder, left = L.
        // Keep gameplay bindings untouched; these are Library-only actions.
        m_menu.RPress = [this]() { if (!m_settings || m_settings->virtualBoyControllerMode) HandleViewShortcut(); };
        m_menu.LPress = [this]() { if (!m_settings || m_settings->virtualBoyControllerMode) ToggleSort(); };
        // Restore the upstream Y/X shortcuts immediately in vanilla mode.
        m_menu.YPress = [this]() { if (m_settings && !m_settings->virtualBoyControllerMode) HandleViewShortcut(); };
        m_menu.XPress = [this]() { if (m_settings && !m_settings->virtualBoyControllerMode) ToggleSort(); };
        ui.EnsureGlyphsForText(resources.cardFont,
                              std::string(kSortAz) + kSortRecent + "USJPOfficialUnreleasedHomebrewScore" + kFilterAll + kArLabel);
        ui.EnsureGlyphsForText(resources.cardBoldFont, std::string(kSortAz) + "USJPOfficialUnreleasedHomebrewHigh to low score");
        ui.EnsureGlyphsForText(resources.bodyFont, std::string(kNoPacks) + kLookingForPacks + "No matching games");
        for (auto font : {resources.cardFont,resources.cardBoldFont})
            ui.EnsureGlyphsForText(font, "Compact view: On/Off");
    }
    else
    {
        m_emptyList = MakeList(ui, resources);
        Platform *platform = m_platform;
        if (!platform->HasRomsFolder())
        {
            // Only reachable if "Change ROMs folder" (Settings) cleared the
            // folder this session - picking again needs an app restart.
            m_emptyList->AddHeader("No ROMs folder");
            m_pickEntry = m_emptyList->AddEntry("Pick ROMs folder", [this, platform](MenuItem *)
                                                {
                                                    platform->RequestChangeRomsFolder();
                                                    m_pickEntry->SetText("Folder cleared - restart the app!");
                                                },
                                                nullptr, nullptr, UiIconId::RomList);
        }
        else
        {
            m_emptyList->AddHeader("No games yet");
            const bool desktop = resources.buttonMappingProfile == ButtonMappingProfile::Desktop;
            m_emptyList->AddEntry(desktop ? "Put .vb ROMs in the roms folder next to VBoy Color" : "Put .vb ROMs in your ROMs folder",
                                  nullptr, nullptr, nullptr, UiIconId::VbCartridge);
            m_emptyList->AddEntry(desktop ? "...or drop one on this window" : "...then restart the app", nullptr, nullptr,
                                  nullptr, UiIconId::None)
                ->reserveIconSpace = true;
        }
        m_menu.MenuItems.push_back(m_emptyList);
    }
    m_menu.Init();
}

bool LibraryPage::HasGames() const { return m_library && m_library->AllCount() > 0; }

std::string LibraryPage::Subtitle() const
{
    if (m_recentView || !HasGames())
        return "";
    const size_t count = m_library->Games().size(), all = m_library->AllCount();
    const bool filtered = m_library->IsOnlyPacks() || !m_library->Search().empty() ||
                          ThumbnailLibrary::IsCategoryOrRegionFilter(m_library->GetSortMode());
    // VR has an extra AR chip, so keep both counts in a compact format.
    // Large desktop collections also use a shorter label to avoid overlap.
    if (ShowsArChip() || all >= 1000)
        return filtered ? std::to_string(count) + "/" + std::to_string(all) : std::to_string(all);
    return filtered ? std::to_string(count) + " of " + std::to_string(all) + " games"
                    : std::to_string(all) + (all == 1 ? " game" : " games");
}

std::vector<MenuHint> LibraryPage::Hints() const
{
    const char *back = m_emulator && m_emulator->HasGame() ? "Resume" : "Back";
    if (!m_grid)
        return {{UiIconId::ButtonA, "Select"}, {UiIconId::ButtonB, back}};
    const bool vbMode = !m_settings || m_settings->virtualBoyControllerMode;
    if (m_sortOpen)
        return {{UiIconId::ButtonA, "Select"}, {UiIconId::ButtonB, "Cancel"},
                {vbMode ? UiIconId::MapTriggerLeft : UiIconId::ButtonX, "Sort"}};
    if (m_headerCursor >= 0)
    {
        std::vector<MenuHint> hints = {{UiIconId::ButtonA, "Select"}};
        if (m_headerCursor == HeaderSearch && m_library && !m_library->Search().empty())
            hints.push_back({vbMode ? UiIconId::MapTriggerRight : UiIconId::ButtonY, "Clear search"});
        else
            hints.push_back({vbMode ? UiIconId::MapTriggerLeft : UiIconId::ButtonX, "Sort"});
        return hints;
    }
    const auto editKey = [&]() -> std::string {
        if (vbMode) return "SEL";
        using namespace ButtonMapper;
        for (const auto &b : m_settings->menuXY[2].Buttons)
        {
            if (!b.IsSet || !ValidShortcut(b.InputDevice, b.ButtonIndex)) continue;
            if (b.InputDevice == DeviceKeyboard)
                return b.ButtonIndex >= 33 && b.ButtonIndex <= 96 ? std::string(1, char(b.ButtonIndex)) : "Key";
            if (b.InputDevice != DeviceGamepad) return "VR";
            switch (b.ButtonIndex)
            {
            case EmuButton_LThumb: return "L3";
            case EmuButton_RThumb: return "R3";
            case EmuButton_LShoulder: return "LB";
            case EmuButton_RShoulder: return "RB";
            case EmuButton_L2: return "LT";
            case EmuButton_R2: return "RT";
            case EmuButton_RightStickLeft: return "RS-L";
            case EmuButton_RightStickRight: return "RS-R";
            case EmuButton_RightStickUp: return "RS-U";
            case EmuButton_RightStickDown: return "RS-D";
            default: return MapButtonStr[b.ButtonIndex];
            }
        }
        return "-";
    };
    if (m_recentView)
        return {{UiIconId::ButtonA, "Play"},
                {UiIconId::ButtonB, back},
                {vbMode ? UiIconId::MapTriggerRight : UiIconId::ButtonY, m_grid->IsListView() ? "Card view" : "List view"},
                {UiIconId::MapSelect, "Edit", editKey()}};

    if (m_grid->IsOverview())
        return {{UiIconId::ButtonA, "Play"}, {UiIconId::ButtonB, back},
                {vbMode ? UiIconId::MapTriggerLeft : UiIconId::ButtonX, "Sort"},
                {UiIconId::MapSelect, "Edit", editKey()}};
    const char *viewAction = m_grid->IsListView() ? "Card view" : "List view";
    return {{UiIconId::ButtonA, "Play"},
            {UiIconId::ButtonB, back},
            {vbMode ? UiIconId::MapTriggerRight : UiIconId::ButtonY, viewAction},
            {vbMode ? UiIconId::MapTriggerLeft : UiIconId::ButtonX, "Sort"},
            {UiIconId::MapSelect, "Edit", editKey()}};
}

void LibraryPage::InvalidateGridLabels()
{
    if (m_grid) m_grid->InvalidateLabels();
}

void LibraryPage::SetFocused(bool focused)
{
    if (!focused)
    {
        m_vbSelectPending = false;
        m_headerCursor = -1;
        DismissOverlay();
    }
    MenuPage::SetFocused(focused);
    if (focused && m_headerCursor >= 0 && m_grid) m_grid->Unselect();
}

bool LibraryPage::DismissOverlay()
{
    if (m_sortOpen)
    {
        m_sortOpen = false;
        return true;
    }
    // B on the header is deliberately inert. Down returns to the grid.
    if (m_headerCursor >= 0) return true;
    return false;
}

void LibraryPage::OnShow()
{
    m_vbSelectPending = false;
    m_headerCursor = -1;
    DismissOverlay();
    m_sortPointerConsumed = false;
    if (m_library)
        m_library->SetRecentView(m_recentView);
    if (m_grid)
    {
        // Library and Recently played share the user's card/list preference,
        // but each keeps its own selected ROM and scroll position.
        if (m_settings)
            m_grid->SetListView(m_settings->libraryListView);
        m_grid->RefreshLabels();
    } // Preserve ROM selection even if scores changed sort order.

    // On normal Library entry, highlight the currently running game. On
    // return from Game details, preserve the previous selection and scroll:
    // otherwise the running game can force a jump to the bottom of the list.
    const bool fromDetails = m_returningFromGameDetails;
    m_returningFromGameDetails = false;
    if (m_restoreSearchFocus)
    {
        m_restoreSearchFocus = false;
        FocusHeader(HeaderSearch);
    }
    if (!fromDetails && m_grid && m_emulator && m_library)
    {
        const int index = m_library->IndexOf(m_emulator->RomName());
        if (index >= 0)
            m_grid->SetSelectedGame(index, true);
    }
}

void LibraryPage::Update(uint32_t *buttonState, uint32_t *lastButtonState, float deltaSeconds)
{
    using namespace ButtonMapper;
    auto fresh = [&](int device, int button) {
        return (buttonState[device] & ButtonMapping[button]) && !(lastButtonState[device] & ButtonMapping[button]);
    };
    auto any = [&](int button) { return fresh(DeviceGamepad, button) || fresh(DeviceLeftTouch, button) || fresh(DeviceRightTouch, button); };
    const bool vb = !m_settings || m_settings->virtualBoyControllerMode;
    const bool sortPressed = vb ? fresh(DeviceGamepad, EmuButton_LShoulder) : any(EmuButton_X);
    if (m_sortPointerConsumed)
    {
        m_sortPointerConsumed = false;
        m_vbSelectPending = false;
        return;
    }
    if (!m_sortOpen && !m_recentView && m_grid && sortPressed)
    {
        m_vbSelectPending = false;
        ToggleSort();
        return; // no simultaneous grid input on the opening frame
    }
    if (m_sortOpen)
    {
        m_vbSelectPending = false;
        if (any(EmuButton_B) || sortPressed)
            DismissOverlay();
        else if (any(EmuButton_A))
            ApplySort(m_sortCursor);
        else if (any(EmuButton_Up) || any(EmuButton_LeftStickUp))
            m_sortCursor = PickerIndex((PickerRow(m_sortCursor) + kPickerRows - 1) % kPickerRows,
                                       m_library->GetSortMode() == SortMode::JP);
        else if (any(EmuButton_Down) || any(EmuButton_LeftStickDown))
            m_sortCursor = PickerIndex((PickerRow(m_sortCursor) + 1) % kPickerRows,
                                       m_library->GetSortMode() == SortMode::JP);
        else if (IsRegionChoice(m_sortCursor))
        {
            if (any(EmuButton_Left) || any(EmuButton_LeftStickLeft)) m_sortCursor = 1;
            else if (any(EmuButton_Right) || any(EmuButton_LeftStickRight)) m_sortCursor = 2;
        }
        if (m_grid) m_grid->RefreshLabels();
        return;
    }
    if (m_grid) m_grid->RefreshLabels(); // async metadata/filter sorting may have changed indices
    const bool up = any(EmuButton_Up) || any(EmuButton_LeftStickUp);
    const bool down = any(EmuButton_Down) || any(EmuButton_LeftStickDown);
    if (!m_recentView && m_grid && m_headerCursor >= 0)
    {
        // Do not send header actions into the game grid (A must never launch
        // the previously selected ROM, and Select must not open its details).
        m_vbSelectPending = false;
        m_grid->Unselect();
        m_grid->Update(buttonState, lastButtonState, deltaSeconds);
        if (!HeaderEnabled(m_headerCursor)) FocusHeader(HeaderCompact);
        if (down) LeaveHeader();
        else if (any(EmuButton_Left) || any(EmuButton_LeftStickLeft)) MoveHeader(-1);
        else if (any(EmuButton_Right) || any(EmuButton_LeftStickRight)) MoveHeader(1);
        else if (any(EmuButton_A)) ActivateHeader();
        else if (vb ? fresh(DeviceGamepad, EmuButton_RShoulder) : any(EmuButton_Y)) HandleViewShortcut();
        return;
    }
    if (!m_recentView && m_grid && m_grid->Selected && up && m_grid->AtFirstRow())
    {
        m_vbSelectPending = false;
        FocusHeader(HeaderSearch);
        return;
    }
    MenuPage::Update(buttonState, lastButtonState, deltaSeconds);
    if (m_sortOpen || !m_grid || !m_grid->Selected || !m_grid->onOptions)
    {
        m_vbSelectPending = false;
        return;
    }
    const bool vbMode = vb;
    const bool selectDown = (buttonState[DeviceGamepad] & ButtonMapping[EmuButton_Back]) != 0;
    const bool selectWasDown = (lastButtonState[DeviceGamepad] & ButtonMapping[EmuButton_Back]) != 0;
    const bool startDown = (buttonState[DeviceGamepad] & ButtonMapping[EmuButton_Enter]) != 0;
    const bool startWasDown = (lastButtonState[DeviceGamepad] & ButtonMapping[EmuButton_Enter]) != 0;
    bool vbSelect = false;
    // Start at any point cancels the pending Edit. The platforms mask
    // both current and previous chord bits, so a masked chord cannot
    // masquerade as a real Select-only release.
    if (!vbMode || startDown || startWasDown)
        m_vbSelectPending = false;
    else if (selectDown && !selectWasDown)
        m_vbSelectPending = true;
    else if (!selectDown)
    {
        vbSelect = m_vbSelectPending && selectWasDown;
        m_vbSelectPending = false;
    }
    // In standard mode L3 means the left thumbstick click, on Quest or
    // a normal XInput pad. In VB mode its real Select button is labeled SEL.
    // The existing long Quest stick-click menu shortcut stays unchanged.
    const bool questStick = (buttonState[DeviceLeftTouch] & ButtonMapping[EmuButton_LThumb]) &&
                            !(lastButtonState[DeviceLeftTouch] & ButtonMapping[EmuButton_LThumb]);
    const bool gamepadStick = !vbMode &&
                              (buttonState[DeviceGamepad] & ButtonMapping[EmuButton_LThumb]) &&
                              !(lastButtonState[DeviceGamepad] & ButtonMapping[EmuButton_LThumb]);
    const bool otherEdit = !vbMode && fresh(DeviceRightTouch, EmuButton_LThumb);
    if (vbSelect || questStick || gamepadStick || otherEdit)
        EditSelected();
}

void LibraryPage::EditSelected()
{
    if (m_grid && m_grid->onOptions && m_grid->SelectedGame() >= 0 &&
        m_grid->SelectedGame() < static_cast<int>(m_library->Games().size()))
        m_grid->onOptions(m_grid->SelectedGame());
}

void LibraryPage::PressExtra() { if (!m_sortOpen && m_headerCursor < 0) EditSelected(); }

void LibraryPage::Play(int game)
{
    if (!m_library || game < 0 || game >= static_cast<int>(m_library->Games().size()) || !m_emulator)
        return;
    const RomEntry rom = m_library->Games()[game].rom;
    if (m_emulator->LoadRom(rom.fullPath, rom.name))
    {
        if (m_settings)
            m_settings->ApplyGameColors(*m_platform, m_emulator->RomName(), m_emulator->RomCrc()); // this game's colors
        if (m_appMenu)
            m_appMenu->Hide(); // straight to the game
    }
}

bool LibraryPage::HeaderEnabled(int chip) const
{
    if (m_recentView || !m_grid || chip < 0 || chip >= HeaderCount) return false;
    if (chip == HeaderAr) return ShowsArChip();
    if (chip == HeaderView) return !m_grid->IsOverview();
    return true;
}

void LibraryPage::HeaderBounds(int chip, float &x, float &w) const
{
    const float overviewX = (ShowsArChip() ? kArX : kFilterX) - 4.0f - kOverviewW;
    switch (chip)
    {
    case HeaderSearch: x = overviewX - 4.0f - kSearchW; w = kSearchW; break;
    case HeaderCompact: x = overviewX; w = kOverviewW; break;
    case HeaderAr: x = kArX; w = kArW; break;
    case HeaderPacks: x = kFilterX; w = kFilterW; break;
    case HeaderSort: x = kSortX; w = kSortW; break;
    default: x = kChipX; w = kChipW; break;
    }
}

void LibraryPage::FocusHeader(int chip)
{
    if (!HeaderEnabled(chip)) return;
    m_headerCursor = chip;
    m_grid->Unselect();
}

void LibraryPage::LeaveHeader()
{
    m_headerCursor = -1;
    if (m_grid) m_grid->Select();
}

void LibraryPage::MoveHeader(int delta)
{
    for (int chip = m_headerCursor + delta; chip >= 0 && chip < HeaderCount; chip += delta)
        if (HeaderEnabled(chip)) { FocusHeader(chip); return; }
    if (delta < 0 && m_menu.LeftEdge)
    {
        m_headerCursor = -1;
        m_menu.LeftEdge(); // preserve the usual left-edge route to the sidebar
    }
}

void LibraryPage::ActivateHeader()
{
    switch (m_headerCursor)
    {
    case HeaderSearch: OpenSearch(); break;
    case HeaderCompact: ToggleOverview(); break;
    case HeaderAr: ToggleAr(); break;
    case HeaderPacks: ToggleFilter(); break;
    case HeaderSort: ToggleSort(); break;
    case HeaderView: ToggleView(); break;
    default: break;
    }
}

void LibraryPage::HandleViewShortcut()
{
    if (m_headerCursor == HeaderSearch && m_library && !m_library->Search().empty() && !m_sortOpen)
    {
        ApplySearch("");
        m_returningFromGameDetails = false; // not returning from a page
        return;
    }
    ToggleView();
}

void LibraryPage::DrawHeaderFocus(UiRenderer &ui, float ox, float oy, float alpha) const
{
    if (!HeaderEnabled(m_headerCursor) || m_sortOpen) return;
    float x = 0.0f, w = 0.0f;
    HeaderBounds(m_headerCursor, x, w);
    // A small amber underline leaves the chip's own on/off color intact.
    ui.DrawQuadRounded(x + 2.0f + ox, kChipY + kChipH + 0.8f + oy, w - 4.0f, 1.0f,
                       WithAlpha(kMenuSelectionColor, alpha), 0.5f);
}

void LibraryPage::ToggleView()
{
    if (m_sortOpen || !m_grid || m_grid->IsOverview())
        return;
    m_grid->SetListView(!m_grid->IsListView());
    if (m_settings)
    {
        m_settings->libraryListView = m_grid->IsListView();
        m_settings->Save(*m_platform);
    }
}

void LibraryPage::ToggleOverview()
{
    if (m_recentView || !m_grid || m_sortOpen) return;
    m_grid->SetOverview(!m_grid->IsOverview());
}

void LibraryPage::ToggleFilter()
{
    if (m_recentView || !m_grid || !m_library)
        return;
    m_library->SetOnlyPacks(!m_library->IsOnlyPacks()); // (the grid keeps its selection if it's still shown)
    m_grid->RefreshLabels();
    if (m_settings)
    {
        m_settings->libraryOnlyPacks = m_library->IsOnlyPacks();
        m_settings->Save(*m_platform);
    }
}

bool LibraryPage::ShowsArChip() const { return !m_recentView && m_grid && m_settings && m_resources && m_resources->passthroughSupported; }

void LibraryPage::ToggleAr()
{
    if (!ShowsArChip())
        return;
    m_settings->passthrough = !m_settings->passthrough;
    m_settings->Save(*m_platform);
}

void LibraryPage::ToggleSort()
{
    if (m_recentView || !m_grid || !m_library)
        return;
    if (m_sortOpen) { DismissOverlay(); return; }
    m_sortCursor = 0;
    for (int i = 0; i < kSortCount; ++i)
        if (m_library->GetSortMode() == kSortModes[i]) m_sortCursor = i;
    m_sortOpen = true;
}

void LibraryPage::ApplySort(int index)
{
    m_sortOpen = false;
    if (index == kSortCount) { ToggleOverview(); return; }
    if (!m_library || !m_grid || index < 0 || index >= kSortCount ||
        m_library->GetSortMode() == kSortModes[index])
        return;
    const bool filterChanged = ThumbnailLibrary::IsCategoryOrRegionFilter(m_library->GetSortMode()) ||
                               ThumbnailLibrary::IsCategoryOrRegionFilter(kSortModes[index]);
    m_library->SetSortMode(kSortModes[index]);
    // A different subset starts at its first game. Ordinary A-Z/score
    // changes retain the current screen position as before.
    m_grid->RefreshLabels(true);
    if (filterChanged) m_grid->SetSelectedGame(0, true, false);
    if (m_settings)
    {
        m_settings->librarySortMode = static_cast<int32_t>(m_library->GetSortMode());
        m_settings->librarySortRecent = false;
        m_settings->Save(*m_platform);
    }
}

void LibraryPage::OpenSearch()
{
    if (m_recentView || !m_library || !searchInputPage) return;
    m_restoreSearchFocus = m_headerCursor == HeaderSearch;
    searchInputPage->back=this;
    searchInputPage->sidebarItem=sidebarItem;
    m_returningFromGameDetails=true; // preserve current selection if the keyboard is canceled
    searchInputPage->Open("Search games",m_library->Search(),false,[this](const std::string &query){ ApplySearch(query); });
    Navigate(searchInputPage,1);
}

void LibraryPage::ApplySearch(const std::string &query)
{
    if (m_recentView || !m_library || !m_grid) return;
    m_library->SetSearch(query);
    m_grid->RefreshLabels(true);
    m_grid->SetSelectedGame(0,true,false);
    // On returning from the keyboard, don't jump to the running game.
    m_returningFromGameDetails=true;
}

void LibraryPage::DrawSortMenu(UiRenderer &ui, float ox, float oy, float alpha)
{
    if (!m_sortOpen || !m_resources || !m_library) return;
    const float x = kPopupX + ox, y = kPopupY + oy;
    ui.DrawQuadRounded(x - 1.0f, y - 1.0f, kPopupW + 2.0f, kPopupBottom - kPopupY + 2.0f,
                       WithAlpha(kMenuLineColor, alpha), 6.0f);
    ui.DrawQuadRounded(x, y, kPopupW, kPopupBottom - kPopupY,
                       WithAlpha(kMenuSidebarColor, alpha), 5.0f);
    for (int i = 0; i < kPickerCount; ++i)
    {
        const float ry = y + 4.0f + PickerRow(i) * kPopupRow;
        const bool split = IsRegionChoice(i);
        const float cellX = x + (i == 2 ? kPopupW / 2.0f : 0.0f);
        const float cellW = split ? kPopupW / 2.0f : kPopupW;
        const bool selected = i == m_sortCursor;
        if (selected)
            ui.DrawQuadRounded(cellX + 3.0f, ry, cellW - 6.0f, kPopupRow,
                               WithAlpha(kMenuSelectionFillColor, alpha), 3.0f);
        const auto font = selected ? m_resources->cardBoldFont : m_resources->cardFont;
        const auto ink = WithAlpha(selected ? kMenuSelectionColor : kMenuTextColor, alpha);
        const float center = ry + kPopupRow / 2.0f;
        const char *label = i < kSortCount ? kSortNames[i] :
                            m_grid->IsOverview() ? "Compact view: Off" : "Compact view: On";
        const float labelX = split ? cellX + (cellW - ui.GetTextWidth(font, label)) / 2.0f : cellX + 8.0f;
        ui.DrawText(font, label, labelX,
                    center - ui.GetFontPHeight(font) / 2.0f - ui.GetFontPStart(font), 1.0f, ink);
        if (i<kSortCount && kSortModes[i] == m_library->GetSortMode())
            ui.DrawQuadRounded(cellX + cellW - 10.0f, center - 2.0f, 4.0f, 4.0f,
                               WithAlpha(kMenuSelectionColor, alpha), 2.0f);
    }
    ui.DrawQuad(x + kPopupW / 2.0f - 0.35f, y + 4.0f + kRegionRow * kPopupRow + 2.0f,
                0.7f, kPopupRow - 4.0f, WithAlpha(kMenuLineColor, alpha));
}

void LibraryPage::Draw(UiRenderer &ui, int transitionDirX, int transitionDirY, float moveProgress, float moveDist,
                       float fadeProgress)
{
    MenuPage::Draw(ui, transitionDirX, transitionDirY, moveProgress, moveDist, fadeProgress);
    if (!m_grid || !m_resources)
        return;
    const float ox = transitionDirX * moveProgress * moveDist, oy = transitionDirY * moveProgress * moveDist;
    const float a = fadeProgress;
    if (!m_recentView)
    {
    // Up from the first grid row reaches these chips on a controller.
    {
        const float overviewX = (ShowsArChip() ? kArX : kFilterX) - 4.0f - kOverviewW + ox;
        const float x = overviewX - 4.0f - kSearchW, y = kChipY + oy;
        const bool active=m_library && !m_library->Search().empty();
        ui.DrawQuadRounded(x,y,kSearchW,kChipH,WithAlpha(kMenuCardColor,a),kChipH/2);
        constexpr float iconSize = 10.0f;
        if (m_resources->icons)
            m_resources->icons->Draw(ui, kIconSearch, x+(kSearchW-iconSize)/2.0f,
                y+(kChipH-iconSize)/2.0f, iconSize, a, active?kMenuSelectionColor:kMenuDimTextColor);
        // Compact view: a single rounded rectangular chip, with nine
        // equal physical-pixel squares centered as one group.
        const bool overview = m_grid->IsOverview();
        const XrColor4f chip = overview ? XrColor4f{0.30f, 0.25f, 0.16f, 1.0f} : kMenuCardColor;
        ui.DrawQuadRounded(overviewX, y, kOverviewW, kChipH, WithAlpha(chip,a), 3.0f);
        const auto ink = WithAlpha(overview ? kMenuSelectionColor : kMenuDimTextColor, a);
        const float s = ui.GetPixelScale();
        const float square = std::max(1.0f, std::round(2.2f * s));
        const float step = std::max(square + 1.0f, std::round(3.3f * s));
        const float extent = square + 2.0f * step;
        const float left = std::round((overviewX + kOverviewW / 2.0f) * s - extent / 2.0f);
        const float top = std::round((y + kChipH / 2.0f) * s - extent / 2.0f);
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 3; ++col)
                ui.DrawQuad((left + col * step) / s, (top + row * step) / s, square / s, square / s, ink);
    }
    // AR: the room around the screen (passthrough) - a headset icon whose
    // lenses light up, and "AR".
    if (ShowsArChip())
    {
        const bool on = m_settings->passthrough;
        const float x = kArX + ox, y = kChipY + oy;
        ui.DrawQuadRounded(x, y, kArW, kChipH, WithAlpha(kMenuCardColor, a), kChipH / 2.0f);
        if (on)
            ui.DrawQuadRounded(x + 1.0f, y + 1.0f, kArW - 2.0f, kChipH - 2.0f, WithAlpha({1.0f, 0.79f, 0.34f, 0.2f}, a),
                               (kChipH - 2.0f) / 2.0f);
        const XrColor4f ink = WithAlpha(on ? kMenuSelectionColor : kMenuDimTextColor, a);
        constexpr float kBodyW = 11.0f, kBodyH = 6.4f;
        const float bx = x + 5.0f, by = y + (kChipH - kBodyH) / 2.0f;
        ui.DrawQuadRounded(bx - 1.6f, by + 2.0f, kBodyW + 3.2f, 1.3f, ink, 0.65f); // (the strap)
        ui.DrawQuadRounded(bx, by, kBodyW, kBodyH, ink, 2.4f);
        // Lenses: the room's colors when it shows, dark when it doesn't.
        const XrColor4f lensOn[2] = {{0.42f, 0.86f, 0.95f, 1.0f}, {0.55f, 0.95f, 0.7f, 1.0f}};
        for (int i = 0; i < 2; ++i)
            ui.DrawQuadRounded(bx + 1.1f + i * 4.8f, by + 1.1f, 4.0f, 3.5f, WithAlpha(on ? lensOn[i] : kMenuCardColor, a), 1.5f);
        ui.DrawQuadRounded(bx + kBodyW / 2.0f - 1.2f, by + kBodyH - 1.8f, 2.4f, 2.2f, WithAlpha(kMenuCardColor, a), 1.1f); // (the nose)
        const UiFontHandle font = m_resources->cardFont;
        ui.DrawText(font, kArLabel, bx + kBodyW + 3.0f,
                    y + kChipH / 2.0f - ui.GetFontPHeight(font) / 2.0f - ui.GetFontPStart(font), 1.0f, ink);
    }
    // Filter: all games, or only those with a color pack (the cards' badge).
    {
        const bool packs = m_library && m_library->IsOnlyPacks();
        constexpr float kHalf = kFilterW / 2.0f;
        ui.DrawQuadRounded(kFilterX + ox, kChipY + oy, kFilterW, kChipH, WithAlpha(kMenuCardColor, a), kChipH / 2.0f);
        ui.DrawQuadRounded(kFilterX + (packs ? kHalf : 0.0f) + 1.0f + ox, kChipY + 1.0f + oy, kHalf - 2.0f, kChipH - 2.0f,
                           WithAlpha({1.0f, 0.79f, 0.34f, 0.2f}, a), (kChipH - 2.0f) / 2.0f);
        const UiFontHandle font = m_resources->cardFont;
        const float tw = ui.GetTextWidth(font, kFilterAll);
        ui.DrawText(font, kFilterAll, kFilterX + (kHalf - tw) / 2.0f + ox,
                    kChipY + kChipH / 2.0f - ui.GetFontPHeight(font) / 2.0f - ui.GetFontPStart(font) + oy, 1.0f,
                    WithAlpha(packs ? kMenuDimTextColor : kMenuSelectionColor, a));
        // Share the pixel-aligned indicator with the cards.
        DrawColorPackDots(ui, kFilterX + kHalf + ox, kChipY + oy, kHalf, kChipH,
                          3.4f, 4.6f, a * (packs ? 1.0f : 0.55f));
    }
    // Filtered down to nothing.
    if (m_library && m_library->Games().empty() &&
        (m_library->IsOnlyPacks() || !m_library->Search().empty() ||
         ThumbnailLibrary::IsCategoryOrRegionFilter(m_library->GetSortMode())))
    {
        const bool tagOrSearch = !m_library->Search().empty() ||
                                 ThumbnailLibrary::IsCategoryOrRegionFilter(m_library->GetSortMode());
        const char *text = tagOrSearch ? "No matching games" : m_library->CheckingPacks() ? kLookingForPacks : kNoPacks;
        const UiFontHandle font = m_resources->bodyFont;
        const float tw = ui.GetTextWidth(font, text);
        ui.DrawText(font, text, kContentX + (kContentWidth - tw) / 2.0f + ox,
                    kContentTop + kContentHeight / 2.0f - ui.GetFontPHeight(font) / 2.0f - ui.GetFontPStart(font) + oy, 1.0f,
                    WithAlpha(kMenuDimTextColor, a));
    }
    // Sort: A-Z or Recent.
    {
        const char *label = m_library ? ThumbnailLibrary::SortLabel(m_library->GetSortMode()) : kSortAz;
        const UiFontHandle font = m_resources->cardFont;
        ui.DrawQuadRounded(kSortX + ox, kChipY + oy, kSortW, kChipH, WithAlpha(kMenuCardColor, a), kChipH / 2.0f);
        const float tw = ui.GetTextWidth(font, label);
        ui.DrawText(font, label, kSortX + (kSortW - tw) / 2.0f + ox,
                    kChipY + kChipH / 2.0f - ui.GetFontPHeight(font) / 2.0f - ui.GetFontPStart(font) + oy, 1.0f,
                    WithAlpha(kMenuTextColor, a));
    }
    } // Library-only AR/filter/sort chips
    if (m_recentView && m_library && m_library->Games().empty())
    {
        const char *message = "No recently played games yet";
        const UiFontHandle font = m_resources->bodyFont;
        ui.DrawText(font, message, kContentX,
                    kContentTop + kContentHeight / 2.0f - ui.GetFontPHeight(font) / 2.0f - ui.GetFontPStart(font),
                    1.0f, WithAlpha(kMenuDimTextColor, a));
    }
    const float viewAlpha = m_grid->IsOverview() ? a * 0.35f : a;
    ui.DrawQuadRounded(kChipX + ox, kChipY + oy, kChipW, kChipH, WithAlpha(kMenuCardColor, viewAlpha), kChipH / 2.0f);
    const bool list = m_grid->IsListView();
    constexpr float kHalf = kChipW / 2.0f, kIcon = 8.0f;
    const float activeX = kChipX + (list ? 0.0f : kHalf) + 1.0f;
    ui.DrawQuadRounded(activeX + ox, kChipY + 1.0f + oy, kHalf - 2.0f, kChipH - 2.0f,
                       WithAlpha({1.0f, 0.79f, 0.34f, 0.2f}, viewAlpha), (kChipH - 2.0f) / 2.0f);
    if (m_resources->icons)
    {
        m_resources->icons->Draw(ui, UiIconId::RomList, kChipX + (kHalf - kIcon) / 2.0f + ox, kChipY + (kChipH - kIcon) / 2.0f + oy,
                                 kIcon, viewAlpha, list ? kMenuSelectionColor : kMenuDimTextColor);
        m_resources->icons->Draw(ui, UiIconId::Palette, kChipX + kHalf + (kHalf - kIcon) / 2.0f + ox,
                                 kChipY + (kChipH - kIcon) / 2.0f + oy, kIcon, viewAlpha, list ? kMenuDimTextColor : kMenuSelectionColor);
    }
    DrawHeaderFocus(ui, ox, oy, a);
    DrawSortMenu(ui, ox, oy, a);
}

void LibraryPage::HandlePointer(const MenuPointer &pointer)
{
    if (m_sortOpen)
    {
        const int row = static_cast<int>((pointer.y - kPopupY - 4.0f) / kPopupRow);
        const bool inside = pointer.x >= kPopupX && pointer.x <= kPopupX + kPopupW &&
                            pointer.y >= kPopupY + 4.0f && pointer.y < kPopupY + 4.0f + kPopupRow * kPickerRows;
        if (inside && row >= 0 && row < kPickerRows)
        {
            const int index = PickerIndex(row, pointer.x >= kPopupX + kPopupW / 2.0f);
            if (pointer.moved || pointer.clicked) m_sortCursor = index;
            if (pointer.clicked) { m_sortPointerConsumed = true; ApplySort(index); }
        }
        else if (pointer.clicked) { m_sortPointerConsumed = true; DismissOverlay(); }
        return;
    }
    // Actual pointer activity takes over from controller header focus.
    // A stationary laser must not cancel it.
    if (m_headerCursor >= 0 && (pointer.clicked ||
        ((pointer.moved || pointer.dragging || pointer.longPressed || pointer.scroll != 0.0f) &&
         pointer.y >= kContentTop && pointer.y <= kContentBottom)))
        LeaveHeader();
    const float overviewX = (ShowsArChip() ? kArX : kFilterX) - 4.0f - kOverviewW;
    const float searchX = overviewX - 4.0f - kSearchW;
    if (!m_recentView && m_grid && pointer.clicked && pointer.x >= overviewX && pointer.x <= overviewX+kOverviewW &&
        pointer.y >= kChipY && pointer.y <= kChipY+kChipH)
    {
        m_sortPointerConsumed = true;
        ToggleOverview();
        return;
    }
    if (!m_recentView && m_grid && pointer.clicked && pointer.x>=searchX && pointer.x<=searchX+kSearchW &&
        pointer.y>=kChipY && pointer.y<=kChipY+kChipH)
    {
        m_sortPointerConsumed=true;
        OpenSearch();
        return;
    }
    if (!m_recentView && ShowsArChip() && pointer.clicked && pointer.x >= kArX && pointer.x <= kArX + kArW && pointer.y >= kChipY &&
        pointer.y <= kChipY + kChipH)
    {
        m_sortPointerConsumed = true;
        ToggleAr();
        return;
    }
    if (!m_recentView && m_grid && pointer.clicked && pointer.x >= kFilterX && pointer.x <= kFilterX + kFilterW && pointer.y >= kChipY &&
        pointer.y <= kChipY + kChipH)
    {
        m_sortPointerConsumed = true;
        const bool wantPacks = pointer.x >= kFilterX + kFilterW / 2.0f;
        if (m_library && wantPacks != m_library->IsOnlyPacks())
            ToggleFilter();
        return;
    }
    if (!m_recentView && m_grid && pointer.clicked && pointer.x >= kSortX && pointer.x <= kSortX + kSortW && pointer.y >= kChipY &&
        pointer.y <= kChipY + kChipH)
    {
        m_sortPointerConsumed = true;
        ToggleSort();
        return;
    }
    if (m_grid && pointer.clicked && pointer.x >= kChipX && pointer.x <= kChipX + kChipW && pointer.y >= kChipY &&
        pointer.y <= kChipY + kChipH)
    {
        m_sortPointerConsumed = true;
        if (m_grid->IsOverview()) return;
        const bool wantList = pointer.x < kChipX + kChipW / 2.0f;
        if (wantList != m_grid->IsListView())
            ToggleView();
        return;
    }
    if (m_grid) m_grid->RefreshLabels(); // before hit-testing possibly reordered games
    MenuPage::HandlePointer(pointer);
}
