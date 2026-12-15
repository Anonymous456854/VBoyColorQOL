#include "menu/pages/GameControlsPage.h"
#include "input/TouchControls.h"
#include "io/GameControls.h"
#include "io/Platform.h"
#include "io/Settings.h"
#include "menu/ThumbnailLibrary.h"
#include "menu/pages/AppMenuLayout.h"

#include <algorithm>
#include <charconv>
#include <system_error>
#include "menu/pages/EmulatorButtonMapPage.h"
#include "menu/pages/TextInputPage.h"

void GameControlsPage::Init(UiRenderer &ui, const UiMenuResources &resources)
{
    m_res = &resources;
    m_platform = resources.platform;
    m_list = MakeList(ui, resources);
    m_menu.MenuItems.push_back(m_list);
    m_menu.Init();
    m_menu.BackPress = [this]() { if (libraryPage) Navigate(libraryPage, -1); };
}

std::string GameControlsPage::Subtitle() const
{
    if (m_res && m_res->thumbnails && m_res->thumbnails->MetadataSaveFailed())
        return "Save failed - edit again to retry";
    return m_title;
}

void GameControlsPage::Open(const std::string &game, const std::string &title)
{
    m_game = game;
    m_title = title;
    m_rebuild = true;
    m_invalidScore = false;
    m_focusScoreOnReturn = false;
    m_invalidName = false;
    m_focusNameOnReturn = false;
}

void GameControlsPage::Update(uint32_t *buttonState, uint32_t *lastButtonState, float deltaSeconds)
{
    if (m_rebuild)
        Rebuild();
    MenuPage::Update(buttonState, lastButtonState, deltaSeconds);
}

void GameControlsPage::Rebuild()
{
    m_rebuild = false;
    if (!m_list || !m_platform)
        return;
    ButtonMapper::MappedButtons own[16];
    const bool vbMode = m_res->buttonMappingProfile == ButtonMappingProfile::Phone ||
                        !m_res->settings || m_res->settings->virtualBoyControllerMode;
    const bool ownButtons = GameControls::Load(*m_platform, m_game, own, vbMode);
    m_list->Clear();

    m_tag = 0;
    m_region = 0;
    m_score = -1;
    m_favorite = false;
    m_customName.clear();
    if (m_res->thumbnails)
    {
        m_res->thumbnails->EnsureMetadataIdentity(m_game);
        // A name edit can remove this ROM from the active search results.
        // Read its annotations by ROM identity, not the visible subset.
        if (const auto *game = m_res->thumbnails->GetGame(m_game))
        {
            m_title = game->title;
            m_customName = game->displayName;
            m_tag = static_cast<int>(game->tag);
            m_region = static_cast<int>(game->region);
            m_score = game->score;
            m_favorite = game->favorite;
        }
    }

    m_list->AddHeader("Library details");
    m_nameEntry = m_list->AddEntry("Display name", [this](MenuItem *) { OpenNameEditor(); },
                                  nullptr, nullptr, UiIconId::None);
    m_nameEntry->reserveIconSpace = true;
    m_nameEntry->opensPage = true;
    m_nameEntry->rowHeight = 16.0f;
    m_tagEntry = m_list->AddEntry("Category", [this](MenuItem *) { ChangeTag(1); },
                                  [this](MenuItem *) { ChangeTag(-1); },
                                  [this](MenuItem *) { ChangeTag(1); }, UiIconId::RomList);
    m_tagEntry->rowHeight = 16.0f;
    m_regionEntry = m_list->AddEntry("Region", [this](MenuItem *) { ChangeRegion(1); },
                                     [this](MenuItem *) { ChangeRegion(-1); },
                                     [this](MenuItem *) { ChangeRegion(1); }, UiIconId::None);
    m_regionEntry->reserveIconSpace = true;
    m_regionEntry->rowHeight = 16.0f;
    m_scoreEntry = m_list->AddEntry("Score", [this](MenuItem *) { OpenScoreEditor(); },
                                    nullptr, nullptr, UiIconId::Trophy);
    m_scoreEntry->opensPage = true;
    m_scoreEntry->rowHeight = 16.0f;
    m_list->AddEntry("Clear score", [this](MenuItem *) { ClearScore(); },
                     nullptr, nullptr, UiIconId::Reset)->rowHeight = 16.0f;
    m_favoriteEntry = m_list->AddEntry("Favorite Game", [this](MenuItem *) { ToggleFavorite(); },
                                      [this](MenuItem *) { ToggleFavorite(); },
                                      [this](MenuItem *) { ToggleFavorite(); }, UiIconId::None);
    m_favoriteEntry->rowHeight = 16.0f;
    // A colored marker alongside the adjustable value, clear of its chevrons.
    m_regionEntry->accessoryDraw = [this](UiRenderer &ui, float x, float y, float w, float h, float alpha)
    {
        if (m_region == 0) return;
        XrColor4f color = m_region == 1 ? kRegionUSColor : kRegionJPColor;
        color.a *= alpha;
        ui.DrawQuadRounded(x + w - 62.0f, y + (h - 7.0f) / 2.0f, 7.0f, 7.0f, color, 2.0f);
    };
    UpdateDetailsLabels();
    m_list->AddSpacer(kGroupGap);
    m_list->AddHeader("Gamepad controls");

    m_list->AddEntry("Button mapping", [this](MenuItem *)
                     {
                         if (!buttonMapPage)
                             return;
                         buttonMapPage->OpenFor(m_game, m_title, this);
                         buttonMapPage->sidebarItem = sidebarItem; // (still the library's)
                         Navigate(buttonMapPage, 1);
                     }, nullptr, nullptr, UiIconId::Mapping)
        ->SetValue(ownButtons ? "Its own" : "General");
    if (ownButtons)
        m_list->AddEntry("Use the general mapping", [this, vbMode](MenuItem *)
                         {
                             GameControls::Forget(*m_platform, m_game, vbMode);
                             if (m_res->gameControls)
                                 m_res->gameControls->Reload(*m_platform);
                             m_rebuild = true;
                         }, nullptr, nullptr, UiIconId::ResetView);

    // The phone: where its on-screen controls are.
    if (m_res->editTouchControls)
    {
        const bool ownTouch = TouchControls::HasGameLayout(*m_platform, m_game);
        m_list->AddSpacer(kGroupGap);
        m_list->AddEntry("Touch controls", [this](MenuItem *) { m_res->editTouchControls(m_game); }, nullptr, nullptr,
                         UiIconId::Move)
            ->SetValue(ownTouch ? "Its own - Edit" : "General - Edit");
        if (ownTouch && m_res->forgetTouchControls)
            m_list->AddEntry("Use the general touch controls", [this](MenuItem *)
                             {
                                 m_res->forgetTouchControls(m_game);
                                 m_rebuild = true;
                             }, nullptr, nullptr, UiIconId::ResetView);
    }
    m_list->ResetSelection();
    if (m_focusScoreOnReturn && m_scoreEntry)
    {
        m_scoreEntry->Select(); // keep the focus on Score after entering it
        m_focusScoreOnReturn = false;
    }
    if (m_focusNameOnReturn && m_nameEntry)
    {
        m_nameEntry->Select();
        m_focusNameOnReturn = false;
    }
}

