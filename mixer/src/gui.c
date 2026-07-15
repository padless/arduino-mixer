#include "gui.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include "arduino.h"
#include "debug_log.h"
#include "gui_icons.h"

#pragma comment(lib, "msimg32.lib")

#define SC(v) (((v) * 115 + 50) / 100)
#define PICKER_ROW_H   SC(36)
#define PICKER_ICON_SZ SC(32)
#define PICKER_ICON_PAD SC(10)
#define PICKER_TEXT_PAD (PICKER_ICON_PAD + PICKER_ICON_SZ + SC(10))
#define PICKER_MAX_VIS 10
#define MOD_RADIUS     SC(12)
#define PANEL_H        SC(32)
#define PICKER_H       SC(42)

static COLORREF lerp_rgb(COLORREF a, COLORREF b, float t)
{
    int r = (int)(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t);
    int g = (int)(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t);
    int bl = (int)(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t);
    if (r < 0) r = 0; if (r > 255) r = 255;
    if (g < 0) g = 0; if (g > 255) g = 255;
    if (bl < 0) bl = 0; if (bl > 255) bl = 255;
    return RGB(r, g, bl);
}

static void fill_round_rect(HDC hdc, const RECT *rc, int radius, COLORREF fill)
{
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_NULL, 0, fill);
    HBRUSH old_br = (HBRUSH)SelectObject(hdc, brush);
    HPEN old_pn = (HPEN)SelectObject(hdc, pen);
    RoundRect(hdc, rc->left, rc->top, rc->right, rc->bottom, radius, radius);
    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pn);
    DeleteObject(brush);
    DeleteObject(pen);
}

static void stroke_round_rect(HDC hdc, const RECT *rc, int radius, COLORREF border)
{
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HBRUSH null_br = (HBRUSH)GetStockObject(NULL_BRUSH);
    HPEN old_pn = (HPEN)SelectObject(hdc, pen);
    HBRUSH old_br = (HBRUSH)SelectObject(hdc, null_br);
    RoundRect(hdc, rc->left, rc->top, rc->right, rc->bottom, radius, radius);
    SelectObject(hdc, old_pn);
    SelectObject(hdc, old_br);
    DeleteObject(pen);
}

static void fill_gradient_v(HDC hdc, const RECT *rc, COLORREF top, COLORREF bottom)
{
    TRIVERTEX vert[2];
    GRADIENT_RECT grect;

    vert[0].x = rc->left;
    vert[0].y = rc->top;
    vert[0].Red = (COLOR16)(GetRValue(top) << 8);
    vert[0].Green = (COLOR16)(GetGValue(top) << 8);
    vert[0].Blue = (COLOR16)(GetBValue(top) << 8);
    vert[0].Alpha = 0;
    vert[1].x = rc->right;
    vert[1].y = rc->bottom;
    vert[1].Red = (COLOR16)(GetRValue(bottom) << 8);
    vert[1].Green = (COLOR16)(GetGValue(bottom) << 8);
    vert[1].Blue = (COLOR16)(GetBValue(bottom) << 8);
    vert[1].Alpha = 0;
    grect.UpperLeft = 0;
    grect.LowerRight = 1;
    GradientFill(hdc, vert, 2, &grect, 1, GRADIENT_FILL_RECT_V);
}

static COLORREF vu_segment_color(float pos)
{
    if (pos >= 0.92f) return CLR_METER_RED;
    if (pos >= 0.78f) return CLR_METER_ORG;
    if (pos >= 0.58f) return CLR_METER_YEL;
    return CLR_METER_GREEN;
}

static float db_to_volume(int db)
{
    if (db <= -60) return 0.001f;
    if (db >= 0) return 1.0f;
    {
        double v = pow(10.0, db / 20.0);
        return (float)v;
    }
}

static void draw_bg_gradient(HDC hdc, const RECT *client)
{
    TRIVERTEX vert[3];
    GRADIENT_RECT grect[2];
    int mid_y = client->top + (client->bottom - client->top) / 2;

    vert[0].x = client->left;
    vert[0].y = client->top;
    vert[0].Red = (COLOR16)(GetRValue(CLR_BG_TOP) << 8);
    vert[0].Green = (COLOR16)(GetGValue(CLR_BG_TOP) << 8);
    vert[0].Blue = (COLOR16)(GetBValue(CLR_BG_TOP) << 8);
    vert[0].Alpha = 0;

    vert[1].x = client->right;
    vert[1].y = mid_y;
    vert[1].Red = (COLOR16)(GetRValue(CLR_BG_MID) << 8);
    vert[1].Green = (COLOR16)(GetGValue(CLR_BG_MID) << 8);
    vert[1].Blue = (COLOR16)(GetBValue(CLR_BG_MID) << 8);
    vert[1].Alpha = 0;

    vert[2].x = client->right;
    vert[2].y = client->bottom;
    vert[2].Red = (COLOR16)(GetRValue(CLR_BG_BOTTOM) << 8);
    vert[2].Green = (COLOR16)(GetGValue(CLR_BG_BOTTOM) << 8);
    vert[2].Blue = (COLOR16)(GetBValue(CLR_BG_BOTTOM) << 8);
    vert[2].Alpha = 0;

    grect[0].UpperLeft = 0;
    grect[0].LowerRight = 1;
    grect[1].UpperLeft = 1;
    grect[1].LowerRight = 2;
    GradientFill(hdc, vert, 3, grect, 2, GRADIENT_FILL_RECT_V);
}

static void draw_subtle_noise(HDC hdc, const RECT *rc)
{
    int x, y, n;
    for (y = rc->top; y < rc->bottom; y += 2) {
        for (x = rc->left; x < rc->right; x += 2) {
            n = (x * 73856093) ^ (y * 19349663);
            if ((n & 0xFF) < 5) {
                int v = 12 + (n & 7);
                SetPixel(hdc, x, y, RGB(v, v + 1, v + 2));
            }
        }
    }
}

