#include "menu/pages/LibraryGrid.h"

#include "menu/ThumbnailLibrary.h"
#include "menu/pages/AppMenuLayout.h"

#include <algorithm>
#include <cmath>

void DrawColorPackDots(UiRenderer &ui, float x, float y, float w, float h,
                       float diameter, float pitch, float alpha)
{
    // Snap the group once so all three dots have equal pixel diameters,
    // spacing, and vertical centers at every menu scale.
    const float s = ui.GetPixelScale();
    const float dot = std::max(1.0f, std::round(diameter * s));
    const float step = std::max(dot + 1.0f, std::round(pitch * s));
    const float left = std::round((x + w * 0.5f) * s - (dot + step * 2.0f) * 0.5f);
    const float top = std::round((y + h * 0.5f) * s - dot * 0.5f);
    const XrColor4f colors[3] = {{0.95f, 0.3f, 0.3f, alpha},
                                {0.35f, 0.8f, 0.45f, alpha},
                                {0.35f, 0.55f, 1.0f, alpha}};
    for (int i = 0; i < 3; ++i)
        ui.DrawQuadRounded((left + i * step) / s, top / s, dot / s, dot / s,
                           colors[i], dot / (2.0f * s));
}

namespace
{
    // Draw titles at the font's native scale: fractional scaling plus
    // pixel snapping can make neighboring thin glyphs (e.g. ll) uneven.
    constexpr float kCardTitleScale = 1.0f;
    constexpr float kThumbRadius = 5.0f;    // a thumbnail's corners
    constexpr float kLabelHeight = 34.0f;   // preserve the existing row pitch and navigation
    // Six complete rows fit in the 189-unit content viewport. Keep square
    // artwork and readable text, using the full row width for metadata.
    constexpr float kListRowHeight = 28.0f;
    constexpr float kListThumbWidth = 24.0f;
    constexpr float kListTextOffset = 34.0f;
    constexpr float kListMetaWidth = 112.0f;
    constexpr const char *kEllipsis = "\xE2\x80\xA6";

    XrColor4f WithAlpha(XrColor4f c, float alpha)
    {
        c.a *= alpha;
        return c;
    }

    float TextY(UiRenderer &ui, UiFontHandle font, float centerY, float scale = 1.0f)
    {
        return centerY - (ui.GetFontPHeight(font) / 2.0f + ui.GetFontPStart(font)) * scale;
    }

    // Restore the original List view size; square art uses a middle ground.
    constexpr float kPackW = 18.5f, kPackH = 8.0f, kPackCardScale = 0.75f;
    void DrawPackBadge(UiRenderer &ui, float right, float top, float scale, float alpha)
    {
        const float w = kPackW * scale, h = kPackH * scale;
        const float x = right - w;
        ui.DrawQuadRounded(x, top, w, h, WithAlpha({0.07f, 0.075f, 0.105f, 0.85f}, alpha), h / 2.0f);
        DrawColorPackDots(ui, x, top, w, h, 3.8f * scale, 5.2f * scale, alpha);
    }

    // Linear red (0) -> yellow (50) -> green (100) ratings.
    XrColor4f ScoreColor(int score)
    {
        if (score <= 50)
        {
            const float t = std::clamp(score / 50.0f, 0.0f, 1.0f);
            return {0.94f, 0.26f + 0.58f * t, 0.21f, 1.0f};
        }
        const float t = std::clamp((score - 50) / 50.0f, 0.0f, 1.0f);
        return {0.94f - 0.60f * t, 0.84f, 0.21f + 0.14f * t, 1.0f};
    }

    // Smooth star in the normal amber UI style, at the existing size.
    void DrawFavoriteStar(UiRenderer &ui, const UiMenuResources &r, float x, float y, float size, float alpha)
    {
        if (r.icons)
            r.icons->Draw(ui, kIconFavoriteStar, x, y, size, alpha, kMenuSelectionColor);
    }

