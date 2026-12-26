#pragma once
#include <objidl.h>
#include <gdiplus.h>

namespace ui {
constexpr COLORREF ink = RGB(27, 49, 65), teal = RGB(0, 122, 105), soft = RGB(94, 112, 127),
                   pale = RGB(240, 244, 247), mint = RGB(220, 246, 239), red = RGB(199, 54, 65),
                   white = RGB(255, 255, 255);
HFONT digits, numberFont, textFont, small;
unsigned input, output;
int registration = -1;

void initFonts() {
    auto font = [](int size, int weight, const wchar_t *family) {
        return CreateFont(-MulDiv(size, GetDpiForWindow(win), 96), 0, 0, 0, weight, 0, 0, 0,
                          DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, family);
    };
    digits = font(24, FW_MEDIUM, L"Segoe UI");
    numberFont = font(31, FW_SEMIBOLD, L"Segoe UI");
    textFont = font(14, FW_MEDIUM, L"Microsoft YaHei UI");
    small = font(13, FW_NORMAL, L"Microsoft YaHei UI");
    for (HWND child = GetWindow(win, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
        SendMessage(child, WM_SETFONT, (WPARAM)small, TRUE);
    send(100, WM_SETFONT, (WPARAM)numberFont, TRUE);
}
void updateMeters() {
    unsigned mic = 0, speaker = 0;
    // Sound device port 0 receives the speaker mix and supplies microphone samples.
    if (sip::slot >= 0 && pjsua_conf_get_signal_level(0, &speaker, &mic) != PJ_SUCCESS)
        mic = speaker = 0;
    auto update = [](int id, unsigned &level, unsigned sample) {
        unsigned next =
            sip::slot < 0 || (id == 103 && sip::muted) ? 0 : max(sample, level > 18 ? level - 18 : 0u);
        if (next != level) {
            level = next;
            InvalidateRect(item(id), nullptr, FALSE);
        }
    };
    update(103, input, mic);
    update(104, output, speaker);
}
void draw(const DRAWITEMSTRUCT &d) {
    using namespace Gdiplus;
    int id = d.CtlID, w = d.rcItem.right, h = d.rcItem.bottom;
    HDC dc = CreateCompatibleDC(d.hDC);
    auto bitmap = CreateCompatibleBitmap(d.hDC, w, h);
    auto old = SelectObject(dc, bitmap);
    RECT r{0, 0, w, h};
    FillRect(dc, &r, (HBRUSH)GetStockObject(WHITE_BRUSH));
    auto px = [](int n) { return MulDiv(n, GetDpiForWindow(win), 96); };
    auto color = [](COLORREF c) {
        Color a;
        a.SetFromCOLORREF(c);
        return a;
    };
    if (id == 12) {
        SetDCBrushColor(dc, RGB(231, 237, 240));
        FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
    }
    bool key = id >= 110 && id <= 121;
    bool primary = id == 122 || id == 124 || id == 301 || id == 412;
    bool disabled = d.itemState & ODS_DISABLED;
    bool active = (id == 125 && sip::muted) || (id == 126 && sip::recorder >= 0);
    COLORREF fg = key ? ink : teal, bg = key ? pale : white;
    if (id == 123 || id == 125 || id == 126 || id == 302 || id == 413)
        bg = mint;
    if (primary) {
        bg = id == 124 ? red : teal;
        fg = white;
    }
    if (active) {
        bg = RGB(255, 232, 233);
        fg = red;
    }
    if (disabled) {
        if (primary)
            bg = RGB(103, 148, 145);
        else
            fg = RGB(125, 143, 151);
    } else if (d.itemState & ODS_SELECTED)
        bg = primary ? (id == 124 ? RGB(154, 36, 42) : RGB(0, 89, 78)) : RGB(200, 229, 227);
    {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        if (bg != white) {
            GraphicsPath path;
            int a = px(18);
            path.AddArc(0, 0, a, a, 180, 90);
            path.AddArc(w - a - 1, 0, a, a, 270, 90);
            path.AddArc(w - a - 1, h - a - 1, a, a, 0, 90);
            path.AddArc(0, h - a - 1, a, a, 90, 90);
            path.CloseFigure();
            SolidBrush b(color(bg));
            g.FillPath(&b, &path);
        }
        if (id == 122) {
            SolidBrush handset(color(white));
            g.TranslateTransform(float(w / 2 - px(25)), float(h / 2));
            g.ScaleTransform(GetDpiForWindow(win) / 96.f, GetDpiForWindow(win) / 96.f);
            GraphicsPath phone;
            phone.AddBezier(-9, -7, -9, 0, 0, 9, 7, 9);
            phone.AddLine(7, 9, 9, 4);
            phone.AddLine(9, 4, 3, 1);
            phone.AddLine(3, 1, 1, 4);
            phone.AddBezier(1, 4, -1, 3, -3, 1, -4, -1);
            phone.AddLine(-4, -1, -1, -3);
            phone.AddLine(-1, -3, -4, -9);
            phone.CloseFigure();
            g.FillPath(&handset, &phone);
            r.left = px(24);
        } else if (id == 11) {
            fg = registration == 200 ? teal : registration >= 300 ? red : soft;
            SolidBrush b(color(registration < 0 ? RGB(155, 169, 179) : fg));
            g.FillEllipse(&b, px(3), h / 2 - px(4), px(8), px(8));
            r.left = px(17);
        } else if (id == 103 || id == 104) {
            unsigned level = id == 103 ? input : output;
            int x = px(35), span = w - x;
            for (int i = 0; i < 18; i++) {
                SolidBrush b(color(i * 255 < int(level * 18) ? (i >= 16 ? RGB(231, 147, 39) : teal)
                                                             : RGB(220, 229, 233)));
                g.FillRectangle(&b, x + i * span / 18, h / 2 - px(4), max(1, span / 18 - px(2)), px(8));
            }
            fg = soft;
        } else if (id == 101) {
            Pen p(color(soft), 1.6f);
            g.TranslateTransform(float(w / 2), float(h / 2));
            g.ScaleTransform(GetDpiForWindow(win) / 96.f, GetDpiForWindow(win) / 96.f);
            Point outline[] = {{-11, 0}, {-5, -7}, {10, -7}, {10, 7}, {-5, 7}};
            g.DrawPolygon(&p, outline, 5);
            g.DrawLine(&p, -1, -3, 5, 3);
            g.DrawLine(&p, 5, -3, -1, 3);
        }
    }
    auto oldFont = SelectObject(dc, key                                  ? digits
                                    : id == 11 || id == 103 || id == 104 ? small
                                                                         : textFont);
    SetTextColor(dc, fg);
    SetBkMode(dc, TRANSPARENT);
    if (id != 101)
        DrawText(dc, value(id).c_str(), -1, &r,
                 DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX |
                     (id == 11 || id == 103 || id == 104 ? DT_LEFT : DT_CENTER));
    if ((d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT)) {
        InflateRect(&r, -px(5), -px(4));
        DrawFocusRect(dc, &r);
    }
    BitBlt(d.hDC, 0, 0, w, h, dc, 0, 0, SRCCOPY);
    SelectObject(dc, oldFont);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
}
} // namespace ui