void GameControlsPage::UpdateDetailsLabels()
{
    if (m_nameEntry)
        m_nameEntry->SetValue(m_invalidName ? "Name not changed" : m_customName.empty() ? "Default" : "Custom");
    if (m_tagEntry)
        m_tagEntry->SetValue(ThumbnailLibrary::TagLabel(static_cast<ThumbnailLibrary::Tag>(m_tag)));
    if (m_regionEntry)
        m_regionEntry->SetValue(ThumbnailLibrary::RegionLabel(static_cast<ThumbnailLibrary::Region>(m_region)));
    if (m_scoreEntry)
        m_scoreEntry->SetValue(m_invalidScore ? "Invalid: enter 0-100" :
                               m_score < 0 ? "Unrated" : std::to_string(m_score) + " / 100");
    if (m_favoriteEntry)
        m_favoriteEntry->SetValue(m_favorite ? "On" : "Off");
}

void GameControlsPage::SaveDetails(bool categoryChanged)
{
    if (m_res && m_res->thumbnails && !m_game.empty())
        m_res->thumbnails->SetMetadata(m_game, static_cast<ThumbnailLibrary::Tag>(m_tag),
                                       static_cast<ThumbnailLibrary::Region>(m_region), m_score, m_favorite, categoryChanged);
    UpdateDetailsLabels();
}

void GameControlsPage::ChangeTag(int delta)
{
    m_tag = (m_tag + delta + 4) % 4;
    SaveDetails(true);
}

void GameControlsPage::ChangeRegion(int delta)
{
    m_region = (m_region + delta + 3) % 3;
    SaveDetails(); // editing region never freezes an automatic category
}

void GameControlsPage::ToggleFavorite()
{
    m_favorite = !m_favorite;
    SaveDetails();
}

void GameControlsPage::OpenNameEditor()
{
    if (!scoreInputPage) return;
    scoreInputPage->back = this;
    scoreInputPage->sidebarItem = sidebarItem;
    // The default title is prefilled for convenient editing; an empty
    // submission resets it. Avoid opening an over-limit filename.
    const std::string initial = m_title.size() <= 128 ? m_title : "";
    scoreInputPage->Open("Display name (blank = default)", initial, false,
                         [this](const std::string &text) { AcceptNameText(text); });
    m_focusNameOnReturn = true;
    Navigate(scoreInputPage, 1);
}

void GameControlsPage::AcceptNameText(const std::string &text)
{
    m_invalidName = !m_res || !m_res->thumbnails || !m_res->thumbnails->SetDisplayName(m_game, text);
    // OnShow rebuilds from all games and refreshes the subtitle/focus.
}

void GameControlsPage::OpenScoreEditor()
{
    if (!scoreInputPage)
        return;
    // Reuse the existing VR-friendly on-screen keyboard and PC typing.
    // Text is not saved until Done is pressed. B cancels the edit.
    scoreInputPage->back = this;
    scoreInputPage->sidebarItem = sidebarItem;
    scoreInputPage->Open("Game score (0-100)", m_score < 0 ? "" : std::to_string(m_score),
                         false, [this](const std::string &text) { AcceptScoreText(text); });
    m_focusScoreOnReturn = true;
    Navigate(scoreInputPage, 1);
}

void GameControlsPage::AcceptScoreText(const std::string &text)
{
    // Blank means unrated. Invalid input never silently changes the score
    // or overwrites portable BoxArt/metadata.tsv.
    const size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
    {
        m_score = -1;
        m_invalidScore = false;
        SaveDetails();
        return;
    }
    const size_t last = text.find_last_not_of(" \t\r\n") + 1;
    int value = -1;
    const char *begin = text.data() + first, *end = text.data() + last;
    const auto parsed = std::from_chars(begin, end, value);
    if (parsed.ec != std::errc() || parsed.ptr != end || value < 0 || value > 100)
    {
        m_invalidScore = true;
        return;
    }
    m_invalidScore = false;
    m_score = value;
    SaveDetails();
}

void GameControlsPage::ClearScore()
{
    m_score = -1;
    m_invalidScore = false;
    SaveDetails();
}