    // Fit the entire row before drawing; preserve List view sizing.
    float DrawMetadata(UiRenderer &ui, const UiMenuResources &r, const ThumbnailLibrary::Game &game,
                       float x, float y, float maxWidth, float alpha, bool compact, bool overview = false)
    {
        const float badgeH = overview ? 6.0f : compact ? 8.0f : 8.5f;
        const bool hasRegion = game.region != ThumbnailLibrary::Region::None;
        const float pad = overview ? 0.8f : compact ? (hasRegion ? 1.2f : 2.0f) : 3.0f;
        const float gap = overview ? 0.8f : compact ? (hasRegion ? 1.0f : 1.5f) : 2.5f;
        const float starSize = overview ? 5.0f : compact ? (hasRegion ? 5.8f : 6.5f) : 7.0f;
        const UiFontHandle font = r.captionFont;
        const bool hasScore = game.score >= 0, hasTag = game.tag != ThumbnailLibrary::Tag::None;
        const std::string rating = hasScore ? std::to_string(game.score) : std::string();
        // Short category labels only in the dense overview. Full labels
        // remain in normal views and Game details.
        const std::string category = !hasTag ? "" : !overview ? ThumbnailLibrary::TagLabel(game.tag) :
            game.tag == ThumbnailLibrary::Tag::Official ? "Off" :
            game.tag == ThumbnailLibrary::Tag::Unreleased ? "Unr" : "HB";
        const std::string region = hasRegion ? ThumbnailLibrary::RegionLabel(game.region) : "";
        const float regionWidth = hasRegion ? ui.GetTextWidth(font, region) : 0.0f;
        const float ratingWidth = hasScore ? ui.GetTextWidth(font, rating) : 0.0f;
        const float tagWidth = hasTag ? ui.GetTextWidth(font, category) : 0.0f;
        const int badges = static_cast<int>(hasScore) + static_cast<int>(hasTag) + static_cast<int>(hasRegion);
        const int items = badges + static_cast<int>(game.favorite);
        const float fixed = badges * 2.0f * pad + std::max(0, items - 1) * gap +
                            (game.favorite ? starSize : 0.0f);
        const float textWidth = ratingWidth + tagWidth + regionWidth;
        const float maxScale = overview ? 0.83f : compact ? 0.96f : 1.0f;
        const float scale = textWidth > 0.0f
                                ? std::min(maxScale, std::max(0.0f, maxWidth - fixed) / textWidth)
                                : maxScale;
        // Center the complete group (including the favorite star) only in
        // card layouts. List view keeps its fixed metadata lane unchanged.
        if (compact)
            x += std::max(0.0f, (maxWidth - fixed - textWidth * scale) / 2.0f);
        auto drawBadge = [&](const std::string &label, float textW, XrColor4f fill, XrColor4f ink)
        {
            const float width = textW * scale + pad * 2.0f;
            ui.DrawQuadRounded(x, y, width, badgeH, WithAlpha(fill, alpha), 2.2f);
            ui.DrawText(font, label, x + pad, TextY(ui, font, y + badgeH / 2.0f, scale),
                        scale, WithAlpha(ink, alpha));
            x += width + gap;
        };
        if (hasScore)
            drawBadge(rating, ratingWidth, ScoreColor(game.score), {0.05f, 0.06f, 0.08f, 1.0f});
        if (hasTag)
        {
            const XrColor4f badgeColor =
                game.tag == ThumbnailLibrary::Tag::Unreleased ? XrColor4f{0.83f, 0.42f, 0.12f, 1.0f} :
                game.tag == ThumbnailLibrary::Tag::Homebrew   ? XrColor4f{0.78f, 0.19f, 0.22f, 1.0f} :
                                                                XrColor4f{0.27f, 0.29f, 0.34f, 1.0f};
            drawBadge(category, tagWidth, badgeColor, kMenuTextColor);
        }
        if (hasRegion)
            drawBadge(region, regionWidth, game.region == ThumbnailLibrary::Region::US ? kRegionUSColor : kRegionJPColor,
                      {1.0f, 1.0f, 1.0f, 1.0f});
        if (game.favorite)
            DrawFavoriteStar(ui, r, x, y + (badgeH - starSize) / 2.0f, starSize, alpha);
        return badgeH;
    }

    // A restrained solid amber frame encloses art, badges and title.
    // No wide glow extending into neighboring cells or underneath labels.
    void DrawSelectedFrame(UiRenderer &ui, float x, float y, float w, float h, float radius, float alpha)
    {
        constexpr float edge = 0.8f;
        // Two narrow, low-opacity edge halos, entirely within the existing
        // 7-unit card gap. Never draw a second amber outline on the cover.
        for (int layer = 2; layer >= 1; --layer)
        {
            const float d = layer * 0.7f;
            ui.DrawQuadRounded(x - d, y - d, w + 2 * d, h + 2 * d,
                               WithAlpha({1.0f, 0.79f, 0.34f, layer == 2 ? 0.045f : 0.09f}, alpha), radius + d);
        }
        ui.DrawQuadRounded(x, y, w, h, WithAlpha(kMenuSelectionColor, alpha), radius);
        ui.DrawQuadRounded(x + edge, y + edge, w - 2 * edge, h - 2 * edge,
                           WithAlpha(kMenuCardColor, alpha), std::max(0.0f, radius - edge));
    }