static void draw_channels_glow(HDC hdc, const RECT *zone)
{
    int cx = (zone->left + zone->right) / 2;
    int cy = (zone->top + zone->bottom) / 2;
    int rx = (zone->right - zone->left) / 2 + SC(40);
    int ry = (zone->bottom - zone->top) / 2 + SC(20);
    int i;
    COLORREF colors[] = {
        RGB(16, 20, 30), RGB(15, 19, 28), RGB(14, 17, 26)
    };

    for (i = 0; i < 3; i++) {
        RECT ell;
        int spread = SC(30 + i * 18);
        SetRect(&ell, cx - rx - spread, cy - ry - spread / 2,
                cx + rx + spread, cy + ry + spread / 2);
        fill_round_rect(hdc, &ell, (ell.bottom - ell.top) / 2, colors[i]);
    }
}

static void draw_module_shell(HDC hdc, const RECT *outer, int is_master, int monitoring)
{
    RECT shadow, inner, highlight;
    COLORREF outer_c = is_master ? CLR_MOD_MASTER : CLR_MOD_OUTER;
    COLORREF inner_c = is_master ? RGB(20, 17, 30) : CLR_MOD_INNER;

    shadow = *outer;
    OffsetRect(&shadow, 0, SC(4));
    fill_round_rect(hdc, &shadow, MOD_RADIUS, RGB(4, 5, 8));
    fill_round_rect(hdc, outer, MOD_RADIUS, outer_c);

    inner = *outer;
    InflateRect(&inner, -SC(2), -SC(2));
    fill_round_rect(hdc, &inner, MOD_RADIUS - 2, inner_c);

    highlight = inner;
    highlight.bottom = highlight.top + SC(14);
    fill_gradient_v(hdc, &highlight, RGB(38, 44, 56), inner_c);

    if (is_master) {
        RECT glow = *outer;
        InflateRect(&glow, SC(3), SC(2));
        stroke_round_rect(hdc, &glow, MOD_RADIUS + 2, RGB(80, 50, 140));
        stroke_round_rect(hdc, outer, MOD_RADIUS, RGB(120, 80, 200));
    } else if (monitoring) {
        stroke_round_rect(hdc, outer, MOD_RADIUS, CLR_ACCENT);
    } else {
        stroke_round_rect(hdc, outer, MOD_RADIUS, CLR_BORDER_SOFT);
    }
}

static void draw_metal_panel(HDC hdc, const RECT *panel, const char *label,
                             HFONT font, int is_master)
{
    RECT hi, lo, text_rc;

    fill_gradient_v(hdc, panel, CLR_METAL_HI, CLR_METAL_LO);
    hi = *panel;
    hi.bottom = hi.top + 2;
    fill_round_rect(hdc, &hi, 2, RGB(58, 64, 78));
    lo = *panel;
    lo.top = lo.bottom - 1;
    fill_round_rect(hdc, &lo, 1, RGB(14, 16, 22));

    text_rc = *panel;
    text_rc.left += SC(10);
    text_rc.right -= SC(10);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, is_master ? CLR_ACCENT2 : CLR_TEXT);
    SelectObject(hdc, font);
    DrawTextA(hdc, label, -1, &text_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}


static void draw_db_scale(HDC hdc, const RECT *track, HFONT font)
{
    static const int marks[] = { 0, -10, -20, -40, -60 };
    static const char *labels[] = { "0", "-10", "-20", "-40", "-60" };
    int i, y;
    RECT scale;
    char buf[8];

    scale = *track;
    scale.left = track->right + SC(2);
    scale.right = scale.left + SC(22);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, CLR_TEXT_MUTED);
    SelectObject(hdc, font);

    for (i = 0; i < 5; i++) {
        float vol = db_to_volume(marks[i]);
        y = gui_volume_to_y(track, vol);
        {
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(38, 44, 56));
            HPEN old = (HPEN)SelectObject(hdc, pen);
            MoveToEx(hdc, track->right - SC(3), y, NULL);
            LineTo(hdc, track->right, y);
            SelectObject(hdc, old);
            DeleteObject(pen);
        }
        SetRect(&scale, track->right + SC(3), y - SC(6),
                track->right + SC(26), y + SC(6));
        snprintf(buf, sizeof(buf), "%s", labels[i]);
        DrawTextA(hdc, buf, -1, &scale, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}

int gui_count_active_channels(const MixerApp *app)
{
    int i, n = 0;
    if (!app) return 0;
    for (i = 0; i < NUM_CHANNELS; i++) {
        if (gui_channel_is_bound(&app->channels[i]))
            n++;
    }
    return n;
}

void gui_tick_fps(MixerApp *app)
{
    DWORD now;
    if (!app) return;
    app->status_fps_frames++;
    now = GetTickCount();
    if (now - app->status_fps_last >= 1000) {
        app->status_fps = app->status_fps_frames;
        app->status_fps_frames = 0;
        app->status_fps_last = now;
    }
}

int gui_physical_for_logical(const MixerApp *app, int logical)
{
    int i;

    if (!app || logical < 0 || logical >= NUM_LOGICAL)
        return -1;

    if (logical == LOGICAL_MASTER)
        return app->master.physical_slider;

    if (logical >= 0 && logical < NUM_CHANNELS)
        return app->channels[logical].physical_slider;

    for (i = 0; i < NUM_PHYSICAL; i++) {
        if (app->logical_for_physical[i] == logical)
            return i;
    }
    return -1;
}

void gui_cancel_assign(MixerApp *app)
{
    if (!app || app->assign_target < 0)
        return;
    app->assign_target = -1;
    arduino_send_assign(0);
}

int gui_channel_is_bound(const Channel *ch)
{
    return ch && ch->process_name[0] != '\0';
}

void gui_close_picker(MixerApp *app)
{
    app->picker_open_ch = -1;
    app->picker_hover_item = -1;
    SetRectEmpty(&app->picker_popup_rect);
}

