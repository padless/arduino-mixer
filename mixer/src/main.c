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

static void mixer_apply_master(void)
{
    audio_apply_master(g_app.master.volume, g_app.master.muted);
}

static void mixer_apply_channel(int ch, int from_arduino)
{
    if (gui_channel_is_bound(&g_app.channels[ch]))
        audio_apply_channel(ch, g_app.channels[ch].volume, g_app.channels[ch].muted);
    if (!from_arduino)
        arduino_send_channel(ch, g_app.channels[ch].volume, g_app.channels[ch].muted);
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
        audio_set_channel_binding(ch, 0, NULL);
        g_app.channels[ch].process_id = 0;
        g_app.channels[ch].process_name[0] = '\0';
        g_app.channels[ch].display_name[0] = '\0';
        g_app.channels[ch].exe_path[0] = '\0';
        g_app.channels[ch].icon_path[0] = '\0';
        g_app.channels[ch].meter_level = 0.0f;
        gui_close_picker(&g_app);
        InvalidateRect(g_app.hwnd, NULL, FALSE);
        return;
    }

    {
        AudioSessionInfo *s = &g_app.sessions[popup_item - 1];
        audio_set_channel_binding(ch, s->process_id, s->process_name);
        g_app.channels[ch].process_id = s->process_id;
        strncpy(g_app.channels[ch].process_name, s->process_name, MAX_PATH - 1);
        strncpy(g_app.channels[ch].display_name, s->display_name,
                sizeof(g_app.channels[ch].display_name) - 1);
        strncpy(g_app.channels[ch].exe_path, s->exe_path, MAX_PATH - 1);
        strncpy(g_app.channels[ch].icon_path, s->icon_path, MAX_PATH - 1);
    }

    gui_close_picker(&g_app);
    if (audio_read_channel(ch, &g_app.channels[ch].volume, &g_app.channels[ch].muted))
        InvalidateRect(g_app.hwnd, NULL, FALSE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_CREATE: {
        int i;
        g_app.hwnd = hwnd;
        g_app.header_h = 48;
        g_app.footer_h = 28;
        g_app.strip_gap = 8;
        g_app.session_count = 0;
        g_app.picker_open_ch = -1;
        g_app.picker_hover_item = -1;

        g_app.master.volume = 0.75f;
        g_app.master.meter_level = 0.0f;
        g_app.master.muted = 0;
        g_app.master.dragging = 0;
        g_app.master.hover_mute = 0;

        g_app.font_main = CreateFontA(20, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                      DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                      CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");
        g_app.font_small = CreateFontA(13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                       CLEARTYPE_QUALITY, DEFAULT_PITCH, "Segoe UI");

        for (i = 0; i < NUM_CHANNELS; i++) {
            g_app.channels[i].volume = 0.75f;
            g_app.channels[i].meter_level = 0.0f;
            g_app.channels[i].muted = 0;
            g_app.channels[i].process_id = 0;
            g_app.channels[i].process_name[0] = '\0';
            g_app.channels[i].display_name[0] = '\0';
            g_app.channels[i].exe_path[0] = '\0';
            g_app.channels[i].icon_path[0] = '\0';
            g_app.channels[i].dragging = 0;
            g_app.channels[i].hover_mute = 0;
            g_app.channels[i].hover_picker = 0;
        }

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
            char status[96];
            if (arduino_is_connected())
                snprintf(status, sizeof(status), "Arduino Mixer | %s", arduino_port_name());
            else
                snprintf(status, sizeof(status), "Arduino Mixer | Arduino not connected");
            SetWindowTextA(hwnd, status);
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
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_ARDUINO_VOLUME: {
        int ch = (int)wParam;
        int pct = (int)lParam;
        if (ch >= 0 && ch < NUM_CHANNELS) {
            int old_pct = (int)(g_app.channels[ch].volume * 100.0f + 0.5f);
            if (old_pct != pct) {
                g_app.channels[ch].volume = pct / 100.0f;
                mixer_apply_channel(ch, 1);
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }

    case WM_ARDUINO_MUTE: {
        int ch = (int)wParam;
        int muted = (int)lParam;
        if (ch >= 0 && ch < NUM_CHANNELS && g_app.channels[ch].muted != muted) {
            g_app.channels[ch].muted = muted ? 1 : 0;
            mixer_apply_channel(ch, 1);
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
                mixer_apply_master();
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (part == GUI_PART_MASTER_MUTE) {
                g_app.master.muted = !g_app.master.muted;
                mixer_apply_master();
                InvalidateRect(hwnd, NULL, FALSE);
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
            if (hover_p != g_app.channels[ch].hover_picker) {
                g_app.channels[ch].hover_picker = hover_p;
                redraw = 1;
            }
            if (hover_m != g_app.channels[ch].hover_mute) {
                g_app.channels[ch].hover_mute = hover_m;
                redraw = 1;
            }
        }

        {
            int hover_m = PtInRect(&g_app.master.mute_rect, (POINT){x, y});
            if (hover_m != g_app.master.hover_mute) {
                g_app.master.hover_mute = hover_m;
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
            mixer_apply_master();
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

        gui_paint(memdc, &g_app, &rc);

        {
            char status[64];
            RECT status_rc = rc;
            status_rc.top = rc.bottom - g_app.footer_h;
            SetBkMode(memdc, TRANSPARENT);
            SetTextColor(memdc, arduino_is_connected() ? CLR_METER : CLR_TEXT_DIM);
            SelectObject(memdc, g_app.font_small);
            if (arduino_is_connected())
                snprintf(status, sizeof(status), "Arduino: %s", arduino_port_name());
            else
                snprintf(status, sizeof(status), "Arduino: not connected");
            DrawTextA(memdc, status, -1, &status_rc, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }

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
        DeleteObject(g_app.font_main);
        DeleteObject(g_app.font_small);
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

    hwnd = CreateWindowExA(0, g_class_name, "Arduino Mixer",
        WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 1080, 540,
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