    // Compact cells have very little spare space; keep the entire selection
    // inside the cell and use a single evenly spaced, pixel-aligned border.
    void DrawCompactSelection(UiRenderer &ui, float x, float y, float w, float h, float alpha)
    {
        const float s = ui.GetPixelScale();
        const float left = std::round(x * s) / s;
        const float top = std::round(y * s) / s;
        const float right = std::round((x + w) * s) / s;
        const float bottom = std::round((y + h) * s) / s;
        const float edge = std::max(1.0f, std::round(0.75f * s)) / s;
        constexpr float radius = 3.0f;
        // Compact gaps are much narrower than Card gaps: a one-pixel
        // soft edge adds a little emphasis without touching another tile.
        const float halo = 1.0f / s;
        ui.DrawQuadRounded(left - halo, top - halo, right - left + 2 * halo, bottom - top + 2 * halo,
                           WithAlpha({1.0f, 0.79f, 0.34f, 0.10f}, alpha), radius + halo);
        ui.DrawQuadRounded(left, top, right - left, bottom - top,
                           WithAlpha(kMenuSelectionColor, alpha), radius);
        ui.DrawQuadRounded(left + edge, top + edge, right - left - 2 * edge, bottom - top - 2 * edge,
                           WithAlpha(kMenuCardColor, alpha), radius - edge);
    }
} // namespace

LibraryGrid::LibraryGrid(UiRenderer &ui, const UiMenuResources &resources, ThumbnailLibrary &library, float x, float y,
                         float width, float height)
    : m_ui(&ui), m_resources(&resources), m_library(&library), m_x(x), m_y(y), m_width(width), m_height(height)
{
    Selectable = true;
    // Rows step a little slower than list rows - a row of cards is a big jump.
    ScrollTimeV = 0.12f;
    ScrollTimeH = 0.09f;
    RefreshLabels();
    RememberSelected();
}

int LibraryGrid::Count() const { return static_cast<int>(m_library->Games().size()); }

float LibraryGrid::CardWidth() const
{
    return IsListView() ? m_width - 4.0f : (m_width - 4.0f - CardGap() * (Columns() - 1)) / Columns();
}

float LibraryGrid::ThumbHeight() const
{
    if (m_overview) return std::min(CardWidth() - 4.0f, RowHeight() - 19.5f);
    return IsListView() ? kListThumbWidth : CardWidth(); // square artwork
}

float LibraryGrid::RowHeight() const
{
    if (m_overview) return m_height / 4.0f;
    return IsListView() ? kListRowHeight + 3.0f : ThumbHeight() + kLabelHeight;
}

float LibraryGrid::SnapOverviewScroll(float scroll) const
{
    if (m_overview) scroll = std::round(scroll / RowHeight()) * RowHeight();
    return std::clamp(scroll, 0.0f, std::max(0.0f, ContentHeight() - m_height));
}

float LibraryGrid::ContentHeight() const
{
    const int rows = (Count() + Columns() - 1) / Columns();
    return rows * RowHeight();
}

std::string LibraryGrid::Fit(UiFontHandle font, const std::string &text, float width) const
{
    if (m_ui->GetTextWidth(font, text) <= width)
        return text;
    // Remove exactly one complete UTF-8 character at a time.
    std::string cut = text;
    while (!cut.empty())
    {
        size_t end = cut.size() - 1;
        while (end > 0 && (static_cast<unsigned char>(cut[end]) & 0xC0) == 0x80) --end;
        cut.resize(end);
        while (!cut.empty() && cut.back() == ' ')
            cut.pop_back();
        if (m_ui->GetTextWidth(font, cut + kEllipsis) <= width)
            return cut + kEllipsis;
    }
    return kEllipsis;
}

void LibraryGrid::RememberSelected()
{
    const auto games = m_library->Games();
    m_selectedName = m_selected >= 0 && m_selected < static_cast<int>(games.size()) ? games[m_selected].rom.name : std::string();
}