void gui_open_picker(MixerApp *app, int channel)
{
    int item_count, popup_h, popup_w, total_items;
    RECT pr;

    if (channel < 0 || channel >= NUM_CHANNELS)
        return;

    if (app->picker_open_ch != channel)
        app->picker_scroll = 0;
    app->picker_open_ch = channel;
    app->picker_hover_item = -1;
    pr = app->channels[channel].picker_rect;
    total_items = app->session_count + 1;
    item_count = total_items;
    if (item_count > PICKER_MAX_VIS)
        item_count = PICKER_MAX_VIS;
    popup_w = pr.right - pr.left;
    popup_h = item_count * PICKER_ROW_H + 8;
    SetRect(&app->picker_popup_rect, pr.left, pr.bottom + 4,
            pr.left + popup_w, pr.bottom + 4 + popup_h);
}

void gui_update_meter(MixerApp *app, int channel, float peak)
{
    Channel *ch;

    if (!app || channel < 0 || channel >= NUM_CHANNELS)
        return;
    ch = &app->channels[channel];
    if (!gui_channel_is_bound(ch)) {
        ch->meter_level = 0.0f;
        ch->meter_peak = 0.0f;
        return;
    }
    if (peak > ch->meter_level)
        ch->meter_level = peak;
    else
        ch->meter_level *= 0.84f;
    if (ch->meter_level < 0.008f)
        ch->meter_level = 0.0f;

    if (peak > ch->meter_peak)
        ch->meter_peak = peak;
    else
        ch->meter_peak *= 0.96f;
    if (ch->meter_peak < 0.008f)
        ch->meter_peak = 0.0f;
}

void gui_update_master_meter(MixerApp *app, float peak)
{
    if (!app)
        return;
    if (peak > app->master.meter_level)
        app->master.meter_level = peak;
    else
        app->master.meter_level *= 0.84f;
    if (app->master.meter_level < 0.008f)
        app->master.meter_level = 0.0f;

    if (peak > app->master.meter_peak)
        app->master.meter_peak = peak;
    else
        app->master.meter_peak *= 0.96f;
    if (app->master.meter_peak < 0.008f)
        app->master.meter_peak = 0.0f;
}

COLORREF gui_led_state_color(int state)
{
    switch (state) {
    case LED_STATE_ORANGE:      return CLR_METER_ORG;
    case LED_STATE_GREEN:       return CLR_METER_GREEN;
    case LED_STATE_RED:         return CLR_MUTE_ON;
    case LED_STATE_CYAN:        return CLR_ACCENT;
    case LED_STATE_MONITOR_DIM: return RGB(50, 18, 18);
    case LED_STATE_PURPLE:      return CLR_ACCENT2;
    case LED_STATE_BLUE:        return RGB(80, 160, 255);
    default:                    return RGB(40, 44, 54);
    }
}

int gui_phys_is_unassigned(const MixerApp *app, int phys)
{
    int logical;

    if (!app || phys < 0 || phys >= NUM_PHYSICAL)
        return 0;

    logical = app->logical_for_physical[phys];
    if (logical < 0)
        return 1;
    if (logical == LOGICAL_MASTER)
        return 0;
    if (logical >= 0 && logical < NUM_CHANNELS)
        return !gui_channel_is_bound(&app->channels[logical]);
    return 1;
}

int gui_phys_display_led(const MixerApp *app, int phys)
{
    int st;

    if (!app || phys < 0 || phys >= NUM_PHYSICAL)
        return LED_STATE_OFF;

    if (gui_phys_is_unassigned(app, phys))
        return LED_STATE_ORANGE;

    st = app->phys_led[phys];
    if (st == LED_STATE_OFF || st == LED_STATE_ORANGE)
        return LED_STATE_GREEN;
    return st;
}

void gui_apply_phys_led(MixerApp *app)
{
    int ch, phys, logical;

    if (!app)
        return;

    for (ch = 0; ch < NUM_CHANNELS; ch++)
        app->channels[ch].monitoring = 0;

    for (phys = 0; phys < NUM_PHYSICAL; phys++) {
        if (app->phys_led[phys] != LED_STATE_CYAN)
            continue;
        logical = app->logical_for_physical[phys];
        if (logical >= 0 && logical < NUM_CHANNELS)
            app->channels[logical].monitoring = 1;
    }
}

static void draw_led_lamp(HDC hdc, const RECT *rc, COLORREF color)
{
    RECT lamp, layer;
    HRGN clip;
    TRIVERTEX vert[2];
    GRADIENT_RECT grect;
    int cy = (rc->top + rc->bottom) / 2;
    int sz = SC(10);
    int rad = sz / 2;
    COLORREF glow_far, glow_near, core_hi, core_lo;
    COLORREF off = RGB(40, 44, 54);

    SetRect(&lamp, rc->left + SC(10), cy - sz / 2, rc->left + SC(10) + sz, cy + sz / 2);

    if (color == off) {
        fill_round_rect(hdc, &lamp, rad, RGB(28, 32, 40));
        return;
    }

    glow_far = lerp_rgb(color, RGB(0, 0, 0), 0.78f);
    glow_near = lerp_rgb(color, RGB(0, 0, 0), 0.55f);
    core_hi = lerp_rgb(color, RGB(255, 255, 255), 0.42f);
    core_lo = lerp_rgb(color, RGB(0, 0, 0), 0.18f);

    SetRect(&layer, lamp.left - SC(4), lamp.top - SC(4), lamp.right + SC(4), lamp.bottom + SC(4));
    fill_round_rect(hdc, &layer, rad + SC(4), glow_far);
    SetRect(&layer, lamp.left - SC(2), lamp.top - SC(2), lamp.right + SC(2), lamp.bottom + SC(2));
    fill_round_rect(hdc, &layer, rad + SC(2), glow_near);

    clip = CreateRoundRectRgn(lamp.left, lamp.top, lamp.right, lamp.bottom, rad * 2, rad * 2);
    SelectClipRgn(hdc, clip);
    vert[0].x = lamp.left;
    vert[0].y = lamp.top;
    vert[0].Red = (COLOR16)(GetRValue(core_hi) << 8);
    vert[0].Green = (COLOR16)(GetGValue(core_hi) << 8);
    vert[0].Blue = (COLOR16)(GetBValue(core_hi) << 8);
    vert[0].Alpha = 0;
    vert[1].x = lamp.right;
    vert[1].y = lamp.bottom;
    vert[1].Red = (COLOR16)(GetRValue(core_lo) << 8);
    vert[1].Green = (COLOR16)(GetGValue(core_lo) << 8);
    vert[1].Blue = (COLOR16)(GetBValue(core_lo) << 8);
    vert[1].Alpha = 0;
    grect.UpperLeft = 0;
    grect.LowerRight = 1;
    GradientFill(hdc, vert, 2, &grect, 1, GRADIENT_FILL_RECT_V);
    SelectClipRgn(hdc, NULL);
    DeleteObject(clip);
}

