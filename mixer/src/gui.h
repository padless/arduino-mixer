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
    int picker_hover_item;
    RECT picker_popup_rect;
    HFONT font_main;
    HFONT font_small;
    int header_h;
    int footer_h;
    int strip_w;
    int strip_gap;
} MixerApp;

void gui_layout(MixerApp *app, int width, int height);
void gui_paint(HDC hdc, MixerApp *app, const RECT *client);
int gui_hit_test(MixerApp *app, int x, int y, int *out_channel, int *out_part, int *out_popup_item);
float gui_y_to_volume(const RECT *track, int y);
int gui_volume_to_y(const RECT *track, float volume);
int gui_channel_is_bound(const Channel *ch);
void gui_close_picker(MixerApp *app);
void gui_open_picker(MixerApp *app, int channel);
void gui_update_meter(MixerApp *app, int channel, float peak);
void gui_update_master_meter(MixerApp *app, float peak);

#endif