void LibraryGrid::RefreshLabels(bool keepPosition)
{
    const auto games = m_library->Games();
    if (!keepPosition && m_labelsFor == m_library->Version() && m_labelsList == IsListView() && m_labelsOverview == m_overview)
        return;
    if (keepPosition)
    {
        m_followSelectedRom = false;
        m_selected = std::clamp(m_selected, 0, std::max(0, Count() - 1));
        m_scrollTarget = m_scroll = std::clamp(m_scroll, 0.0f, std::max(0.0f, ContentHeight() - m_height));
        RememberSelected();
    }
    else if (m_labelsFor != m_library->Version() && m_labelsFor >= 0)
    {
        // The asynchronous identity scan can initially sort unrated games
        // alphabetically, then move them as their metadata arrives. Stay at
        // the current screen/index until the user actually selects a ROM.
        const int index = m_followSelectedRom ? m_library->IndexOf(m_selectedName) : -1;
        m_selected = index >= 0 ? index : std::clamp(m_selected, 0, std::max(0, Count() - 1));
        if (index < 0) m_followSelectedRom = false;
        RememberSelected();
        if (m_followSelectedRom)
            ScrollToSelected(false);
        else
        {
            const float limit = std::max(0.0f, ContentHeight() - m_height);
            m_scroll = std::clamp(m_scroll, 0.0f, limit);
            m_scrollTarget = std::clamp(m_scrollTarget, 0.0f, limit);
        }
    }
    m_labelsFor = m_library->Version();
    m_labelsList = IsListView();
    m_labelsOverview = m_overview;
    const UiMenuResources &r = *m_resources;
    const UiFontHandle titleFont = m_overview ? r.captionFont : IsListView() ? r.bodyFont : r.cardFont;
    const UiFontHandle titleBold = m_overview ? r.captionBoldFont : IsListView() ? r.bodyBoldFont : r.cardBoldFont;
    const float width = IsListView() ? CardWidth() - kListTextOffset - 34.0f
                                  : (CardWidth() - (m_overview ? 4.0f : 2.0f)) / kCardTitleScale;
    const float detailsWidth = IsListView() ? CardWidth() - kListTextOffset - kListMetaWidth - 8.0f : width;
    m_titles.clear();
    m_titlesBold.clear();
    m_details.clear();
    m_titleOffsets.clear();
    m_titleBoldOffsets.clear();
    m_titleOffsets.reserve(games.size());
    m_titleBoldOffsets.reserve(games.size());
    for (const auto &game : games)
    {
        for (UiFontHandle font : {titleFont, titleBold, r.captionFont})
            m_ui->EnsureGlyphsForText(font, game.title + game.details + kEllipsis);
        m_titles.push_back(Fit(titleFont, game.title, width));
        m_titlesBold.push_back(Fit(titleBold, game.title, width));
        m_details.push_back(Fit(r.captionFont, game.details, detailsWidth));
        const float inset = m_overview ? 2.0f : 1.0f;
        m_titleOffsets.push_back(IsListView() ? 0.0f : std::max(inset, (CardWidth() - m_ui->GetTextWidth(titleFont, m_titles.back()) * kCardTitleScale) / 2.0f));
        m_titleBoldOffsets.push_back(IsListView() ? 0.0f : std::max(inset, (CardWidth() - m_ui->GetTextWidth(titleBold, m_titlesBold.back()) * kCardTitleScale) / 2.0f));
    }
}

void LibraryGrid::SetListView(bool listView)
{
    if (m_listView == listView) return;
    m_listView = listView;
    if (!m_overview)
    {
        RefreshLabels();
        ScrollToSelected(true);
    }
}

void LibraryGrid::SetOverview(bool overview)
{
    if (m_overview == overview) return;
    // Anchor the same ROM while changing geometry, then reveal its row.
    RefreshLabels();
    m_overview = overview;
    m_overviewDrag = false;
    m_scroll = m_scrollTarget = 0.0f;
    RefreshLabels();
    ScrollToSelected(true);
}

void LibraryGrid::SetSelectedGame(int index, bool instant, bool followRom)
{
    if (Count() == 0)
        return;
    m_selected = std::clamp(index, 0, Count() - 1);
    m_followSelectedRom = followRom;
    RememberSelected();
    ScrollToSelected(instant);
}