void gui_layout(MixerApp *app, int width, int height)
{
    int i;
    int margin = SC(16);
    int master_w = SC(MASTER_STRIP_W);
    int channels_left = margin + master_w + SC(MASTER_GAP);
    int total_gap = app->strip_gap * (NUM_CHANNELS - 1);
    int avail = width - channels_left - margin - total_gap;
    int top = app->header_h + SC(12);
    int bottom = height - app->footer_h - SC(8);
    int mute_h = SC(30);
    int assign_h = SC(24);
    int cols_top, cols_bottom;
    int master_inner_l, master_inner_r, master_meter_w, master_fader_l;

    app->strip_w = avail / NUM_CHANNELS;
    if (app->strip_w < SC(100))
        app->strip_w = SC(100);

    cols_top = top + PANEL_H + PICKER_H + SC(10);
    cols_bottom = bottom - mute_h - assign_h - SC(20);

    master_inner_l = margin + SC(10);
    master_inner_r = margin + master_w - SC(10);
    master_meter_w = SC(18);
    master_fader_l = master_inner_l + master_meter_w + SC(10);

    SetRect(&app->master.strip_rect, margin, top, margin + master_w, bottom);
    SetRect(&app->master.meter_rect, master_inner_l, cols_top,
            master_inner_l + master_meter_w, cols_bottom);
    SetRect(&app->master.fader_rect, master_fader_l, cols_top,
            master_inner_r - SC(24), cols_bottom);
    SetRect(&app->master.assign_rect, master_inner_l, cols_bottom + SC(8),
            master_inner_r, cols_bottom + SC(8) + assign_h);
    SetRect(&app->master.mute_rect, master_inner_l, cols_bottom + assign_h + SC(10),
            master_inner_r, cols_bottom + assign_h + SC(10) + mute_h);

    for (i = 0; i < NUM_CHANNELS; i++) {
        int x = channels_left + i * (app->strip_w + app->strip_gap);
        int inner_l = x + SC(8);
        int inner_r = x + app->strip_w - SC(8);
        int meter_w = SC(16);
        int gap = SC(10);
        int fader_l = inner_l + meter_w + gap;

        SetRect(&app->channels[i].strip_rect, x, top, x + app->strip_w, bottom);
        SetRect(&app->channels[i].picker_rect, inner_l, top + PANEL_H + SC(4),
                inner_r, top + PANEL_H + SC(4) + PICKER_H);
        SetRect(&app->channels[i].meter_rect, inner_l, cols_top,
                inner_l + meter_w, cols_bottom);
        SetRect(&app->channels[i].fader_rect, fader_l, cols_top,
                inner_r - SC(24), cols_bottom);
        SetRect(&app->channels[i].assign_rect, inner_l, cols_bottom + SC(8),
                inner_r, cols_bottom + SC(8) + assign_h);
        SetRect(&app->channels[i].mute_rect, inner_l, cols_bottom + assign_h + SC(10),
                inner_r, cols_bottom + assign_h + SC(10) + mute_h);
    }

    if (app->picker_open_ch >= 0)
        gui_open_picker(app, app->picker_open_ch);
}

static void draw_header(HDC hdc, MixerApp *app, const RECT *client)
{
    RECT bar, title_rc, status_col, line1, line2, line3;
    char buf1[64], buf2[64], buf3[64];
    int active;

    SetRect(&bar, client->left, client->top, client->right, client->top + app->header_h);
    fill_gradient_v(hdc, &bar, CLR_METAL_LO, CLR_BG_MID);
    line1 = bar;
    line1.top = bar.bottom - 1;
    line1.bottom = bar.bottom;
    fill_round_rect(hdc, &line1, 0, CLR_BORDER_SOFT);

    SetRect(&title_rc, bar.left + SC(20), bar.top + SC(14),
            bar.left + SC(220), bar.top + SC(36));
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, CLR_TEXT);
    SelectObject(hdc, app->font_brand);
    DrawTextA(hdc, "ARDUINO MIXER", -1, &title_rc, DT_LEFT | DT_SINGLELINE);

    SetRect(&title_rc, title_rc.left, title_rc.bottom + SC(2),
            title_rc.left + SC(180), title_rc.bottom + SC(16));
    SetTextColor(hdc, CLR_TEXT_MUTED);
    SelectObject(hdc, app->font_subtitle);
    DrawTextA(hdc, "Hardware Audio Controller", -1, &title_rc, DT_LEFT | DT_SINGLELINE);

    active = gui_count_active_channels(app);
    SetRect(&status_col, bar.right - SC(220), bar.top + SC(12),
            bar.right - SC(20), bar.bottom - SC(10));

    SelectObject(hdc, app->font_small);
    if (app->conn_ok) {
        snprintf(buf1, sizeof(buf1), "Connected  %s", app->conn_port);
        SetTextColor(hdc, CLR_METER_GREEN);
    } else {
        snprintf(buf1, sizeof(buf1), "Not connected");
        SetTextColor(hdc, CLR_TEXT_MUTED);
    }
    DrawTextA(hdc, buf1, -1, &status_col, DT_RIGHT | DT_TOP | DT_SINGLELINE);

    line2 = status_col;
    line2.top += SC(18);
    line2.bottom = line2.top + SC(16);
    SetTextColor(hdc, CLR_TEXT_DIM);
    snprintf(buf2, sizeof(buf2), "%d FPS  |  Audio Engine", app->status_fps);
    DrawTextA(hdc, buf2, -1, &line2, DT_RIGHT | DT_TOP | DT_SINGLELINE);

    line3 = status_col;
    line3.top += SC(34);
    line3.bottom = line3.top + SC(16);
    SetTextColor(hdc, CLR_TEXT_MUTED);
    snprintf(buf3, sizeof(buf3), "%d Channels Active", active);
    DrawTextA(hdc, buf3, -1, &line3, DT_RIGHT | DT_TOP | DT_SINGLELINE);
}

