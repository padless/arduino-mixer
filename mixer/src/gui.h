#ifndef MIXER_GUI_H
#define MIXER_GUI_H

#include "audio.h"
#include "common.h"

typedef struct MixerApp {
    HWND hwnd;
    MasterStrip master;
    Channel channels[NUM_CHANNELS];
    AudioSessionInfo sessions[64];
    int session_count;
    int picker_open_ch;
    int picker_scroll;
    int picker_hover_item;
    int assign_target;
    int logical_for_physical[NUM_PHYSICAL];
    RECT picker_popup_rect;
    HFONT font_brand;
    HFONT font_subtitle;
    HFONT font_label;
    HFONT font_small;
    HFONT font_value;
    int header_h;
    int footer_h;
    int strip_w;
    int strip_gap;
    int conn_ok;
    char conn_port[32];
    int phys_led[NUM_PHYSICAL];
    int status_fps;
    DWORD status_fps_last;
    int status_fps_frames;
} MixerApp;

void gui_layout(MixerApp *app, int width, int height);
void gui_paint(HDC hdc, MixerApp *app, const RECT *client);
int gui_hit_test(MixerApp *app, int x, int y, int *out_channel, int *out_part, int *out_popup_item);
float gui_y_to_volume(const RECT *track, int y);
int gui_volume_to_y(const RECT *track, float volume);
int gui_channel_is_bound(const Channel *ch);
void gui_close_picker(MixerApp *app);
void gui_open_picker(MixerApp *app, int channel);
void gui_cancel_assign(MixerApp *app);
void gui_picker_scroll(MixerApp *app, int delta);
int gui_physical_for_logical(const MixerApp *app, int logical);
void gui_update_meter(MixerApp *app, int channel, float peak);
void gui_update_master_meter(MixerApp *app, float peak);
void gui_apply_phys_led(MixerApp *app);
int gui_phys_is_unassigned(const MixerApp *app, int phys);
int gui_phys_display_led(const MixerApp *app, int phys);
int gui_count_active_channels(const MixerApp *app);
void gui_tick_fps(MixerApp *app);
COLORREF gui_led_state_color(int state);

#endif