void LibraryGrid::ScrollToSelected(bool instant)
{
    const int row = m_selected / Columns();
    const float top = row * RowHeight();
    if (m_overview)
    {
        const int firstRow = static_cast<int>(std::round(m_scrollTarget / RowHeight()));
        if (row < firstRow) m_scrollTarget = top;
        else if (row >= firstRow + 4) m_scrollTarget = (row - 3) * RowHeight();
        m_scrollTarget = SnapOverviewScroll(m_scrollTarget);
        if (instant) m_scroll = m_scrollTarget;
        return;
    }
    const float bottom = top + RowHeight() - RowGap();
    constexpr float kMargin = 4.0f;
    if (top - kMargin < m_scrollTarget)
        m_scrollTarget = top - kMargin;
    if (bottom + kMargin > m_scrollTarget + m_height)
        m_scrollTarget = bottom + kMargin - m_height;
    m_scrollTarget = std::clamp(m_scrollTarget, 0.0f, std::max(0.0f, ContentHeight() - m_height));
    if (instant)
        m_scroll = m_scrollTarget;
}

void LibraryGrid::Move(int delta)
{
    const int next = m_selected + delta;
    if (next < 0 || next >= Count())
        return;
    m_selected = next;
    m_followSelectedRom = true;
    RememberSelected();
    ScrollToSelected(false);
}

int LibraryGrid::PressedUp()
{
    if (m_selected - Columns() >= 0)
        Move(-Columns());
    return 1;
}

int LibraryGrid::PressedDown()
{
    if (m_selected + Columns() < Count())
        Move(Columns());
    else if (m_selected / Columns() < (Count() - 1) / Columns())
        Move(Count() - 1 - m_selected); // (the last row isn't full: its last card)
    return 1;
}

int LibraryGrid::PressedLeft()
{
    if (IsListView() || m_selected % Columns() == 0)
        return 0; // (on to the sidebar)
    Move(-1);
    return 1;
}

int LibraryGrid::PressedRight()
{
    if (!IsListView() && m_selected % Columns() < Columns() - 1)
        Move(1);
    return 1;
}

int LibraryGrid::PressedEnter()
{
    if (onPlay && m_selected < Count())
        onPlay(m_selected);
    return 1;
}

void LibraryGrid::Update(uint32_t *buttonState, uint32_t *lastButtonState, float deltaSeconds)
{
    MenuItem::Update(buttonState, lastButtonState, deltaSeconds);
    RefreshLabels();
    const float t = std::min(1.0f, deltaSeconds * 14.0f);
    m_scroll += (m_scrollTarget - m_scroll) * t;
    if (std::abs(m_scrollTarget - m_scroll) < 0.05f)
        m_scroll = m_scrollTarget;
    m_pulse = std::fmod(m_pulse + deltaSeconds, 2.0f);
}

int LibraryGrid::HitTest(float x, float y) const
{
    if (x < m_x || x > m_x + m_width || y < m_y || y > m_y + m_height)
        return -1;
    const float cy = y - m_y + m_scroll;
    const int row = static_cast<int>(cy / RowHeight());
    int column = 0;
    if (!IsListView())
    {
        const float cx = x - m_x;
        column = static_cast<int>(cx / (CardWidth() + CardGap()));
        if (column >= Columns() || cx - column * (CardWidth() + CardGap()) > CardWidth())
            return -1; // (between cards)
    }
    if (cy - row * RowHeight() > RowHeight() - RowGap())
        return -1;
    const int index = row * Columns() + column;
    return index < Count() ? index : -1;
}

bool LibraryGrid::HandlePointer(const MenuPointer &pointer)
{
    // Finish a drag even if the pointer releases outside the grid.
    if (m_overviewDrag && !pointer.dragging)
    {
        m_overviewDrag = false;
        m_scrollTarget = SnapOverviewScroll(m_scrollTarget);
    }
    const float tx = pointer.TargetX(), ty = pointer.TargetY();
    if (tx < m_x - 2.0f || tx > m_x + m_width + 6.0f || ty < m_y || ty > m_y + m_height)
        return false;
    const float maxScroll = std::max(0.0f, ContentHeight() - m_height);
    if (pointer.scroll != 0.0f || pointer.dragging || pointer.flingY != 0.0f)
        m_followSelectedRom = false;
    if (pointer.scroll != 0.0f)
        m_scrollTarget = SnapOverviewScroll(m_scrollTarget + pointer.scroll * RowHeight() * (m_overview ? 1.0f : 0.5f));
    if (pointer.dragging)
    {
        m_overviewDrag = m_overview;
        // The cards follow the laser (no easing while it's held).
        m_scrollTarget = m_scroll = std::clamp(m_scroll - pointer.dragY, 0.0f, maxScroll);
        return true;
    }
    if (pointer.flingY != 0.0f)
        m_scrollTarget = SnapOverviewScroll(m_scrollTarget - pointer.flingY);
    const int hit = HitTest(pointer.x, pointer.y);
    if (hit >= 0 && (pointer.moved || pointer.clicked) && hit != m_selected)
    {
        m_selected = hit;
        m_followSelectedRom = pointer.clicked;
        RememberSelected();
    }
    if (hit >= 0 && pointer.longPressed && onOptions)
    {
        if (hit != m_selected)
        {
            m_selected = hit;
            RememberSelected();
        }
        onOptions(hit);
    }
    else if (hit >= 0 && pointer.clicked && onPlay)
        onPlay(hit);
    return true;
}