static void draw_footer(HDC hdc, MixerApp *app, const RECT *client)
{
    RECT footer;

    (void)app;
    SetRect(&footer, client->left, client->bottom - app->footer_h,
            client->right, client->bottom);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(48, 52, 62));
    SelectObject(hdc, app->font_subtitle);
    DrawTextA(hdc, "Per-channel fader control  |  Hardware assign via slider buttons",
              -1, &footer, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void draw_icon_label(HDC hdc, HFONT font, const RECT *row, HICON icon,
                            const char *text, COLORREF color, int icon_sz)
{
    RECT text_rc = *row;
    int icon_y;

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, color);
    SelectObject(hdc, font);

    if (icon) {
        icon_y = row->top + ((row->bottom - row->top) - icon_sz) / 2;
        gui_icons_draw(hdc, row->left + PICKER_ICON_PAD, icon_y, icon_sz, icon);
        text_rc.left = row->left + PICKER_ICON_PAD + icon_sz + SC(8);
    } else {
        text_rc.left = row->left + PICKER_ICON_PAD;
    }

    DrawTextA(hdc, text, -1, &text_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void draw_vu_meter(HDC hdc, const RECT *track, float level, float peak_hold,
                          int active, int is_master)
{
    int h, seg_h = 2, gap = 1, y, segs, lit_segs, peak_seg;
    RECT inner, seg, well;

    well = *track;
    InflateRect(&well, SC(1), SC(1));
    fill_round_rect(hdc, &well, 4, RGB(4, 5, 8));
    fill_round_rect(hdc, track, 4, active ? CLR_FADER_TRACK : CLR_DISABLED);
    inner = *track;
    InflateRect(&inner, -SC(2), -SC(3));
    fill_round_rect(hdc, &inner, 3, CLR_FADER_INSET);

    h = inner.bottom - inner.top;
    segs = h / (seg_h + gap);
    if (segs < 1)
        return;

    lit_segs = (int)(segs * level + 0.5f);
    peak_seg = (int)(segs * peak_hold + 0.5f);

    for (y = 0; y < segs; y++) {
        float pos = (float)(y + 1) / (float)segs;
        int idx = segs - 1 - y;
        COLORREF dim = RGB(10, 12, 18);
        SetRect(&seg, inner.left + 1, inner.top + idx * (seg_h + gap),
                inner.right - 1, inner.top + idx * (seg_h + gap) + seg_h);
        if (y < lit_segs) {
            COLORREF c = vu_segment_color(pos);
            COLORREF hi, glow;
            if (is_master && pos < 0.78f)
                c = lerp_rgb(c, CLR_ACCENT2, 0.3f);
            hi = lerp_rgb(c, RGB(255, 255, 255), 0.35f);
            glow = lerp_rgb(c, RGB(0, 0, 0), 0.4f);
            fill_round_rect(hdc, &seg, 1, glow);
            seg.bottom -= 1;
            fill_round_rect(hdc, &seg, 1, c);
            seg.bottom = seg.top + 1;
            fill_round_rect(hdc, &seg, 0, hi);
        } else {
            fill_round_rect(hdc, &seg, 1, dim);
        }
        if (peak_seg > 0 && y == peak_seg - 1 && peak_hold > 0.02f) {
            fill_round_rect(hdc, &seg, 1, RGB(255, 255, 255));
        }
    }
}

static void draw_fader_track(HDC hdc, const RECT *track, int active, int is_master, int dragging)
{
    RECT inset, slot, left_sh, right_sh;
    int i;
    COLORREF glow = is_master ? CLR_MASTER_GLOW : CLR_ACCENT_GLOW;

    if (dragging && active) {
        RECT glow_rc = *track;
        InflateRect(&glow_rc, SC(4), SC(3));
        stroke_round_rect(hdc, &glow_rc, SC(8), glow);
    }

    fill_round_rect(hdc, track, SC(8), active ? CLR_FADER_TRACK : CLR_DISABLED);
    inset = *track;
    InflateRect(&inset, -SC(3), -SC(4));
    fill_round_rect(hdc, &inset, SC(6), CLR_FADER_INSET);

    slot = inset;
    InflateRect(&slot, -SC(2), -SC(2));
    fill_gradient_v(hdc, &slot, RGB(2, 3, 5), RGB(8, 10, 14));

    left_sh = slot;
    left_sh.right = left_sh.left + 2;
    fill_round_rect(hdc, &left_sh, 1, RGB(0, 0, 0));
    right_sh = slot;
    right_sh.left = right_sh.right - 2;
    fill_round_rect(hdc, &right_sh, 1, RGB(22, 26, 34));

    for (i = 0; i <= 10; i++) {
        int y = slot.top + (slot.bottom - slot.top) * i / 10;
        HPEN pen = CreatePen(PS_SOLID, 1, i % 5 == 0 ? RGB(32, 38, 50) : RGB(18, 22, 30));
        HPEN old = (HPEN)SelectObject(hdc, pen);
        MoveToEx(hdc, slot.left + SC(3), y, NULL);
        LineTo(hdc, slot.right - SC(3), y);
        SelectObject(hdc, old);
        DeleteObject(pen);
    }
}

static void draw_fader_cap(HDC hdc, const RECT *cap, COLORREF base, COLORREF hi, int muted)
{
    HRGN clip;
    TRIVERTEX vert[3];
    GRADIENT_RECT grect[2];
    RECT shadow, edge;
    COLORREF top, mid, bot;

    if (muted)
        base = CLR_MUTE_ON;

    top = lerp_rgb(hi, RGB(255, 255, 255), 0.12f);
    mid = lerp_rgb(base, hi, 0.45f);
    bot = lerp_rgb(base, RGB(0, 0, 0), 0.22f);

    shadow = *cap;
    OffsetRect(&shadow, 0, SC(2));
    fill_round_rect(hdc, &shadow, SC(5), RGB(0, 0, 0));

    clip = CreateRoundRectRgn(cap->left, cap->top, cap->right, cap->bottom, SC(8), SC(8));
    SelectClipRgn(hdc, clip);

    vert[0].x = cap->left;
    vert[0].y = cap->top;
    vert[0].Red = (COLOR16)(GetRValue(top) << 8);
    vert[0].Green = (COLOR16)(GetGValue(top) << 8);
    vert[0].Blue = (COLOR16)(GetBValue(top) << 8);
    vert[0].Alpha = 0;

    vert[1].x = cap->right;
    vert[1].y = cap->top + (cap->bottom - cap->top) * 55 / 100;
    vert[1].Red = (COLOR16)(GetRValue(mid) << 8);
    vert[1].Green = (COLOR16)(GetGValue(mid) << 8);
    vert[1].Blue = (COLOR16)(GetBValue(mid) << 8);
    vert[1].Alpha = 0;

    vert[2].x = cap->right;
    vert[2].y = cap->bottom;
    vert[2].Red = (COLOR16)(GetRValue(bot) << 8);
    vert[2].Green = (COLOR16)(GetGValue(bot) << 8);
    vert[2].Blue = (COLOR16)(GetBValue(bot) << 8);
    vert[2].Alpha = 0;

    grect[0].UpperLeft = 0;
    grect[0].LowerRight = 1;
    grect[1].UpperLeft = 1;
    grect[1].LowerRight = 2;
    GradientFill(hdc, vert, 3, grect, 2, GRADIENT_FILL_RECT_V);

    SelectClipRgn(hdc, NULL);
    DeleteObject(clip);

    edge = *cap;
    edge.right = edge.left + SC(2);
    fill_round_rect(hdc, &edge, 1, lerp_rgb(hi, RGB(255, 255, 255), 0.25f));
}

static void draw_fader(HDC hdc, MixerApp *app, const RECT *track, float volume, int muted,
                       int bound, int dragging, int is_master)
{
    RECT cap;
    int cap_h = SC(26);
    int cap_y;

    draw_fader_track(hdc, track, bound, is_master, dragging);
    if (bound)
        draw_db_scale(hdc, track, app->font_value);

    if (!bound) {
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, CLR_TEXT_MUTED);
        SelectObject(hdc, app->font_value);
        DrawTextA(hdc, "---", -1, (RECT *)track, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    cap_y = gui_volume_to_y(track, volume) - cap_h / 2;
    if (cap_y < track->top + SC(2)) cap_y = track->top + SC(2);
    if (cap_y > track->bottom - cap_h - SC(2)) cap_y = track->bottom - cap_h - SC(2);
    SetRect(&cap, track->left + SC(2), cap_y, track->right - SC(2), cap_y + cap_h);

    if (is_master)
        draw_fader_cap(hdc, &cap, CLR_MASTER_CAP, RGB(200, 170, 255), muted);
    else
        draw_fader_cap(hdc, &cap, CLR_FADER_CAP, CLR_FADER_CAP_HI, muted);
}

static void draw_mute_button(HDC hdc, MixerApp *app, const RECT *rc, int bound,
                             int muted, int hover, int physical_slider)
{
    COLORREF fill = CLR_MUTE_OFF;
    const char *text = "MUTE";
    RECT text_rc = *rc;

    if (!bound) {
        fill = CLR_DISABLED;
    } else if (muted) {
        fill = CLR_MUTE_ON;
    } else if (hover) {
        fill = RGB(22, 26, 34);
    }

    fill_round_rect(hdc, rc, SC(6), fill);
    if (bound && muted) {
        RECT glow = *rc;
        InflateRect(&glow, SC(1), SC(1));
        stroke_round_rect(hdc, &glow, SC(7), RGB(255, 80, 80));
    } else {
        stroke_round_rect(hdc, rc, SC(6), CLR_BORDER_SOFT);
    }

    if (physical_slider >= 0 && physical_slider < NUM_PHYSICAL) {
        RECT lamp_rc = *rc;
        lamp_rc.right = rc->left + SC(28);
        draw_led_lamp(hdc, &lamp_rc,
                      gui_led_state_color(gui_phys_display_led(app, physical_slider)));
        text_rc.left = rc->left + SC(30);
    } else if (bound) {
        RECT dot;
        SetRect(&dot, rc->left + SC(10), rc->top + (rc->bottom - rc->top) / 2 - SC(4),
                rc->left + SC(18), rc->top + (rc->bottom - rc->top) / 2 + SC(4));
        fill_round_rect(hdc, &dot, SC(4), RGB(32, 36, 46));
        text_rc.left += SC(14);
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, bound ? (muted ? RGB(255, 230, 230) : CLR_TEXT_DIM) : CLR_TEXT_MUTED);
    SelectObject(hdc, app->font_small);
    if (bound && muted)
        text = "MUTED";
    DrawTextA(hdc, text, -1, &text_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void draw_assign_button(HDC hdc, MixerApp *app, const RECT *rc, int hover,
                               int active, int physical_slider, int is_master)
{
    COLORREF fill = CLR_ASSIGN;
    COLORREF accent = is_master ? CLR_ACCENT2 : CLR_ACCENT;
    char label[40];
    RECT text_rc = *rc;

    (void)physical_slider;

    if (active)
        fill = is_master ? CLR_ASSIGN_ACT : RGB(12, 32, 48);
    else if (hover)
        fill = RGB(22, 26, 36);

    fill_round_rect(hdc, rc, SC(5), fill);
    stroke_round_rect(hdc, rc, SC(5), active ? accent : CLR_BORDER_SOFT);
    if (active) {
        RECT glow = *rc;
        InflateRect(&glow, SC(2), SC(2));
        stroke_round_rect(hdc, &glow, SC(6), CLR_ACCENT_GLOW);
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, active ? CLR_ACCENT : CLR_TEXT_MUTED);
    SelectObject(hdc, app->font_small);
    if (active)
        snprintf(label, sizeof(label), "Press hardware slider...");
    else if (physical_slider >= 0)
        snprintf(label, sizeof(label), "Slider %d", physical_slider + 1);
    else
        snprintf(label, sizeof(label), "Assign");

    text_rc.left += SC(10);
    text_rc.right -= SC(10);
    DrawTextA(hdc, label, -1, &text_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void draw_picker(HDC hdc, MixerApp *app, int ch)
{
    Channel *c = &app->channels[ch];
    RECT rc = c->picker_rect;
    RECT icon_rc, title_rc, arrow_rc;
    COLORREF fill = c->hover_picker ? CLR_PICKER_HOVER : CLR_PICKER_CARD;
    const char *title = "Select source";
    HICON icon = NULL;
    int bound = gui_channel_is_bound(c);

    fill_round_rect(hdc, &rc, SC(8), fill);
    if (c->hover_picker) {
        RECT glow = rc;
        InflateRect(&glow, SC(1), SC(1));
        stroke_round_rect(hdc, &glow, SC(9), CLR_ACCENT_GLOW);
    }
    stroke_round_rect(hdc, &rc, SC(8), bound ? CLR_BORDER_SOFT : CLR_BORDER);

    arrow_rc = rc;
    arrow_rc.left = arrow_rc.right - SC(24);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, CLR_TEXT_MUTED);
    SelectObject(hdc, app->font_small);
    DrawTextA(hdc, "v", -1, &arrow_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    icon_rc = rc;
    icon_rc.left += PICKER_ICON_PAD;
    icon_rc.right = icon_rc.left + PICKER_ICON_SZ;
    icon_rc.top += (rc.bottom - rc.top - PICKER_ICON_SZ) / 2;
    icon_rc.bottom = icon_rc.top + PICKER_ICON_SZ;

    if (bound) {
        title = c->display_name[0] ? c->display_name : c->process_name;
        icon = gui_icons_get_channel(c);
    }

    if (icon)
        gui_icons_draw(hdc, icon_rc.left, icon_rc.top, PICKER_ICON_SZ, icon);
    else {
        fill_round_rect(hdc, &icon_rc, SC(6), RGB(24, 28, 38));
        SetTextColor(hdc, CLR_TEXT_MUTED);
        SelectObject(hdc, app->font_small);
        DrawTextA(hdc, "?", -1, &icon_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    title_rc = rc;
    title_rc.left = icon_rc.right + SC(10);
    title_rc.right = arrow_rc.left - SC(4);
    SetTextColor(hdc, bound ? CLR_TEXT : CLR_TEXT_DIM);
    SelectObject(hdc, app->font_label);
    DrawTextA(hdc, title, -1, &title_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void draw_channel_card(HDC hdc, MixerApp *app, int ch)
{
    Channel *c = &app->channels[ch];
    RECT strip = c->strip_rect;
    RECT panel;
    char ch_label[8];

    snprintf(ch_label, sizeof(ch_label), "CH %d", ch + 1);
    draw_module_shell(hdc, &strip, 0, c->monitoring);

    SetRect(&panel, strip.left + SC(2), strip.top + SC(2),
            strip.right - SC(2), strip.top + SC(2) + PANEL_H);
    draw_metal_panel(hdc, &panel, ch_label, app->font_label, 0);

    draw_picker(hdc, app, ch);
    draw_vu_meter(hdc, &c->meter_rect, c->meter_level, c->meter_peak,
                  gui_channel_is_bound(c), 0);
    draw_fader(hdc, app, &c->fader_rect, c->volume, c->muted,
               gui_channel_is_bound(c), c->dragging, 0);
    draw_assign_button(hdc, app, &c->assign_rect, c->hover_assign,
                       app->assign_target == ch, c->physical_slider, 0);
    draw_mute_button(hdc, app, &c->mute_rect, gui_channel_is_bound(c),
                     c->muted, c->hover_mute, c->physical_slider);
}

static void draw_master_strip(HDC hdc, MixerApp *app)
{
    MasterStrip *m = &app->master;
    RECT strip = m->strip_rect;
    RECT panel;

    draw_module_shell(hdc, &strip, 1, 0);

    SetRect(&panel, strip.left + SC(2), strip.top + SC(2),
            strip.right - SC(2), strip.top + SC(2) + PANEL_H);
    draw_metal_panel(hdc, &panel, "MASTER", app->font_label, 1);

    draw_vu_meter(hdc, &m->meter_rect, m->meter_level, m->meter_peak, 1, 1);
    draw_fader(hdc, app, &m->fader_rect, m->volume, m->muted, 1, m->dragging, 1);
    draw_assign_button(hdc, app, &m->assign_rect, m->hover_assign,
                       app->assign_target == LOGICAL_MASTER, m->physical_slider, 1);
    draw_mute_button(hdc, app, &m->mute_rect, 1, m->muted, m->hover_mute, m->physical_slider);
}

static void draw_picker_popup(HDC hdc, MixerApp *app)
{
    int ch = app->picker_open_ch;
    int i, y;
    RECT rc = app->picker_popup_rect;

    if (ch < 0)
        return;

    {
        RECT shadow = rc;
        OffsetRect(&shadow, 0, 4);
        fill_round_rect(hdc, &shadow, 8, RGB(2, 3, 6));
    }
    fill_round_rect(hdc, &rc, 8, CLR_POPUP_BG);
    stroke_round_rect(hdc, &rc, 8, CLR_ACCENT_GLOW);

    {
        int total = app->session_count + 1;
        int visible = total;
        int idx;

        if (visible > PICKER_MAX_VIS)
            visible = PICKER_MAX_VIS;
        if (app->picker_scroll > total - visible)
            app->picker_scroll = total > visible ? total - visible : 0;
        if (app->picker_scroll < 0)
            app->picker_scroll = 0;

        y = rc.top + 4;
        for (i = 0; i < visible; i++) {
            RECT row;
            const char *item = "(none)";
            HICON icon = NULL;
            SetRect(&row, rc.left + 4, y, rc.right - 4, y + PICKER_ROW_H);

            idx = app->picker_scroll + i;
            if (idx == app->picker_hover_item)
                fill_round_rect(hdc, &row, 6, CLR_PICKER_HOVER);

            if (idx == 0) {
                item = "(none)";
            } else {
                AudioSessionInfo *s = &app->sessions[idx - 1];
                item = s->display_name[0] ? s->display_name : s->process_name;
                icon = gui_icons_get_session(s);
            }

            draw_icon_label(hdc, app->font_small, &row, icon, item,
                            idx == 0 ? CLR_TEXT_DIM : CLR_TEXT, PICKER_ICON_SZ);
            y += PICKER_ROW_H;
        }
    }
}

void gui_paint(HDC hdc, MixerApp *app, const RECT *client)
{
    int i;
    RECT glow_zone;

    gui_tick_fps(app);

    draw_bg_gradient(hdc, client);
    draw_subtle_noise(hdc, client);

    if (NUM_CHANNELS > 0) {
        glow_zone = app->channels[0].strip_rect;
        glow_zone.right = app->channels[NUM_CHANNELS - 1].strip_rect.right;
        draw_channels_glow(hdc, &glow_zone);
    }

    draw_header(hdc, app, client);

    draw_master_strip(hdc, app);
    for (i = 0; i < NUM_CHANNELS; i++)
        draw_channel_card(hdc, app, i);

    if (app->picker_open_ch >= 0)
        draw_picker_popup(hdc, app);

    draw_footer(hdc, app, client);
}

void gui_picker_scroll(MixerApp *app, int delta)
{
    int total, max_scroll;

    if (app->picker_open_ch < 0 || delta == 0)
        return;

    total = app->session_count + 1;
    max_scroll = total > PICKER_MAX_VIS ? total - PICKER_MAX_VIS : 0;
    app->picker_scroll += delta;
    if (app->picker_scroll < 0)
        app->picker_scroll = 0;
    if (app->picker_scroll > max_scroll)
        app->picker_scroll = max_scroll;
    gui_open_picker(app, app->picker_open_ch);
}

static int popup_item_at(MixerApp *app, int x, int y)
{
    int i, visible, row_y, total;

    if (app->picker_open_ch < 0 || !PtInRect(&app->picker_popup_rect, (POINT){x, y}))
        return -1;

    total = app->session_count + 1;
    visible = total;
    if (visible > PICKER_MAX_VIS)
        visible = PICKER_MAX_VIS;

    row_y = app->picker_popup_rect.top + 4;
    for (i = 0; i < visible; i++) {
        RECT row;
        SetRect(&row, app->picker_popup_rect.left, row_y,
                app->picker_popup_rect.right, row_y + PICKER_ROW_H);
        if (PtInRect(&row, (POINT){x, y}))
            return app->picker_scroll + i;
        row_y += PICKER_ROW_H;
    }
    return -1;
}

int gui_hit_test(MixerApp *app, int x, int y, int *out_channel, int *out_part, int *out_popup_item)
{
    int i, item;

    *out_channel = -1;
    *out_part = GUI_PART_NONE;
    *out_popup_item = -1;

    if (app->picker_open_ch >= 0) {
        item = popup_item_at(app, x, y);
        if (item >= 0) {
            *out_channel = app->picker_open_ch;
            *out_part = GUI_PART_POPUP;
            *out_popup_item = item;
            return 1;
        }
        if (PtInRect(&app->picker_popup_rect, (POINT){x, y}))
            return 1;
    }

    for (i = 0; i < NUM_CHANNELS; i++) {
        if (PtInRect(&app->channels[i].picker_rect, (POINT){x, y})) {
            *out_channel = i;
            *out_part = GUI_PART_PICKER;
            return 1;
        }
    }

    if (PtInRect(&app->master.fader_rect, (POINT){x, y})) {
        *out_part = GUI_PART_MASTER_FADER;
        return 1;
    }
    if (PtInRect(&app->master.mute_rect, (POINT){x, y})) {
        *out_part = GUI_PART_MASTER_MUTE;
        return 1;
    }
    if (PtInRect(&app->master.assign_rect, (POINT){x, y})) {
        *out_part = GUI_PART_MASTER_ASSIGN;
        return 1;
    }

    for (i = 0; i < NUM_CHANNELS; i++) {
        if (PtInRect(&app->channels[i].assign_rect, (POINT){x, y})) {
            *out_channel = i;
            *out_part = GUI_PART_ASSIGN;
            return 1;
        }
    }

    for (i = 0; i < NUM_CHANNELS; i++) {
        if (!gui_channel_is_bound(&app->channels[i]))
            continue;
        if (PtInRect(&app->channels[i].fader_rect, (POINT){x, y})) {
            *out_channel = i;
            *out_part = GUI_PART_FADER;
            return 1;
        }
        if (PtInRect(&app->channels[i].mute_rect, (POINT){x, y})) {
            *out_channel = i;
            *out_part = GUI_PART_MUTE;
            return 1;
        }
    }

    return 0;
}

float gui_y_to_volume(const RECT *track, int y)
{
    float range = (float)(track->bottom - track->top);
    float rel;

    if (range <= 0.0f)
        return 0.0f;

    rel = (float)(track->bottom - y) / range;
    if (rel < 0.0f) rel = 0.0f;
    if (rel > 1.0f) rel = 1.0f;
    return rel;
}

int gui_volume_to_y(const RECT *track, float volume)
{
    float range = (float)(track->bottom - track->top);
    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;
    return track->bottom - (int)(range * volume);
}
