#pragma once

#include "menu/MenuPage.h"
#include "menu/pages/AppMenuLayout.h"
#include "io/Settings.h"
#include "emu/Emulator.h"
#include "input/ButtonMapping.h"

class InputTesterPage final : public MenuPage
{
    uint32_t bits = 0;
    uint32_t shortcuts = 0;
    float backTime = 0;
public:
    MenuPage *back = nullptr;
    void Init(UiRenderer &, const UiMenuResources &) override
    {
        SetBackPress([this] { if (back) Navigate(back, -1); });
    }
    bool HasFocusable() const override { return true; }
    void ResetSelection() override {}
    void OnShow() override { bits = shortcuts = 0; backTime = 0; }
    void SetGameplay(uint32_t gameplay, bool menu)
    {
        bits = gameplay | (menu ? (1u << ButtonMapper::MenuSlot) : 0u);
    }
    std::string Title() const override { return "Input tester"; }
    std::string Subtitle() const override { return std::string("Mapped / ") + ButtonMapper::SourceName(ButtonMapper::activeSource); }
    std::vector<MenuHint> Hints() const override { return {{UiIconId::ButtonB, "Hold to return"}}; }

    void Update(uint32_t *state, uint32_t *, float dt) override
    {
        using namespace ButtonMapper;
        shortcuts = state[DeviceGamepad] | state[DeviceLeftTouch] | state[DeviceRightTouch];
        const auto b = ButtonMapping[EmuButton_B];
        const bool held = (state[DeviceGamepad] | state[DeviceRightTouch]) & b;
        backTime = held ? backTime + dt : 0;
        if (backTime >= 0.8f)
            PressBack();
    }

    void Draw(UiRenderer &ui, int dx, int dy, float p, float dist, float a) override
    {
        MenuPage::Draw(ui, dx, dy, p, dist, a);
        using namespace ButtonMapper;
        const bool vb = m_resources->settings && m_resources->settings->virtualBoyControllerMode;
        const float ox = kContentX + kContentWidth/2 + dx*p*dist, oy = kContentTop + dy*p*dist;
        auto fade = [a](XrColor4f c) { c.a *= a; return c; };
        auto box = [&](float x, float y, float w, float h, float radius, XrColor4f c) {
            ui.DrawQuadRounded(ox+x-w/2, oy+y-h/2, w, h, fade(c), radius);
        };
        auto key = [&](float x, float y, float w, float h, const char *label, int id, bool shortcut = false) {
            const bool lit = ((shortcut ? shortcuts : bits) & (1u << id)) != 0;
            box(x,y,w,h,h/2,lit ? kMenuSelectionColor : kMenuSidebarColor);
            const auto font = m_resources->cardBoldFont;
            ui.DrawText(font, label, ox+x-ui.GetTextWidth(font,label)/2,
                oy+y-ui.GetFontPHeight(font)/2-ui.GetFontPStart(font), 1.0f,
                fade(lit ? kMenuSidebarColor : kMenuTextColor));
        };
        auto cross = [&](float x, float y, int up, int down, int left, int right) {
            key(x,y-15,14,14,"U",up);
            key(x,y+15,14,14,"D",down);
            key(x-15,y,14,14,"L",left);
            key(x+15,y,14,14,"R",right);
        };
        // Body and grips. Positions are relative to the center of the content pane.
        for (int side : {-1, 1})
        {
            box(side*90,107,60,109,30,kMenuCardColor);
            key(side*80,29,48,15,side < 0 ? "L" : "R",side < 0 ? VBButtonBit::L : VBButtonBit::R);
        }
        box(0,84,234,91,43,kMenuCardColor);
        cross(-81,78,VBButtonBit::LeftUp,VBButtonBit::LeftDown,VBButtonBit::LeftLeft,VBButtonBit::LeftRight);
        cross(81,78,VBButtonBit::RightUp,VBButtonBit::RightDown,VBButtonBit::RightLeft,VBButtonBit::RightRight);
        key(-21,73,38,15,"Select",VBButtonBit::Select);
        key(21,73,38,15,"Start",VBButtonBit::Start);
        key(-32,104,22,22,"B",VBButtonBit::B);
        key(32,104,22,22,"A",VBButtonBit::A);
        key(0,29,42,15,"Menu",MenuSlot);
        if (!vb)
        {
            key(-62,172,56,16,"X (menu)",EmuButton_X,true);
            key(0,172,56,16,"Y (menu)",EmuButton_Y,true);
            key(62,172,56,16,"Edit",EmuButton_LThumb,true);
        }
        if (backTime > 0 && backTime < 0.8f)
            box(0,185,100*backTime,2,0.5f,kMenuSelectionColor);
    }
};
