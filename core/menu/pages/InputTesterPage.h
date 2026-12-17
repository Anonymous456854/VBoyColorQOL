#pragma once

#include "menu/MenuPage.h"
#include "menu/pages/AppMenuLayout.h"
#include "io/Settings.h"
#include "input/ButtonMapping.h"

class InputTesterPage final : public MenuPage
{
    uint32_t bits = 0;
    float backTime = 0;
public:
    MenuPage *back = nullptr;
    void Init(UiRenderer &, const UiMenuResources &) override
    {
        SetBackPress([this] { if (back) Navigate(back, -1); });
    }
    bool HasFocusable() const override { return true; }
    void ResetSelection() override {}
    void OnShow() override { bits = 0; backTime = 0; }
    std::string Title() const override { return "Input tester"; }
    std::string Subtitle() const override { return ButtonMapper::SourceName(ButtonMapper::activeSource); }
    std::vector<MenuHint> Hints() const override { return {{UiIconId::ButtonB, "Hold to return"}}; }

    void Update(uint32_t *state, uint32_t *last, float dt) override
    {
        using namespace ButtonMapper;
        bits = state[DeviceGamepad];
        const auto b = ButtonMapping[EmuButton_B];
        backTime = bits & b ? backTime + dt : 0;
        if (backTime >= 0.8f || ((state[DeviceRightTouch] & b) && !(last[DeviceRightTouch] & b)))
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
        auto key = [&](float x, float y, float w, float h, const char *label, int id) {
            const bool lit = (bits & ButtonMapping[id]) != 0;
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
            key(side*80,29,48,15,side < 0 ? (vb ? "L" : "LB") : (vb ? "R" : "RB"),
                side < 0 ? EmuButton_LShoulder : EmuButton_RShoulder);
            if (!vb) key(side*80,11,36,14,side < 0 ? "LT" : "RT",side < 0 ? EmuButton_L2 : EmuButton_R2);
        }
        box(0,84,234,91,43,kMenuCardColor);
        cross(-81,78,EmuButton_Up,EmuButton_Down,EmuButton_Left,EmuButton_Right);
        key(-21,75,38,15,vb ? "Select" : "Back",EmuButton_Back);
        key(21,75,38,15,"Start",EmuButton_Enter);
        if (vb)
        {
            cross(81,78,EmuButton_RightStickUp,EmuButton_RightStickDown,EmuButton_RightStickLeft,EmuButton_RightStickRight);
            key(-38,104,20,20,"B",EmuButton_B);
            key(38,104,20,20,"A",EmuButton_A);
        }
        else
        {
            key(81,60,17,17,"Y",EmuButton_Y);
            key(63,78,17,17,"X",EmuButton_X);
            key(99,78,17,17,"B",EmuButton_B);
            key(81,96,17,17,"A",EmuButton_A);
            for (int side : {-1, 1})
                box(side*41,124,50,50,25,kMenuCardColor);
            cross(-41,124,EmuButton_LeftStickUp,EmuButton_LeftStickDown,EmuButton_LeftStickLeft,EmuButton_LeftStickRight);
            cross(41,124,EmuButton_RightStickUp,EmuButton_RightStickDown,EmuButton_RightStickLeft,EmuButton_RightStickRight);
            key(-41,124,15,15,"L3",EmuButton_LThumb);
            key(41,124,15,15,"R3",EmuButton_RThumb);
            key(-52,172,22,14,"B1",EmuButton_U1);
            key(-26,172,22,14,"B2",EmuButton_U2);
            key(0,172,22,14,"B3",EmuButton_U3);
            key(26,172,22,14,"B4",EmuButton_U4);
            key(52,172,22,14,"B5",EmuButton_U5);
        }
        if (backTime > 0 && backTime < 0.8f)
            box(0,185,100*backTime,2,0.5f,kMenuSelectionColor);
    }
};
