#pragma once

#include "menu/MenuPage.h"
#include "menu/pages/AppMenuLayout.h"
#include "io/Settings.h"
#include "io/Platform.h"

class InputSourcePage final : public MenuPage
{
    std::shared_ptr<MenuList::Entry> choices[4], message;
    int preview = -1;
    float remaining = 0;

    void Refresh(const char *status)
    {
        message->SetText(status);
        for (int i = 0; i < 4; ++i)
            choices[i]->SetValue(i == preview ? "Keep?" :
                i == m_resources->settings->gamepadSource ? "Saved" : "");
    }

    void Choose(int source)
    {
        auto &settings = *m_resources->settings;
        if (source == settings.gamepadSource)
        {
            Cancel();
            return;
        }
        if (source != preview)
        {
            preview = source;
            remaining = 12;
            Refresh("Select again to keep. Reverts after 12 seconds.");
            return;
        }
        const auto previous = settings.gamepadSource;
        settings.gamepadSource = source;
        preview = -1;
        if (!settings.Save(*m_resources->platform))
        {
            settings.gamepadSource = previous;
            Refresh("Save failed. Previous source restored.");
        }
        else Refresh("Input source saved");
    }

    void Cancel()
    {
        preview = -1;
        Refresh("Select a source to try it for 12 seconds");
    }

public:
    MenuPage *back = nullptr;
    int Preview() const { return preview; }
    std::string Title() const override { return "Input source"; }
    std::string Subtitle() const override
    {
        return ButtonMapper::SourceName(ButtonMapper::activeSource);
    }
    void Init(UiRenderer &ui, const UiMenuResources &r) override
    {
        auto list = std::make_shared<MenuList>(ui, r.bodyFont, kContentX, kContentTop,
                                               kContentWidth, kContentHeight - 25.0f, 36.0f, r.icons);
        list->SetFonts(r.bodyBoldFont, r.captionBoldFont);
        list->SetSubtitleFont(r.cardFont);
        message = list->AddHeader("Input source");
        auto add = [&](int id, const char *label, const char *description) {
            choices[id] = list->AddEntry(label, [this,id](MenuItem *) { Choose(id); });
            choices[id]->SetSubtitle(description);
        };
        using namespace ButtonMapper;
        add(SourceAuto, "Automatic", "Follows input from XInput or GLFW Gamepad. Uses raw input if neither is connected.");
        add(SourceXInput, "XInput only", "Uses Windows XInput. Try this when a virtual gamepad causes duplicate presses.");
        add(SourceMapped, "GLFW Gamepad only", "Uses recognized layouts. Choose this if XInput misses your gamepad.");
        add(SourceRaw, "Raw joystick only", "Reads buttons, hats and axes directly. Use for unrecognized layouts.");
        m_menu.MenuItems.push_back(list);
        SetBackPress([this] {
            if (preview >= 0) Cancel();
            else if (back) Navigate(back, -1);
        });
        m_menu.Init();
    }
    void Draw(UiRenderer &ui, int dx, int dy, float p, float dist, float a) override
    {
        MenuPage::Draw(ui, dx, dy, p, dist, a);
        const auto font = m_resources->cardFont;
        auto ink = kMenuDimTextColor;
        ink.a *= a;
        float y = kContentBottom - 20.0f + dy*p*dist;
        for (const char *line : {"If none of these options work, try a controller remapper",
                                 "that creates a virtual XInput gamepad."})
        {
            const float width = ui.GetTextWidth(font, line);
            const float scale = width > kContentWidth-8 ? (kContentWidth-8)/width : 1.0f;
            ui.DrawText(font, line, kContentX+4+dx*p*dist, y, scale, ink);
            y += 10.0f;
        }
    }
    void OnShow() override
    {
        Cancel();
        const int saved = m_resources->settings->gamepadSource;
        choices[saved >= 0 && saved < 4 ? saved : 0]->Select();
    }
    void SetFocused(bool focused) override
    {
        if (!focused && preview >= 0) Cancel();
        MenuPage::SetFocused(focused);
    }
    void Update(uint32_t *now, uint32_t *last, float dt) override
    {
        if (preview >= 0 && (remaining -= dt) <= 0)
        {
            Cancel();
            return;
        }
        MenuPage::Update(now,last,dt);
    }
};
