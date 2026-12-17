#include "gfx/UiIconSet.h"
#include "io/Platform.h"
#include "menu/pages/SupportPage.h"
#include <stb_image_write.h>
#include <cmath>
#include <algorithm>

namespace
{
    constexpr int kCustomCount = 8;
    constexpr int kAtlasSizes[] = {10, 20, 30, 40, 50, 60};
    // MenuList draws the largest icons at 10 logical pixels. Footer hints
    // are slightly smaller at 9, so this covers every current icon use.
    constexpr float kMaxLogicalIconSize = 10.0f;
}

void UiIconSet::Load(UiRenderer &ui, Platform &platform, float menuScale)
{
    SetMenuScale(ui, platform, menuScale);
    LoadCustomIcons(ui);
}

void UiIconSet::EnsureAtlasLoaded(UiRenderer &ui, Platform &platform, size_t index)
{
    if (m_atlases[index].IsValid())
        return;

    const std::string atlasPath = "icons/icons_atlas_" + std::to_string(kAtlasSizes[index]) + ".png";
    const std::vector<uint8_t> atlasBytes = platform.LoadAssetBytes(atlasPath);
    uint32_t width = 0, height = 0;
    m_atlases[index] = ui.LoadImage(atlasBytes, width, height);
}

void UiIconSet::SetMenuScale(UiRenderer &ui, Platform &platform, float menuScale)
{
    // Choose the smallest source that covers the largest physical icon.
    // Downsampling from the next tier is crisp; upsampling a smaller tier is
    // avoided. Atlases are loaded lazily so unused high-resolution textures
    // consume no GPU memory.
    const float requiredPixels = kMaxLogicalIconSize * menuScale;
    m_activeAtlas = 0;
    while (m_activeAtlas + 1 < m_atlases.size() && kAtlasSizes[m_activeAtlas] < requiredPixels)
        ++m_activeAtlas;
    EnsureAtlasLoaded(ui, platform, m_activeAtlas);
}

void UiIconSet::Draw(UiRenderer &ui, UiIconId id, float x, float y, float size, float alpha, const XrColor4f &tint) const
{
    if (id == UiIconId::None)
        return;
    if (id == kIconSupportCup)
    {
        XrColor4f color = tint;
        color.a *= alpha;
        SupportPage::DrawCoffeeCup(ui, x, y, size, color);
        return;
    }
    const int icon = static_cast<int>(id) - static_cast<int>(kIconVirtualBoyController);
    if (icon >= 0 && icon < kCustomCount)
    {
        if (!m_customIcons.IsValid()) return;
        ui.DrawImageRegion(m_customIcons, x, y, size, size, float(icon) / kCustomCount, 0.0f,
                           float(icon + 1) / kCustomCount, 1.0f, alpha, tint);
        return;
    }
    if (static_cast<size_t>(id) >= static_cast<size_t>(UiIconId::Count)) return;
    const UiIconUv &uv = kIconUvs[static_cast<size_t>(id)];
    ui.DrawImageRegion(m_atlases[m_activeAtlas], x, y, size, size, uv.u0, uv.v0, uv.u1, uv.v1, alpha, tint);
}

