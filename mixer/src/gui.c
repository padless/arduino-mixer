#include "gui.h"

#include <stdio.h>
#include <string.h>
#include "debug_log.h"
#include "gui_icons.h"

#define PICKER_ROW_H   24
#define PICKER_ICON_SZ 16
#define PICKER_ICON_PAD 4
#define PICKER_TEXT_PAD (PICKER_ICON_PAD + PICKER_ICON_SZ + 4)
#define PICKER_MAX_VIS 8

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
    int item_count, popup_h, popup_w;
    RECT pr;

    if (channel < 0 || channel >= NUM_CHANNELS)
        return;

    app->picker_open_ch = channel;
    app->picker_hover_item = -1;
    pr = app->channels[channel].picker_rect;
    item_count = app->session_count + 1;
    if (item_count > PICKER_MAX_VIS)
        item_count = PICKER_MAX_VIS;
    popup_w = pr.right - pr.left;
    popup_h = item_count * PICKER_ROW_H + 4;
    SetRect(&app->picker_popup_rect, pr.left, pr.bottom + 2,
            pr.left + popup_w, pr.bottom + 2 + popup_h);

    // #region agent log
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "{\"channel\":%d,\"sessions\":%d}", channel, app->session_count);
        debug_log("H5", "gui.c:gui_open_picker", "custom picker opened", buf);
    }
    // #endregion
}

void gui_update_meter(MixerApp *app, int channel, float peak)
{
    Channel *ch;

    if (!app || channel < 0 || channel >= NUM_CHANNELS)
        return;
    ch = &app->channels[channel];
    if (!gui_channel_is_bound(ch)) {
        ch->meter_level = 0.0f;
        return;
    }
    if (peak > ch->meter_level)
        ch->meter_level = peak;
    else
        ch->meter_level *= 0.82f;
    if (ch->meter_level < 0.01f)
        ch->meter_level = 0.0f;
}

void gui_update_master_meter(MixerApp *app, float peak)
{
    if (!app)
        return;
    if (peak > app->master.meter_level)
        app->master.meter_level = peak;
    else
        app->master.meter_level *= 0.82f;
    if (app->master.meter_level < 0.01f)
        app->master.meter_level = 0.0f;
}

void gui_layout(MixerApp *app, int width, int height)
{
    int i;
    int margin = 12;
    int channels_left = margin + MASTER_STRIP_W + MASTER_GAP;
    int total_gap = app->strip_gap * (NUM_CHANNELS - 1);
    int avail = width - channels_left - margin - total_gap;
    int top = app->header_h + 6;
    int bottom = height - app->footer_h - 6;
    int mute_h = 26;
    int label_h = 18;
    int cols_top = top + label_h + 8;
    int cols_bottom = bottom - mute_h - 10;
    int master_inner_l = margin + 6;
    int master_inner_r = margin + MASTER_STRIP_W - 6;
    int master_meter_w = 22;
    int master_fader_l = master_inner_l + master_meter_w + 6;

    app->strip_w = avail / NUM_CHANNELS;
    if (app->strip_w < 100)
        app->strip_w = 100;

    SetRect(&app->master.strip_rect, margin, top - 4, margin + MASTER_STRIP_W, bottom);
    SetRect(&app->master.meter_rect, master_inner_l, cols_top,
            master_inner_l + master_meter_w, cols_bottom);
    SetRect(&app->master.fader_rect, master_fader_l, cols_top,
            master_inner_r, cols_bottom);
    SetRect(&app->master.mute_rect, master_inner_l, cols_bottom + 6,
            master_inner_r, cols_bottom + 6 + mute_h);

    for (i = 0; i < NUM_CHANNELS; i++) {
        int x = channels_left + i * (app->strip_w + app->strip_gap);
        int picker_h = 30;
        int inner_l = x + 6;
        int inner_r = x + app->strip_w - 6;
        int inner_w = inner_r - inner_l;
        int meter_w = inner_w * 28 / 100;
        int gap = 6;
        int fader_l;
        if (meter_w < 14) meter_w = 14;
        fader_l = inner_l + meter_w + gap;
        cols_top = top + label_h + picker_h + 8;

        SetRect(&app->channels[i].strip_rect, x, top - 4, x + app->strip_w, bottom);
        SetRect(&app->channels[i].picker_rect, inner_l, top + label_h,
                inner_r, top + label_h + picker_h);
        SetRect(&app->channels[i].meter_rect, inner_l, cols_top,
                inner_l + meter_w, cols_bottom);
        SetRect(&app->channels[i].fader_rect, fader_l, cols_top,
                inner_r, cols_bottom);
        SetRect(&app->channels[i].mute_rect, inner_l, cols_bottom + 6,
                inner_r, cols_bottom + 6 + mute_h);
    }

    if (app->picker_open_ch >= 0)
        gui_open_picker(app, app->picker_open_ch);
}