void LibraryGrid::Draw(UiRenderer &ui, float offsetX, float offsetY, float alpha)
{
    if (!Visible)
        return;
    const auto games = m_library->Games();
    const UiMenuResources &r = *m_resources;
    const bool focused = Selected;
    const float x0 = m_x + offsetX, y0 = m_y + offsetY - m_scroll;
    const float cardW = CardWidth(), thumbH = ThumbHeight(), rowH = RowHeight();
    const float pulse = 0.75f + 0.25f * std::cos(m_pulse * 3.14159265f);
    const bool labelsOk = m_labelsFor == m_library->Version() && m_titles.size() == games.size() &&
                          m_labelsList == IsListView() && m_labelsOverview == m_overview;
    // Visit visible rows only instead of scanning all ROMs every render.
    const int first = std::max(0, static_cast<int>(std::floor((m_scroll - 4.0f) / rowH)) - 1) * Columns();
    const int last = std::min(static_cast<int>(games.size()),
                              (static_cast<int>(std::ceil((m_scroll + m_height + 4.0f) / rowH)) + 1) * Columns());

    ui.SetClipRect(m_x + offsetX - 6.0f, m_y + offsetY - 4.0f, m_width + 10.0f, m_height + 4.0f);
    for (int i = first; i < last; ++i)
    {
        const auto &game = games[i];
        const int row = i / Columns(), column = i % Columns();
        const float x = x0 + column * (cardW + CardGap());
        const float y = y0 + row * rowH;
        if (y + rowH < m_y + offsetY - 4.0f || y > m_y + offsetY + m_height + 4.0f)
            continue;
        const bool sel = focused && i == m_selected;
        const std::string &title = !labelsOk ? game.title : sel ? m_titlesBold[i] : m_titles[i];
        const std::string &details = labelsOk ? m_details[i] : game.details;

        // The thumbnail (or, until it's made, a placeholder card).
        const float tw = m_overview ? thumbH : IsListView() ? kListThumbWidth : cardW;
        const float tx = m_overview ? x + (cardW - tw) / 2.0f : IsListView() ? x + 4.0f : x;
        const float ty = m_overview ? y + 2.25f : IsListView() ? y + (kListRowHeight - thumbH) / 2.0f : y;
        const float radius = m_overview || IsListView() ? 3.0f : kThumbRadius;
        if (IsListView())
        {
            ui.DrawQuadRounded(x, y, cardW, kListRowHeight, WithAlpha(kMenuCardColor, alpha), 6.0f);
            if (sel)
            {
                // No outline around the entire list row: keep the artwork
                // and two text lanes in their usual positions.
                ui.DrawQuadRounded(x, y, cardW, kListRowHeight, WithAlpha(kMenuSelectionFillColor, alpha), 6.0f);
                ui.DrawQuadRounded(x + 1.0f, y + 5.0f, 1.5f, kListRowHeight - 10.0f,
                                   WithAlpha(kMenuSelectionColor, alpha), 0.75f);
            }
        }
        else
        {
            if (sel && m_overview)
                DrawCompactSelection(ui, x + 0.25f, y + 0.25f, cardW - 0.5f, rowH - 1.5f, alpha);
            else if (sel)
                DrawSelectedFrame(ui, x - 1.0f, y - 1.5f, cardW + 2.0f, thumbH + 24.0f, 4.0f, alpha);
            // Only the outer frame highlights a selected normal card.
            // Compact and unselected cards keep their neutral art border.
            if (!sel || m_overview)
                ui.DrawQuadRounded(tx - 0.6f, ty - 0.6f, tw + 1.2f, thumbH + 1.2f,
                                   WithAlpha(kMenuLineColor, alpha), radius + 0.6f);
        }
        if (game.ready)
            ui.DrawImageRounded(game.texture, tx, ty, tw, thumbH, radius, alpha);
        else
        {
            ui.DrawQuadRounded(tx, ty, tw, thumbH, WithAlpha({0.1f, 0.107f, 0.145f, 1.0f}, alpha), radius);
            const float iconSize = m_overview ? 8.0f : IsListView() ? 9.0f : 14.0f;
            if (r.icons)
                r.icons->Draw(ui, UiIconId::VbCartridge, tx + (tw - iconSize) / 2.0f, ty + (thumbH - iconSize) / 2.0f, iconSize,
                              alpha * (game.failed ? 0.3f : 0.6f * pulse));
        }
        if (game.hasPack && !IsListView())
            DrawPackBadge(ui, tx + tw - (m_overview ? 1.5f : 3.5f), ty + (m_overview ? 1.5f : 3.5f),
                          m_overview ? 0.58f : kPackCardScale, alpha);

        // Name and region.
        const XrColor4f titleColor = WithAlpha(sel ? kMenuSelectionColor : kMenuTextColor, alpha);
        const XrColor4f dim = WithAlpha(kMenuDimTextColor, alpha);
        if (m_overview)
        {
            const UiFontHandle font = sel ? r.captionBoldFont : r.captionFont;
            DrawMetadata(ui, r, game, x + 2.0f, ty + thumbH + 1.0f, cardW - 4.0f, alpha, true, true);
            const float titleX = x + (labelsOk ? (sel ? m_titleBoldOffsets[i] : m_titleOffsets[i]) : 2.0f);
            ui.DrawText(font, title, titleX, TextY(ui, font, y + rowH - 6.0f), 1.0f, titleColor);
        }
        else if (IsListView())
        {
            const UiFontHandle font = sel ? r.bodyBoldFont : r.bodyFont;
            const float lx = x + kListTextOffset;
            ui.DrawText(font, title, lx, TextY(ui, font, y + 8.0f), 1.0f, titleColor);
            ui.DrawText(r.captionFont, details, lx, TextY(ui, r.captionFont, y + 20.0f), 1.0f, dim);
            // Right-hand lane on the second line, separated from the
            // region label. Metadata and the RGB indicator never overlap.
            DrawMetadata(ui, r, game, x + cardW - kListMetaWidth, y + 15.75f,
                         kListMetaWidth - 6.0f, alpha, false);
            if (game.hasPack)
                DrawPackBadge(ui, x + cardW - 8.0f, y + (8.0f - kPackH / 2.0f), 1.0f, alpha);
        }
        else
        {
            const UiFontHandle font = sel ? r.cardBoldFont : r.cardFont;
            // Place the game name close to the badges, avoiding the large
            // blank gap below the cover seen in the first square-card build.
            const float badgeHeight = DrawMetadata(ui, r, game, x + 1.0f, y + thumbH + 2.0f,
                                                   cardW - 2.0f, alpha, true);
            // Keep all card titles at the same height beneath their badges.
            const float titleX = x + (labelsOk ? (sel ? m_titleBoldOffsets[i] : m_titleOffsets[i]) : 1.0f);
            ui.DrawText(font, title, titleX,
                        TextY(ui, font, y + thumbH + 8.2f + badgeHeight, kCardTitleScale), kCardTitleScale, titleColor);
        }
    }

    // Hard clip at the footer; the scrollbar already indicates more games.
    const float maxScroll = std::max(0.0f, ContentHeight() - m_height);
    ui.ResetClipRect();

    if (maxScroll > 0.0f)
    {
        constexpr float kBarW = 1.5f;
        const float trackX = m_x + offsetX + m_width + 2.5f, trackY = m_y + offsetY;
        ui.DrawQuadRounded(trackX, trackY, kBarW, m_height, WithAlpha(kMenuLineColor, alpha), kBarW / 2.0f);
        const float thumb = std::max(10.0f, m_height * m_height / ContentHeight());
        ui.DrawQuadRounded(trackX, trackY + (m_height - thumb) * (m_scroll / maxScroll), kBarW, thumb,
                           WithAlpha(kMenuDimTextColor, alpha), kBarW / 2.0f);
    }
}
