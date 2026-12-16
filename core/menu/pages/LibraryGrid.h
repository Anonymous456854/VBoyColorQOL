#pragma once

#include "menu/MenuWidgets.h"
#include "menu/UiMenuResources.h"

#include <functional>
#include <string>
#include <vector>

class ThumbnailLibrary;

// Shared, pixel-aligned RGB indicator for the filter and game badges.
void DrawColorPackDots(UiRenderer &ui, float x, float y, float w, float h,
                       float diameter, float pitch, float alpha);

// The library's games as cards - each game's thumbnail (see
// ThumbnailLibrary) with its name and region under it, four to a row - or
// as a list (listView): a small thumbnail beside each name. Moves with the
// D-pad/sticks (Left at the first column: on to the sidebar), A plays, and
// the pointer (mouse / Quest laser) hovers, clicks and scrolls.
class LibraryGrid : public MenuItem
{
public:
    LibraryGrid(UiRenderer &ui, const UiMenuResources &resources, ThumbnailLibrary &library, float x, float y,
                float width, float height);

    std::function<void(int game)> onPlay;
    // A card held (a finger or laser held still on it): the game's options.
    std::function<void(int game)> onOptions;

    int SelectedGame() const { return m_selected; }
    bool AtFirstRow() const { return Count() == 0 || m_selected < Columns(); }
    void SetSelectedGame(int index, bool instant, bool followRom = true);
    bool IsListView() const { return m_listView && !m_overview; }
    bool IsOverview() const { return m_overview; }
    void SetListView(bool listView);
    void SetOverview(bool overview);
    // Re-measures the names (call outside a frame - it may bake glyphs)
    // when the games changed - and keeps the selection on the same game
    // (they may have moved: sorted, filtered).
    void RefreshLabels(bool keepPosition = false);
    void InvalidateLabels() { m_labelsFor = -1; }

    int PressedUp() override;
    int PressedDown() override;
    int PressedLeft() override;
    int PressedRight() override;
    int PressedEnter() override;
    void ResetSelection() override {}
    void Update(uint32_t *buttonState, uint32_t *lastButtonState, float deltaSeconds) override;
    void Draw(UiRenderer &ui, float offsetX, float offsetY, float alpha) override;
    bool HandlePointer(const MenuPointer &pointer) override;

private:
    int Columns() const { return m_overview ? 6 : IsListView() ? 1 : 4; }
    float CardGap() const { return m_overview ? 3.0f : 7.0f; }
    float RowGap() const { return m_overview ? 1.0f : IsListView() ? 3.0f : CardGap(); }
    float SnapOverviewScroll(float scroll) const;
    float RowHeight() const;
    float CardWidth() const;
    float ThumbHeight() const;
    float ContentHeight() const;
    int Count() const;
    void Move(int delta);
    void ScrollToSelected(bool instant);
    int HitTest(float x, float y) const;
    std::string Fit(UiFontHandle font, const std::string &text, float width) const;
    void RememberSelected();

    UiRenderer *m_ui;
    const UiMenuResources *m_resources;
    ThumbnailLibrary *m_library;
    float m_x, m_y, m_width, m_height;
    bool m_listView = false; // user's underlying view preference
    bool m_overview = false;
    bool m_overviewDrag = false;
    int m_selected = 0;
    std::string m_selectedName; // (the selected game's ROM name)
    // At startup, sorting incomplete metadata must not follow the initial
    // alphabetical placeholder. Only an intentional selection anchors a ROM.
    bool m_followSelectedRom = false;
    float m_scroll = 0, m_scrollTarget = 0;
    float m_pulse = 0; // (placeholder cards breathe while thumbnails are made)

    // Names fitted to the cards: regular, bold (selected), region.
    std::vector<std::string> m_titles, m_titlesBold, m_details;
    // Centered title offsets cached with fitted labels, not measured every frame.
    std::vector<float> m_titleOffsets, m_titleBoldOffsets;
    int m_labelsFor = -1; // (ThumbnailLibrary::Version they were made for)
    bool m_labelsList = false;
    bool m_labelsOverview = false;
};
