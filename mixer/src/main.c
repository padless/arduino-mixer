#include "arduino.h"
#include "audio.h"
#include "common.h"
#include "gui.h"
#include "gui_icons.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windowsx.h>
#include "debug_log.h"

#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "psapi.lib")

static MixerApp g_app;
static const char *g_class_name = "ArduinoMixerWindow";
static HBRUSH g_bg_brush = NULL;

static void mixer_sync_to_physical(int logical)
{
    int phys = gui_physical_for_logical(&g_app, logical);
    if (phys < 0)
        return;
    if (logical == LOGICAL_MASTER)
        arduino_send_channel(phys, g_app.master.volume, g_app.master.muted);
    else if (logical >= 0 && logical < NUM_CHANNELS)
        arduino_send_channel(phys, g_app.channels[logical].volume, g_app.channels[logical].muted);
}

static void mixer_apply_master(int from_arduino)
{
    audio_apply_master(g_app.master.volume, g_app.master.muted);
    if (!from_arduino)
        mixer_sync_to_physical(LOGICAL_MASTER);
}

static void mixer_apply_channel(int ch, int from_arduino)
{
    if (gui_channel_is_bound(&g_app.channels[ch]))
        audio_apply_channel(ch, g_app.channels[ch].volume, g_app.channels[ch].muted);
    if (!from_arduino)
        mixer_sync_to_physical(ch);
}

static int mixer_logical_from_physical(int physical)
{
    if (physical < 0 || physical >= NUM_PHYSICAL)
        return -1;
    return g_app.logical_for_physical[physical];
}

static void mixer_send_hw_binding(int physical)
{
    int logical;
    int effective;

    if (physical < 0 || physical >= NUM_PHYSICAL)
        return;

    logical = g_app.logical_for_physical[physical];
    if (logical < 0)
        effective = -1;
    else if (logical == LOGICAL_MASTER)
        effective = LOGICAL_MASTER;
    else if (logical >= 0 && logical < NUM_CHANNELS) {
        if (!gui_channel_is_bound(&g_app.channels[logical]))
            effective = -1;
        else
            effective = logical;
    } else {
        effective = -1;
    }

    arduino_send_binding(physical, effective);
}

static void mixer_clear_physical_binding(int physical)
{
    int old = g_app.logical_for_physical[physical];

    if (old >= 0 && old < NUM_CHANNELS)
        g_app.channels[old].physical_slider = -1;
    else if (old == LOGICAL_MASTER)
        g_app.master.physical_slider = -1;
    g_app.logical_for_physical[physical] = -1;
    mixer_send_hw_binding(physical);
}

static void mixer_clear_logical_binding(int logical)
{
    int phys = gui_physical_for_logical(&g_app, logical);

    if (phys >= 0) {
        g_app.logical_for_physical[phys] = -1;
        if (logical == LOGICAL_MASTER)
            g_app.master.physical_slider = -1;
        else if (logical >= 0 && logical < NUM_CHANNELS)
            g_app.channels[logical].physical_slider = -1;
        mixer_send_hw_binding(phys);
    }
}

static void mixer_set_binding(int logical, int physical)
{
    mixer_clear_physical_binding(physical);
    mixer_clear_logical_binding(logical);

    g_app.logical_for_physical[physical] = logical;
    if (logical == LOGICAL_MASTER)
        g_app.master.physical_slider = physical;
    else if (logical >= 0 && logical < NUM_CHANNELS)
        g_app.channels[logical].physical_slider = physical;

    mixer_send_hw_binding(physical);
    mixer_sync_to_physical(logical);
}

static void mixer_sync_arduino_bindings(void)
{
    int i;

    if (!arduino_is_connected())
        return;

    for (i = 0; i < NUM_PHYSICAL; i++) {
        int logical = g_app.logical_for_physical[i];

        mixer_send_hw_binding(i);
        if (logical >= 0)
            mixer_sync_to_physical(logical);
    }
}

