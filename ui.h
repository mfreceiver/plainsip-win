#pragma once
#include <objidl.h>
#include <gdiplus.h>

namespace ui {
constexpr COLORREF ink = RGB(27, 49, 65), teal = RGB(0, 122, 105), soft = RGB(94, 112, 127),
                   pale = RGB(240, 244, 247), mint = RGB(220, 246, 239), red = RGB(199, 54, 65),
                   white = RGB(255, 255, 255);
HFONT digits, numberFont, textFont, small;
unsigned input, output;
bool recordingDot = false;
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
bool silenced(int id) {
    return (id == 103 && sip::muted) || (id == 104 && sip::speakerMuted);
}
wstring caption(HWND h) {
    wstring s(GetWindowTextLength(h) + 1, 0);
    s.resize(GetWindowText(h, s.data(), s.size()));
    return s;
}
void updateMeters() {
    unsigned mic = 0, speaker = 0;
    // Sound device port 0 receives the speaker mix and supplies microphone samples.
    if (sip::slot >= 0 && pjsua_conf_get_signal_level(0, &speaker, &mic) != PJ_SUCCESS)
        mic = speaker = 0;
    auto update = [](int id, unsigned &level, unsigned sample) {
        unsigned next =
            sip::slot < 0 || silenced(id) ? 0 : max(sample, level > 18 ? level - 18 : 0u);
        if (next != level) {
            level = next;
            InvalidateRect(item(id), nullptr, FALSE);
        }
    };
    update(103, input, mic);
    update(104, output, speaker);
}
int px(int n) {
    return MulDiv(n, GetDpiForWindow(win), 96);
}
int actionWidth() {
    return px(39);
}
void icon(HDC dc, int id, int x, int y, COLORREF color) {
    using namespace Gdiplus;
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.TranslateTransform(float(x), float(y));
    g.ScaleTransform(GetDpiForWindow(win) / 96.f, GetDpiForWindow(win) / 96.f);
    Color c;
    c.SetFromCOLORREF(color);
    Pen p(c, 1.65f);
    p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    p.SetLineJoin(LineJoinRound);
    if (silenced(id))
        g.DrawLine(&p, -8, -8, 8, 8);
    switch (id) {
    case 20:
        g.DrawLine(&p, 6, 0, -6, 0);
        g.DrawLine(&p, -6, 0, 0, -6);
        g.DrawLine(&p, -6, 0, 0, 6);
        break;
    case 22:
        g.DrawArc(&p, -9, -9, 18, 18, 210, 300);
        g.DrawLine(&p, -9, -9, -9, -3);
        g.DrawLine(&p, -9, -3, -4, -3);
        g.DrawLine(&p, 0, -5, 0, 0);
        g.DrawLine(&p, 0, 0, 4, 2);
        break;
    case 123: {
        Point bolt[] = {{2, -10}, {-8, 1}, {-1, 1}, {-3, 10}, {8, -2}, {1, -2}};
        SolidBrush fill(c);
        g.FillPolygon(&fill, bolt, 6);
        g.DrawPolygon(&p, bolt, 6);
        break;
    }
    case 24: {
        if (!pinned)
            g.RotateTransform(38);
        Point pin[] = {{-5, -7}, {5, -7}, {4, -6}, {4, -1}, {6, 2}, {-6, 2}, {-4, -1}, {-4, -6}};
        g.DrawPolygon(&p, pin, 8);
        g.DrawLine(&p, 0, 2, 0, 8);
        break;
    }
    case 25:
        g.DrawLine(&p, -6, 2, 6, 2);
        break;
    case 503:
        g.DrawLine(&p, -5, -5, 5, 5);
        g.DrawLine(&p, -5, 5, 5, -5);
        break;
    case 103:
        g.DrawArc(&p, -3, -8, 6, 6, 180, 180);
        g.DrawLine(&p, -3, -5, -3, 0);
        g.DrawLine(&p, 3, -5, 3, 0);
        g.DrawArc(&p, -3, -3, 6, 6, 0, 180);
        g.DrawArc(&p, -6, -6, 12, 12, 0, 180);
        g.DrawLine(&p, 0, 6, 0, 8);
        break;
    case 104: {
        Point speaker[] = {{-8, -3}, {-5, -3}, {0, -7}, {0, 7}, {-5, 3}, {-8, 3}};
        g.DrawPolygon(&p, speaker, 6);
        g.DrawArc(&p, -2, -5, 7, 10, -50, 100);
        g.DrawArc(&p, -5, -8, 14, 16, -48, 96);
        break;
    }
    case 301: {
        Point phone[] = {{-8, -7}, {-4, -8}, {-2, -3}, {-4, -1}, {0, 4}, {3, 2}, {8, 4}, {7, 8}};
        g.DrawLines(&p, phone, 8);
        g.DrawBezier(&p, 7, 8, 0, 9, -9, 0, -8, -7);
        break;
    }
    case 305: {
        g.DrawRectangle(&p, -6, -8, 12, 16);
        for (int y = -4; y <= 4; y += 4)
            g.DrawLine(&p, -3, y, 3, y);
        break;
    }
    case 304: {
        Point folder[] = {{-9, 6}, {-9, -7}, {-3, -7}, {0, -4}, {8, -4}, {8, 6}};
        g.DrawPolygon(&p, folder, 6);
        g.DrawLine(&p, -9, -2, 8, -2);
        break;
    }
    }
}
void drawRow(const DRAWITEMSTRUCT &d) {
    if (d.itemID >= history.size())
        return;
    auto &row = history[d.itemID];
    auto parts = split(row, L'\t');
    if (parts.size() < 2)
        return;
    HDC dc = d.hDC;
    int saved = SaveDC(dc);
    RECT r = d.rcItem;
    int y = (r.top + r.bottom) / 2, step = actionWidth();
    SetDCBrushColor(dc, d.itemState & ODS_SELECTED ? mint : white);
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ink);
    SelectObject(dc, textFont);
    bool audio = !audioFor(row).empty(), note = !noteFor(row).empty();
    RECT line{r.left + px(9), r.top + px(4), r.right - (1 + audio + note) * step, y};
    DrawText(dc, parts[1].c_str(), -1, &line, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    line.top = y;
    line.bottom = r.bottom - px(4);
    SelectObject(dc, small);
    SetTextColor(dc, soft);
    DrawText(dc, parts[0].c_str(), -1, &line, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    if (audio)
        icon(dc, 304, r.right - 3 * step / 2, y, soft);
    if (note)
        icon(dc, 305, r.right - (audio ? 5 : 3) * step / 2, y, teal);
    if (phone::validDial(parts[1]))
        icon(dc, 301, r.right - step / 2, y, teal);
    r.top = r.bottom - 1;
    SetDCBrushColor(dc, pale);
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
    RestoreDC(dc, saved);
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
    bool key = id >= 110 && id <= 121;
    bool primary = id == 122 || id == 124 || id == 130 || id == 301 || id == 412 || id == 502;
    bool link = id >= 512 && id <= 514, muted = id == 511 || (id >= 520 && id <= 522);
    bool disabled = d.itemState & ODS_DISABLED;
    bool active = silenced(id);
    COLORREF fg = key ? ink : teal, bg = key ? pale : white;
    if (id == 22 || id == 415 || id == 418 || (id == 24 && pinned))
        bg = mint;
    if (id == 25 || id == 503 || muted || (id == 24 && !pinned))
        fg = soft;
    if (id == 510)
        fg = ink;
    if (id == 127 || id == 123 || id == 302 || id == 413)
        bg = mint;
    if (primary) {
        bg = id == 124 ? red : teal;
        fg = white;
    }
    if (active) {
        bg = RGB(255, 232, 233);
        fg = red;
    }
    if (disabled && !active) {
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
            g.TranslateTransform(float(w / 2), float(h / 2));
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
        } else if (id == 11) {
            fg = registration == 200 ? teal : registration >= 300 ? red : soft;
            SolidBrush b(color(registration < 0 ? RGB(155, 169, 179) : fg));
            r.left = px(12);
            g.FillEllipse(&b, int(r.left) - px(12), h / 2 - px(3), px(7), px(7));
        } else if (id == 103 || id == 104) {
            unsigned level = id == 103 ? input : output;
            int x = px(26), span = w - x;
            for (int i = 0; i < 18; i++) {
                SolidBrush b(color(i * 255 < int(level * 18) ? (id == 103 ? red : RGB(0, 100, 58))
                                                             : RGB(220, 229, 233)));
                g.FillRectangle(&b, x + i * span / 18, h / 2 - px(4), max(1, span / 18 - px(2)), px(8));
            }
            fg = active ? red : disabled ? soft : teal;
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
    auto text = caption(d.hwndItem);
    auto oldFont = SelectObject(dc, key                                      ? digits
                                    : id == 11 || id == 102 || link || muted ? small
                                                                             : textFont);
    SetTextColor(dc, fg);
    SetBkMode(dc, TRANSPARENT);
    if (id == 102) {
        SetTextColor(dc, soft);
        if (recordingDot && sip::recorder >= 0) {
            SIZE size{};
            GetTextExtentPoint32(dc, text.c_str(), int(text.size()), &size);
            Graphics g(dc);
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            SolidBrush dot(color(RGB(232, 47, 60)));
            g.FillEllipse(&dot, int((w - size.cx) / 2) - px(14), h / 2 - px(4), px(8), px(8));
        }
    }
    if (id == 10 || id == 500) {
        DrawIconEx(dc, px(2), (h - px(22)) / 2, tray.hIcon, px(22), px(22), 0, nullptr, DI_NORMAL);
        r.left = px(32);
        SetTextColor(dc, ink);
    }
    if (id == 20) {
        icon(dc, id, px(13), h / 2, teal);
        r.left = px(29);
    }
    if (id == 103 || id == 104)
        icon(dc, id, px(10), h / 2, fg);
    else if (id == 22 || id == 24 || id == 25 || id == 123 || id == 503)
        icon(dc, id, w / 2, h / 2, fg);
    else if (id != 101 && id != 122) {
        // Panel text hangs from the left edge like the main window's title and status.
        bool left = id == 10 || id == 500 || id == 11 || id == 20 || id == 510 || link || muted;
        DrawText(dc, text.c_str(), -1, &r,
                 DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | (left ? DT_LEFT : DT_CENTER));
        if (link) {
            SIZE size{};
            GetTextExtentPoint32(dc, text.c_str(), int(text.size()), &size);
            int bottom = (h + size.cy) / 2 - px(1);
            RECT line{r.left, bottom, r.left + size.cx, bottom + 1};
            SetDCBrushColor(dc, teal);
            FillRect(dc, &line, (HBRUSH)GetStockObject(DC_BRUSH));
        }
    }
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