static void draw_round_rect(HDC hdc, RECT *rc, int radius, COLORREF fill, COLORREF border)
{
    HBRUSH brush = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HBRUSH old_brush = (HBRUSH)SelectObject(hdc, brush);
    HPEN old_pen = (HPEN)SelectObject(hdc, pen);
    RoundRect(hdc, rc->left, rc->top, rc->right, rc->bottom, radius, radius);
    SelectObject(hdc, old_brush);
    SelectObject(hdc, old_pen);
    DeleteObject(brush);
    DeleteObject(pen);
}

static COLORREF meter_color(float level)
{
    if (level >= 0.88f) return CLR_METER_PEAK;
    if (level >= 0.65f) return CLR_METER_WARN;
    return CLR_METER;
}

static void draw_icon_label(HDC hdc, HFONT font, const RECT *row, HICON icon,
                            const char *text, COLORREF color)
{
    RECT text_rc = *row;
    int icon_y;

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, color);
    SelectObject(hdc, font);

    if (icon) {
        icon_y = row->top + ((row->bottom - row->top) - PICKER_ICON_SZ) / 2;
        DrawIconEx(hdc, row->left + PICKER_ICON_PAD, icon_y, icon,
                   PICKER_ICON_SZ, PICKER_ICON_SZ, 0, NULL, DI_NORMAL);
        text_rc.left = row->left + PICKER_TEXT_PAD;
    } else {
        text_rc.left = row->left + PICKER_ICON_PAD;
    }

    DrawTextA(hdc, text, -1, &text_rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void draw_master_strip(HDC hdc, MixerApp *app)
{
    MasterStrip *m = &app->master;
    RECT strip = m->strip_rect;
    RECT lbl;
    RECT track;
    RECT cap;
    int cap_h = 16;
    int cap_y;
    int fill_h;
    RECT fill;

    draw_round_rect(hdc, &strip, 8, CLR_PANEL, CLR_ACCENT);

    SetRect(&lbl, strip.left, strip.top + 4, strip.right, strip.top + 22);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, CLR_ACCENT);
    SelectObject(hdc, app->font_small);
    DrawTextA(hdc, "MASTER", -1, &lbl, DT_CENTER | DT_SINGLELINE);

    SetTextColor(hdc, CLR_TEXT_DIM);
    {
        RECT sub = lbl;
        sub.top += 14;
        DrawTextA(hdc, "Windows", -1, &sub, DT_CENTER | DT_SINGLELINE);
    }

    track = m->meter_rect;
    draw_round_rect(hdc, &track, 4, CLR_FADER_TRACK, CLR_BORDER);
    if (m->meter_level > 0.0f) {
        fill_h = (int)((track.bottom - track.top - 4) * m->meter_level);
        if (fill_h > 0) {
            SetRect(&fill, track.left + 3, track.bottom - 3 - fill_h,
                    track.right - 3, track.bottom - 3);
            draw_round_rect(hdc, &fill, 3, meter_color(m->meter_level), meter_color(m->meter_level));
        }
    }

    track = m->fader_rect;
    draw_round_rect(hdc, &track, 6, CLR_FADER_TRACK, CLR_BORDER);
    cap_y = gui_volume_to_y(&track, m->volume) - cap_h / 2;
    if (cap_y < track.top) cap_y = track.top;
    if (cap_y > track.bottom - cap_h) cap_y = track.bottom - cap_h;
    SetRect(&cap, track.left + 2, cap_y, track.right - 2, cap_y + cap_h);
    draw_round_rect(hdc, &cap, 4, m->muted ? CLR_MUTE_ON : CLR_MASTER_CAP, CLR_BORDER);
    {
        char label[16];
        SetTextColor(hdc, CLR_TEXT);
        snprintf(label, sizeof(label), "%d%%", (int)(m->volume * 100.0f + 0.5f));
        DrawTextA(hdc, label, -1, &track, DT_CENTER | DT_BOTTOM | DT_SINGLELINE);
    }

    {
        RECT rc = m->mute_rect;
        COLORREF fill_clr = m->muted ? CLR_MUTE_ON :
                            (m->hover_mute ? RGB(70, 70, 80) : CLR_MUTE_OFF);
        const char *text = m->muted ? "MUTED" : "MUTE";
        draw_round_rect(hdc, &rc, 4, fill_clr, CLR_BORDER);
        SetTextColor(hdc, CLR_TEXT);
        DrawTextA(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static void draw_picker(HDC hdc, MixerApp *app, int ch)
{
    Channel *c = &app->channels[ch];
    RECT rc = c->picker_rect;
    RECT content_rc;
    RECT arrow_rc;
    COLORREF fill = c->hover_picker ? CLR_PICKER_HOVER : CLR_FADER_TRACK;
    const char *label = "Select application...";
    HICON icon = NULL;

    draw_round_rect(hdc, &rc, 4, fill, CLR_BORDER);

    arrow_rc = rc;
    arrow_rc.left = arrow_rc.right - 22;
    content_rc = rc;
    content_rc.right = arrow_rc.left - 2;

    if (gui_channel_is_bound(c)) {
        label = c->display_name[0] ? c->display_name : c->process_name;
        icon = gui_icons_get_channel(c);
    }

    draw_icon_label(hdc, app->font_small, &content_rc, icon, label,
                    gui_channel_is_bound(c) ? CLR_TEXT : CLR_TEXT_DIM);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, CLR_ACCENT);
    SelectObject(hdc, app->font_small);
    DrawTextA(hdc, "v", -1, &arrow_rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void draw_vu_meter(HDC hdc, MixerApp *app, int ch)
{
    Channel *c = &app->channels[ch];
    RECT track = c->meter_rect;
    int bound = gui_channel_is_bound(c);
    float level = bound ? c->meter_level : 0.0f;
    int fill_h;
    RECT fill;

    draw_round_rect(hdc, &track, 4, bound ? CLR_FADER_TRACK : CLR_DISABLED, CLR_BORDER);

    if (!bound || level <= 0.0f)
        return;

    fill_h = (int)((track.bottom - track.top - 4) * level);
    if (fill_h < 1)
        return;

    SetRect(&fill, track.left + 3, track.bottom - 3 - fill_h,
            track.right - 3, track.bottom - 3);
    draw_round_rect(hdc, &fill, 3, meter_color(level), meter_color(level));
}

static void draw_fader(HDC hdc, MixerApp *app, int ch)
{
    Channel *c = &app->channels[ch];
    RECT track = c->fader_rect;
    RECT cap;
    int cap_h = 16;
    int cap_y;
    int bound = gui_channel_is_bound(c);

    draw_round_rect(hdc, &track, 6, bound ? CLR_FADER_TRACK : CLR_DISABLED, CLR_BORDER);

    if (!bound) {
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, CLR_TEXT_DIM);
        SelectObject(hdc, app->font_small);
        DrawTextA(hdc, "---", -1, &track, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    cap_y = gui_volume_to_y(&track, c->volume) - cap_h / 2;
    if (cap_y < track.top) cap_y = track.top;
    if (cap_y > track.bottom - cap_h) cap_y = track.bottom - cap_h;

    SetRect(&cap, track.left + 2, cap_y, track.right - 2, cap_y + cap_h);
    draw_round_rect(hdc, &cap, 4, c->muted ? CLR_MUTE_ON : CLR_FADER_CAP, CLR_BORDER);

    {
        char label[16];
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, CLR_TEXT);
        SelectObject(hdc, app->font_small);
        snprintf(label, sizeof(label), "%d%%", (int)(c->volume * 100.0f + 0.5f));
        DrawTextA(hdc, label, -1, &track, DT_CENTER | DT_BOTTOM | DT_SINGLELINE);
    }
}

static void draw_mute_button(HDC hdc, MixerApp *app, int ch)
{
    Channel *c = &app->channels[ch];
    RECT rc = c->mute_rect;
    int bound = gui_channel_is_bound(c);
    COLORREF fill;
    const char *text = c->muted ? "MUTED" : "MUTE";

    if (!bound)
        fill = CLR_DISABLED;
    else if (c->muted)
        fill = CLR_MUTE_ON;
    else if (c->hover_mute)
        fill = RGB(70, 70, 80);
    else
        fill = CLR_MUTE_OFF;

    draw_round_rect(hdc, &rc, 4, fill, CLR_BORDER);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, bound ? CLR_TEXT : CLR_TEXT_DIM);
    SelectObject(hdc, app->font_small);
    DrawTextA(hdc, bound ? text : "MUTE", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static void draw_picker_popup(HDC hdc, MixerApp *app)
{
    int ch = app->picker_open_ch;
    int i, y, count;
    RECT rc = app->picker_popup_rect;

    if (ch < 0)
        return;

    draw_round_rect(hdc, &rc, 4, CLR_POPUP_BG, CLR_ACCENT);

    count = app->session_count + 1;
    if (count > PICKER_MAX_VIS)
        count = PICKER_MAX_VIS;

    y = rc.top + 2;
    for (i = 0; i < count; i++) {
        RECT row;
        const char *item = "(none)";
        HICON icon = NULL;
        SetRect(&row, rc.left + 2, y, rc.right - 2, y + PICKER_ROW_H);

        if (i == app->picker_hover_item) {
            HBRUSH hover = CreateSolidBrush(CLR_PICKER_HOVER);
            FillRect(hdc, &row, hover);
            DeleteObject(hover);
        }

        if (i == 0) {
            item = "(none)";
        } else {
            AudioSessionInfo *s = &app->sessions[i - 1];
            item = s->display_name[0] ? s->display_name : s->process_name;
            icon = gui_icons_get_session(s);
        }

        draw_icon_label(hdc, app->font_small, &row, icon, item,
                        i == 0 ? CLR_TEXT_DIM : CLR_TEXT);
        y += PICKER_ROW_H;
    }
}

void gui_paint(HDC hdc, MixerApp *app, const RECT *client)
{
    int i;
    RECT header, footer;
    char title[128];
    HBRUSH bg_brush = CreateSolidBrush(CLR_BG);
    HBRUSH panel_brush = CreateSolidBrush(CLR_PANEL);

    FillRect(hdc, (RECT *)client, bg_brush);
    DeleteObject(bg_brush);

    SetRect(&header, client->left, client->top, client->right, client->top + app->header_h);
    FillRect(hdc, &header, panel_brush);

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, CLR_ACCENT);
    SelectObject(hdc, app->font_main);
    DrawTextA(hdc, "ARDUINO MIXER", -1, &header, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    SelectObject(hdc, app->font_small);
    SetTextColor(hdc, CLR_TEXT_DIM);
    snprintf(title, sizeof(title), "  |  per-app volume mixer  |  6 channels");
    {
        RECT subtitle = header;
        subtitle.left += 160;
        DrawTextA(hdc, title, -1, &subtitle, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    draw_master_strip(hdc, app);

    for (i = 0; i < NUM_CHANNELS; i++) {
        RECT strip = app->channels[i].strip_rect;
        char ch_label[8];
        RECT lbl;

        draw_round_rect(hdc, &strip, 8, CLR_PANEL, CLR_BORDER);
        snprintf(ch_label, sizeof(ch_label), "CH %d", i + 1);
        SetRect(&lbl, strip.left, strip.top + 4, strip.right, strip.top + 20);
        SetTextColor(hdc, CLR_TEXT);
        DrawTextA(hdc, ch_label, -1, &lbl, DT_CENTER | DT_SINGLELINE);

        draw_picker(hdc, app, i);
        draw_vu_meter(hdc, app, i);
        draw_fader(hdc, app, i);
        draw_mute_button(hdc, app, i);
    }

    if (app->picker_open_ch >= 0)
        draw_picker_popup(hdc, app);

    SetRect(&footer, client->left, client->bottom - app->footer_h, client->right, client->bottom);
    FillRect(hdc, &footer, panel_brush);
    DeleteObject(panel_brush);
    SetTextColor(hdc, CLR_TEXT_DIM);
    DrawTextA(hdc, "Select an app per channel. Fader, meter and mute unlock after binding.",
              -1, &footer, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

static int popup_item_at(MixerApp *app, int x, int y)
{
    int i, count, row_y;

    if (app->picker_open_ch < 0 || !PtInRect(&app->picker_popup_rect, (POINT){x, y}))
        return -1;

    count = app->session_count + 1;
    if (count > PICKER_MAX_VIS)
        count = PICKER_MAX_VIS;

    row_y = app->picker_popup_rect.top + 2;
    for (i = 0; i < count; i++) {
        RECT row;
        SetRect(&row, app->picker_popup_rect.left, row_y,
                app->picker_popup_rect.right, row_y + PICKER_ROW_H);
        if (PtInRect(&row, (POINT){x, y}))
            return i;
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