static void mixer_apply_default_bindings(void)
{
    int i;

    for (i = 0; i < NUM_PHYSICAL; i++)
        g_app.logical_for_physical[i] = -1;
    g_app.master.physical_slider = -1;
    for (i = 0; i < NUM_CHANNELS; i++)
        g_app.channels[i].physical_slider = -1;

    mixer_set_binding(LOGICAL_MASTER, 0);
    mixer_set_binding(0, 1);
    mixer_set_binding(1, 2);
}

static void mixer_start_assign(int target)
{
    if (g_app.assign_target == target) {
        gui_cancel_assign(&g_app);
        InvalidateRect(g_app.hwnd, NULL, FALSE);
        return;
    }

    gui_cancel_assign(&g_app);
    g_app.assign_target = target;
    arduino_send_assign(1);
    InvalidateRect(g_app.hwnd, NULL, FALSE);
}

static void mixer_on_physical_assign(int physical)
{
    int target;

    if (physical < 0 || physical >= NUM_PHYSICAL)
        return;

    target = g_app.assign_target;
    if (target < 0)
        return;

    mixer_set_binding(target, physical);
    g_app.assign_target = -1;
    arduino_send_assign(0);
    InvalidateRect(g_app.hwnd, NULL, FALSE);
}

static int sessions_list_changed(const AudioSessionInfo *fresh, int fresh_count)
{
    int i;

    if (fresh_count != g_app.session_count)
        return 1;
    for (i = 0; i < fresh_count; i++) {
        if (fresh[i].process_id != g_app.sessions[i].process_id)
            return 1;
        if (_stricmp(fresh[i].process_name, g_app.sessions[i].process_name) != 0)
            return 1;
    }
    return 0;
}

static void mixer_refresh_sessions(void)
{
    AudioSessionInfo fresh[64];
    int fresh_count = audio_get_sessions(fresh, 64);
    int changed = sessions_list_changed(fresh, fresh_count);

    // #region agent log
    {
        char buf[96];
        snprintf(buf, sizeof(buf), "{\"fresh_count\":%d,\"changed\":%d}", fresh_count, changed);
        debug_log("H3", "main.c:mixer_refresh_sessions", changed ? "sessions changed" : "sessions unchanged", buf);
    }
    // #endregion

    if (!changed)
        return;

    memcpy(g_app.sessions, fresh, sizeof(AudioSessionInfo) * (size_t)fresh_count);
    g_app.session_count = fresh_count;
    if (g_app.picker_open_ch >= 0)
        gui_open_picker(&g_app, g_app.picker_open_ch);
}

typedef struct ChannelBindingInfo {
    float volume;
    float meter_level;
    int muted;
    DWORD process_id;
    char process_name[MAX_PATH];
    char display_name[128];
    char exe_path[MAX_PATH];
    char icon_path[MAX_PATH];
} ChannelBindingInfo;

static void mixer_channel_extract(int ch, ChannelBindingInfo *out)
{
    Channel *c = &g_app.channels[ch];

    out->volume = c->volume;
    out->meter_level = c->meter_level;
    out->muted = c->muted;
    out->process_id = c->process_id;
    strncpy(out->process_name, c->process_name, MAX_PATH - 1);
    out->process_name[MAX_PATH - 1] = '\0';
    strncpy(out->display_name, c->display_name, sizeof(out->display_name) - 1);
    out->display_name[sizeof(out->display_name) - 1] = '\0';
    strncpy(out->exe_path, c->exe_path, MAX_PATH - 1);
    out->exe_path[MAX_PATH - 1] = '\0';
    strncpy(out->icon_path, c->icon_path, MAX_PATH - 1);
    out->icon_path[MAX_PATH - 1] = '\0';
}