void UiIconSet::LoadCustomIcons(UiRenderer &ui)
{
    if (m_customIcons.IsValid()) return;
    constexpr int n = 64, w = n * kCustomCount;
    std::vector<uint8_t> rgba(w * n * 4, 255);
    // White alpha masks: VB controller silhouette with twin D-pads and
    // a smooth five-point star, and a ring with a rounded diagonal search
    // handle. Supersample once at initialization.
    struct Point { float x, y; };
    constexpr Point pad[] = {{.10f,.28f},{.18f,.18f},{.30f,.19f},{.40f,.29f},
        {.60f,.29f},{.70f,.19f},{.82f,.18f},{.90f,.28f},{.92f,.40f},{.96f,.78f},
        {.90f,.88f},{.80f,.85f},{.73f,.56f},{.64f,.55f},{.64f,.70f},{.36f,.70f},
        {.36f,.55f},{.27f,.56f},{.20f,.85f},{.10f,.88f},{.04f,.78f},{.08f,.40f}};
    Point star[10];
    for (int i = 0; i < 10; ++i)
    {
        const float a = -1.5707963268f + i * .6283185307f;
        const float radius = i % 2 ? .22f : .48f;
        star[i] = {.5f + radius * std::cos(a), .51f + radius * std::sin(a)};
    }
    auto inside = [](float x, float y, const Point *pts, int count)
    {
        bool hit = false;
        for (int i = 0, j = count - 1; i < count; j = i++)
            if ((pts[i].y > y) != (pts[j].y > y) &&
                x < (pts[j].x - pts[i].x) * (y - pts[i].y) / (pts[j].y - pts[i].y) + pts[i].x)
                hit = !hit;
        return hit;
    };
    auto cross = [](float x, float y, float cx, float cy)
    {
        x = std::abs(x - cx); y = std::abs(y - cy);
        return (x < .035f && y < .095f) || (y < .035f && x < .095f);
    };
    auto search = [](float x, float y)
    {
        const float dx = x - .39f, dy = y - .39f;
        const float r2 = dx*dx + dy*dy;
        const bool ring = r2 >= .20f*.20f && r2 <= .31f*.31f;
        constexpr float ax = .59f, ay = .59f, vx = .24f, vy = .24f;
        const float t = std::clamp(((x-ax)*vx+(y-ay)*vy)/(vx*vx+vy*vy), 0.0f, 1.0f);
        const float hx = x-ax-t*vx, hy = y-ay-t*vy;
        return ring || hx*hx+hy*hy <= .065f*.065f;
    };
    // Controls use the same tinted alpha masks, in a 20-unit square.
    auto control = [](int icon, float x, float y) {
        auto dot = [&](float cx, float cy, float r) {
            return (x-cx)*(x-cx)+(y-cy)*(y-cy) <= r*r;
        };
        auto box = [&](float cx, float cy, float w, float h, float r) {
            const float u = std::max(0.f, std::abs(x-cx)-w/2+r);
            const float v = std::max(0.f, std::abs(y-cy)-h/2+r);
            return u*u+v*v <= r*r;
        };
        auto line = [&](float ax, float ay, float bx, float by) {
            const float u = bx-ax, v = by-ay;
            const float t = std::clamp(((x-ax)*u+(y-ay)*v)/(u*u+v*v),0.f,1.f);
            return dot(ax+t*u,ay+t*v,1.15f);
        };
        switch (icon)
        {
        case 3: // Face buttons
            return dot(10,4,2.8f) || dot(10,16,2.8f) || dot(4,10,2.8f) || dot(16,10,2.8f);
        case 4: // Keyboard
            if (!box(10,10,18,13,2) || box(10,13.8f,10,1.6f,.4f)) return false;
            for (int i=0; i<5; ++i)
                if (box(4+3*i,6.5f,1.8f,1.8f,.3f) || box(4+3*i,10,1.8f,1.8f,.3f)) return false;
            return true;
        case 5: // Stacked preset cards
            return box(10,5.5f,16,8,1.6f) || box(10,12.5f,14,2.4f,1) || box(10,16.8f,11,2.4f,1);
        case 6: // Test signal
            return line(2,10,5,10) || line(5,10,8,3) || line(8,3,12,17) ||
                   line(12,17,15,10) || line(15,10,18,10);
        default: // Input plug
            return box(7,5,2.5f,7,1) || box(13,5,2.5f,7,1) ||
                   box(10,8,14,2.5f,1) || box(10,10.8f,11,8,3) || box(10,16,3,5,1);
        }
    };
    for (int icon = 0; icon < kCustomCount; ++icon)
        for (int py = 0; py < n; ++py)
            for (int px = 0; px < n; ++px)
            {
                int coverage = 0;
                for (int sy = 0; sy < 4; ++sy)
                    for (int sx = 0; sx < 4; ++sx)
                    {
                        const float x = (px + (sx + .5f) / 4.0f) / n;
                        const float y = (py + (sy + .5f) / 4.0f) / n;
                        bool hit = icon >= 3 ? control(icon, x*20, y*20) : icon == 2 ? search(x,y) : icon == 1 ? inside(x,y,star,10) : inside(x,y,pad,static_cast<int>(sizeof(pad)/sizeof(pad[0])));
                        if (!icon)
                        {
                            hit = hit && !cross(x,y,.23f,.35f) && !cross(x,y,.77f,.35f);
                            for (float cx : {.36f,.44f,.56f,.64f})
                                if ((x-cx)*(x-cx)+(y-.43f)*(y-.43f) < .00085f) hit = false;
                        }
                        coverage += hit ? 1 : 0;
                    }
                rgba[(py*w+icon*n+px)*4+3] = static_cast<uint8_t>(coverage * 255 / 16);
            }
    std::vector<uint8_t> png;
    stbi_write_png_to_func([](void *ctx, void *data, int size) {
        auto &out = *static_cast<std::vector<uint8_t> *>(ctx);
        const auto *p = static_cast<const uint8_t *>(data);
        out.insert(out.end(), p, p + size);
    }, &png, w, n, 4, rgba.data(), w * 4);
    uint32_t width = 0, height = 0;
    if (!png.empty()) m_customIcons = ui.LoadImage(png, width, height);
}