static void mixer_channel_apply_info(int ch, const ChannelBindingInfo *info)
{
    Channel *c = &g_app.channels[ch];

    audio_set_channel_binding(ch, info->process_id,
                            info->process_name[0] ? info->process_name : NULL);
    c->process_id = info->process_id;
    strncpy(c->process_name, info->process_name, MAX_PATH - 1);
    c->process_name[MAX_PATH - 1] = '\0';
    strncpy(c->display_name, info->display_name, sizeof(c->display_name) - 1);
    c->display_name[sizeof(c->display_name) - 1] = '\0';
    strncpy(c->exe_path, info->exe_path, MAX_PATH - 1);
    c->exe_path[MAX_PATH - 1] = '\0';
    strncpy(c->icon_path, info->icon_path, MAX_PATH - 1);
    c->icon_path[MAX_PATH - 1] = '\0';
    c->volume = info->volume;
    c->meter_level = info->meter_level;
    c->muted = info->muted;

    if (gui_channel_is_bound(c))
        audio_read_channel(ch, &c->volume, &c->muted);
}

static void mixer_clear_channel(int ch)
{
    ChannelBindingInfo empty = {0};

    mixer_channel_apply_info(ch, &empty);
    g_app.channels[ch].meter_level = 0.0f;
}

static int mixer_channel_has_session(int ch, DWORD process_id, const char *process_name)
{
    Channel *c = &g_app.channels[ch];

    if (!gui_channel_is_bound(c))
        return 0;
    if (process_id != 0 && c->process_id == process_id)
        return 1;
    if (process_name && process_name[0] && c->process_name[0] &&
        _stricmp(c->process_name, process_name) == 0)
        return 1;
    return 0;
}

static void mixer_channel_swap(int a, int b)
{
    ChannelBindingInfo ta, tb;

    mixer_channel_extract(a, &ta);
    mixer_channel_extract(b, &tb);
    mixer_channel_apply_info(a, &tb);
    mixer_channel_apply_info(b, &ta);
}

static void mixer_channel_assign_session(int ch, const AudioSessionInfo *s)
{
    ChannelBindingInfo info = {0};

    info.process_id = s->process_id;
    strncpy(info.process_name, s->process_name, MAX_PATH - 1);
    strncpy(info.display_name, s->display_name, sizeof(info.display_name) - 1);
    strncpy(info.exe_path, s->exe_path, MAX_PATH - 1);
    strncpy(info.icon_path, s->icon_path, MAX_PATH - 1);
    mixer_channel_apply_info(ch, &info);
}

static void mixer_on_session_select(int ch, int popup_item)
{
    // #region agent log
    {
        char buf[128];
        snprintf(buf, sizeof(buf), "{\"channel\":%d,\"item\":%d}", ch, popup_item);
        debug_log("H5", "main.c:mixer_on_session_select", "app selected from custom picker", buf);
    }
    // #endregion

    if (popup_item <= 0) {
        mixer_clear_channel(ch);
        mixer_sync_arduino_bindings();
        gui_close_picker(&g_app);
        InvalidateRect(g_app.hwnd, NULL, FALSE);
        return;
    }

    {
        AudioSessionInfo *s = &g_app.sessions[popup_item - 1];
        int other, duplicate = -1;

        for (other = 0; other < NUM_CHANNELS; other++) {
            if (other == ch)
                continue;
            if (mixer_channel_has_session(other, s->process_id, s->process_name)) {
                duplicate = other;
                break;
            }
        }

        if (duplicate >= 0) {
            if (gui_channel_is_bound(&g_app.channels[ch]))
                mixer_channel_swap(ch, duplicate);
            else {
                mixer_clear_channel(duplicate);
                mixer_channel_assign_session(ch, s);
            }
        } else {
            mixer_channel_assign_session(ch, s);
        }
    }

    mixer_sync_arduino_bindings();
    gui_close_picker(&g_app);
    InvalidateRect(g_app.hwnd, NULL, FALSE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_CREATE: {
        int i;
        g_app.hwnd = hwnd;
        g_app.header_h = 68;
        g_app.footer_h = 18;
        g_app.strip_gap = 14;
        g_app.session_count = 0;
        g_app.conn_ok = 0;
        g_app.conn_port[0] = '\0';
        g_app.picker_open_ch = -1;
        g_app.picker_scroll = 0;
        g_app.picker_hover_item = -1;
        g_app.assign_target = -1;

        g_app.master.volume = 0.75f;
        g_app.master.meter_level = 0.0f;
        g_app.master.meter_peak = 0.0f;
        g_app.master.muted = 0;
        g_app.master.dragging = 0;
        g_app.master.hover_mute = 0;
        g_app.master.hover_assign = 0;
        g_app.master.physical_slider = -1;

        for (i = 0; i < NUM_PHYSICAL; i++)
            g_app.logical_for_physical[i] = -1;
        for (i = 0; i < NUM_PHYSICAL; i++)
            g_app.phys_led[i] = LED_STATE_OFF;
        g_app.status_fps = 0;
        g_app.status_fps_last = GetTickCount();
        g_app.status_fps_frames = 0;

        g_app.font_brand = CreateFontA(20, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
        g_app.font_subtitle = CreateFontA(13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                          CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
        g_app.font_label = CreateFontA(13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
        g_app.font_small = CreateFontA(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
        g_app.font_value = CreateFontA(13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, FIXED_PITCH, "Segoe UI");

        for (i = 0; i < NUM_CHANNELS; i++) {
            g_app.channels[i].volume = 0.75f;
            g_app.channels[i].meter_level = 0.0f;
            g_app.channels[i].meter_peak = 0.0f;
            g_app.channels[i].muted = 0;
            g_app.channels[i].process_id = 0;
            g_app.channels[i].process_name[0] = '\0';
            g_app.channels[i].display_name[0] = '\0';
            g_app.channels[i].exe_path[0] = '\0';
            g_app.channels[i].icon_path[0] = '\0';
            g_app.channels[i].dragging = 0;
            g_app.channels[i].hover_mute = 0;
            g_app.channels[i].hover_picker = 0;
            g_app.channels[i].hover_assign = 0;
            g_app.channels[i].monitoring = 0;
            g_app.channels[i].physical_slider = -1;
        }

        mixer_apply_default_bindings();

        if (!audio_init()) {
            MessageBoxA(hwnd, "Failed to initialize Windows audio API (WASAPI).", "Error", MB_ICONERROR);
            return -1;
        }

        if (audio_read_master(&g_app.master.volume, &g_app.master.muted))
            (void)0;

        gui_icons_init();
        arduino_init(hwnd);
        mixer_refresh_sessions();
        SetTimer(hwnd, 1, TIMER_REFRESH_MS, NULL);
        SetTimer(hwnd, 2, TIMER_ARDUINO_MS, NULL);
        SetTimer(hwnd, 3, TIMER_METER_MS, NULL);
        return 0;
    }

    case WM_SIZE: {
        RECT rc;
        if (wParam == SIZE_MINIMIZED)
            return 0;
        GetClientRect(hwnd, &rc);
        if (rc.right <= 0 || rc.bottom <= 0)
            return 0;
        gui_layout(&g_app, rc.right, rc.bottom);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }

    case WM_ACTIVATE:
        if (LOWORD(wParam) != WA_INACTIVE)
            InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_TIMER:
        if (wParam == 1) {
            int needs_redraw = 0;
            audio_refresh_sessions();
            {
                AudioSessionInfo fresh[64];
                int fresh_count = audio_get_sessions(fresh, 64);
                if (sessions_list_changed(fresh, fresh_count)) {
                    memcpy(g_app.sessions, fresh, sizeof(AudioSessionInfo) * (size_t)fresh_count);
                    g_app.session_count = fresh_count;
                    if (g_app.picker_open_ch >= 0)
                        gui_open_picker(&g_app, g_app.picker_open_ch);
                    needs_redraw = 1;
                }
            }
            {
                int i;
                float mv;
                int mm;
                if (audio_read_master(&mv, &mm) && !g_app.master.dragging) {
                    if (mv != g_app.master.volume || mm != g_app.master.muted) {
                        g_app.master.volume = mv;
                        g_app.master.muted = mm;
                        needs_redraw = 1;
                    }
                }
                for (i = 0; i < NUM_CHANNELS; i++) {
                    float v;
                    int m;
                    if (gui_channel_is_bound(&g_app.channels[i]) &&
                        audio_read_channel(i, &v, &m)) {
                        if (!g_app.channels[i].dragging &&
                            (v != g_app.channels[i].volume || m != g_app.channels[i].muted)) {
                            g_app.channels[i].volume = v;
                            g_app.channels[i].muted = m;
                            needs_redraw = 1;
                        }
                    }
                }
            }
            if (needs_redraw)
                InvalidateRect(hwnd, NULL, FALSE);
        } else if (wParam == 2) {
            int conn = arduino_is_connected();
            int conn_changed = 0;

            if (conn != g_app.conn_ok) {
                g_app.conn_ok = conn;
                conn_changed = 1;
            }
            if (conn) {
                const char *port = arduino_port_name();
                if (strcmp(g_app.conn_port, port) != 0) {
                    strncpy(g_app.conn_port, port, sizeof(g_app.conn_port) - 1);
                    g_app.conn_port[sizeof(g_app.conn_port) - 1] = '\0';
                    conn_changed = 1;
                }
            } else if (g_app.conn_port[0] != '\0') {
                g_app.conn_port[0] = '\0';
                conn_changed = 1;
            }
            if (conn_changed)
                InvalidateRect(hwnd, NULL, FALSE);
        } else if (wParam == 3) {
            int i;
            int redraw = 0;
            for (i = 0; i < NUM_CHANNELS; i++) {
                float peak = 0.0f;
                float before = g_app.channels[i].meter_level;
                if (gui_channel_is_bound(&g_app.channels[i]))
                    audio_read_peak(i, &peak);
                gui_update_meter(&g_app, i, peak);
                if (g_app.channels[i].meter_level != before)
                    redraw = 1;
            }
            {
                float peak = 0.0f;
                float before = g_app.master.meter_level;
                audio_read_master_peak(&peak);
                gui_update_master_meter(&g_app, peak);
                if (g_app.master.meter_level != before)
                    redraw = 1;
            }
            if (redraw)
                InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_MIXER_UPDATE:
        mixer_refresh_sessions();
        mixer_sync_arduino_bindings();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_ARDUINO_ASSIGN: {
        mixer_on_physical_assign((int)wParam);
        return 0;
    }

    case WM_ARDUINO_LED: {
        g_app.phys_led[0] = (int)(wParam & 0xFF);
        g_app.phys_led[1] = (int)((wParam >> 8) & 0xFF);
        g_app.phys_led[2] = (int)((wParam >> 16) & 0xFF);
        gui_apply_phys_led(&g_app);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }

    case WM_ARDUINO_VOLUME: {
        int phys = (int)wParam;
        int pct = (int)lParam;
        int logical = mixer_logical_from_physical(phys);

        if (logical == LOGICAL_MASTER) {
            int old_pct = (int)(g_app.master.volume * 100.0f + 0.5f);
            if (old_pct != pct) {
                if (abs(old_pct - pct) < 4 && pct != 0 && pct != 100)
                    return 0;
                g_app.master.volume = pct / 100.0f;
                mixer_apply_master(1);
                InvalidateRect(hwnd, NULL, FALSE);
            }
        } else if (logical >= 0 && logical < NUM_CHANNELS) {
            int old_pct = (int)(g_app.channels[logical].volume * 100.0f + 0.5f);
            if (old_pct != pct) {
                if (abs(old_pct - pct) < 4 && pct != 0 && pct != 100)
                    return 0;
                g_app.channels[logical].volume = pct / 100.0f;
                mixer_apply_channel(logical, 1);
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }

    case WM_ARDUINO_MUTE: {
        int phys = (int)wParam;
        int muted = (int)lParam;
        int logical = mixer_logical_from_physical(phys);

        if (logical == LOGICAL_MASTER) {
            if (g_app.master.muted != muted) {
                g_app.master.muted = muted ? 1 : 0;
                mixer_apply_master(1);
                InvalidateRect(hwnd, NULL, FALSE);
            }
        } else if (logical >= 0 && logical < NUM_CHANNELS &&
                   g_app.channels[logical].muted != muted) {
            g_app.channels[logical].muted = muted ? 1 : 0;
            mixer_apply_channel(logical, 1);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_LBUTTONDOWN: {
        int ch, part, popup_item;
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);

        if (gui_hit_test(&g_app, x, y, &ch, &part, &popup_item)) {
            if (part == GUI_PART_POPUP) {
                mixer_on_session_select(ch, popup_item);
                return 0;
            }
            if (part == GUI_PART_PICKER) {
                if (g_app.picker_open_ch == ch)
                    gui_close_picker(&g_app);
                else
                    gui_open_picker(&g_app, ch);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (part == GUI_PART_MASTER_FADER) {
                g_app.master.dragging = 1;
                SetCapture(hwnd);
                g_app.master.volume = gui_y_to_volume(&g_app.master.fader_rect, y);
                mixer_apply_master(0);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (part == GUI_PART_MASTER_MUTE) {
                g_app.master.muted = !g_app.master.muted;
                mixer_apply_master(0);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (part == GUI_PART_MASTER_ASSIGN) {
                mixer_start_assign(LOGICAL_MASTER);
                return 0;
            }
            if (part == GUI_PART_ASSIGN) {
                mixer_start_assign(ch);
                return 0;
            }
            if (part == GUI_PART_FADER && gui_channel_is_bound(&g_app.channels[ch])) {
                g_app.channels[ch].dragging = 1;
                SetCapture(hwnd);
                g_app.channels[ch].volume = gui_y_to_volume(&g_app.channels[ch].fader_rect, y);
                mixer_apply_channel(ch, 0);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (part == GUI_PART_MUTE && gui_channel_is_bound(&g_app.channels[ch])) {
                g_app.channels[ch].muted = !g_app.channels[ch].muted;
                mixer_apply_channel(ch, 0);
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
        }

        if (g_app.picker_open_ch >= 0) {
            gui_close_picker(&g_app);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        if (g_app.assign_target >= 0) {
            gui_cancel_assign(&g_app);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_MOUSEWHEEL: {
        if (g_app.picker_open_ch >= 0) {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
            gui_picker_scroll(&g_app, -delta);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_MOUSEMOVE: {
        int ch, part, popup_item;
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);
        int redraw = 0;

        for (ch = 0; ch < NUM_CHANNELS; ch++) {
            int hover_p = PtInRect(&g_app.channels[ch].picker_rect, (POINT){x, y});
            int hover_m = gui_channel_is_bound(&g_app.channels[ch]) &&
                          PtInRect(&g_app.channels[ch].mute_rect, (POINT){x, y});
            int hover_a = PtInRect(&g_app.channels[ch].assign_rect, (POINT){x, y});
            if (hover_p != g_app.channels[ch].hover_picker) {
                g_app.channels[ch].hover_picker = hover_p;
                redraw = 1;
            }
            if (hover_m != g_app.channels[ch].hover_mute) {
                g_app.channels[ch].hover_mute = hover_m;
                redraw = 1;
            }
            if (hover_a != g_app.channels[ch].hover_assign) {
                g_app.channels[ch].hover_assign = hover_a;
                redraw = 1;
            }
        }

        {
            int hover_m = PtInRect(&g_app.master.mute_rect, (POINT){x, y});
            int hover_a = PtInRect(&g_app.master.assign_rect, (POINT){x, y});
            if (hover_m != g_app.master.hover_mute) {
                g_app.master.hover_mute = hover_m;
                redraw = 1;
            }
            if (hover_a != g_app.master.hover_assign) {
                g_app.master.hover_assign = hover_a;
                redraw = 1;
            }
        }

        if (g_app.picker_open_ch >= 0) {
            int item = -1;
            if (gui_hit_test(&g_app, x, y, &ch, &part, &popup_item) && part == GUI_PART_POPUP)
                item = popup_item;
            if (item != g_app.picker_hover_item) {
                g_app.picker_hover_item = item;
                redraw = 1;
            }
        }

        if (g_app.master.dragging) {
            g_app.master.volume = gui_y_to_volume(&g_app.master.fader_rect, y);
            mixer_apply_master(0);
            redraw = 1;
        } else if (gui_hit_test(&g_app, x, y, &ch, &part, &popup_item) &&
            part == GUI_PART_FADER && ch >= 0 && g_app.channels[ch].dragging) {
            g_app.channels[ch].volume = gui_y_to_volume(&g_app.channels[ch].fader_rect, y);
            mixer_apply_channel(ch, 0);
            redraw = 1;
        }

        if (redraw)
            InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }

    case WM_LBUTTONUP:
        if (GetCapture() == hwnd) {
            int i;
            ReleaseCapture();
            g_app.master.dragging = 0;
            for (i = 0; i < NUM_CHANNELS; i++)
                g_app.channels[i].dragging = 0;
        }
        return 0;

    case WM_ERASEBKGND: {
        HDC hdc = (HDC)wParam;
        RECT rc;
        if (g_bg_brush && GetClientRect(hwnd, &rc) && rc.right > 0 && rc.bottom > 0) {
            FillRect(hdc, &rc, g_bg_brush);
            return 1;
        }
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        HDC memdc;
        HBITMAP bmp;
        HBITMAP oldbmp;

        GetClientRect(hwnd, &rc);
        if (rc.right <= 0 || rc.bottom <= 0) {
            EndPaint(hwnd, &ps);
            return 0;
        }

        memdc = CreateCompatibleDC(hdc);
        if (!memdc) {
            EndPaint(hwnd, &ps);
            return 0;
        }

        bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        if (!bmp) {
            DeleteDC(memdc);
            EndPaint(hwnd, &ps);
            return 0;
        }
        oldbmp = (HBITMAP)SelectObject(memdc, bmp);

        g_app.conn_ok = arduino_is_connected();
        if (g_app.conn_ok)
            strncpy(g_app.conn_port, arduino_port_name(), sizeof(g_app.conn_port) - 1);
        else
            g_app.conn_port[0] = '\0';
        g_app.conn_port[sizeof(g_app.conn_port) - 1] = '\0';

        gui_paint(memdc, &g_app, &rc);

        BitBlt(hdc, 0, 0, rc.right, rc.bottom, memdc, 0, 0, SRCCOPY);
        SelectObject(memdc, oldbmp);
        DeleteObject(bmp);
        DeleteDC(memdc);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        KillTimer(hwnd, 1);
        KillTimer(hwnd, 2);
        KillTimer(hwnd, 3);
        gui_icons_shutdown();
        arduino_shutdown();
        audio_shutdown();
        DeleteObject(g_app.font_brand);
        DeleteObject(g_app.font_subtitle);
        DeleteObject(g_app.font_label);
        DeleteObject(g_app.font_small);
        DeleteObject(g_app.font_value);
        if (g_bg_brush) {
            DeleteObject(g_bg_brush);
            g_bg_brush = NULL;
        }
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
    WNDCLASSEXA wc = {0};
    HWND hwnd;
    MSG msg;

    (void)hPrevInstance;
    (void)lpCmdLine;

    wc.cbSize = sizeof(wc);
    wc.style = 0;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    g_bg_brush = CreateSolidBrush(CLR_BG);
    wc.hbrBackground = g_bg_brush;
    wc.lpszClassName = g_class_name;
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);

    if (!RegisterClassExA(&wc))
        return 1;

    hwnd = CreateWindowExA(0, g_class_name, "Arduino Mixer v" APP_VERSION,
        WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 1320, 700,
        NULL, NULL, hInstance, NULL);

    if (!hwnd)
        return 1;

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}
