#ifndef MIXER_COMMON_H
#define MIXER_COMMON_H

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>

#define NUM_CHANNELS 6

#define CLR_BG          RGB(18, 18, 22)
#define CLR_PANEL       RGB(28, 28, 34)
#define CLR_BORDER      RGB(55, 55, 65)
#define CLR_TEXT        RGB(210, 210, 215)
#define CLR_TEXT_DIM    RGB(120, 120, 130)
#define CLR_FADER_TRACK RGB(40, 40, 48)
#define CLR_FADER_CAP   RGB(0, 180, 220)
#define CLR_MUTE_ON     RGB(220, 60, 60)
#define CLR_MUTE_OFF    RGB(55, 55, 62)
#define CLR_METER       RGB(0, 200, 120)
#define CLR_METER_WARN  RGB(220, 180, 0)
#define CLR_METER_PEAK  RGB(220, 60, 60)
#define CLR_ACCENT      RGB(0, 160, 200)
#define CLR_DISABLED    RGB(32, 32, 38)
#define CLR_PICKER_HOVER RGB(50, 50, 60)
#define CLR_POPUP_BG    RGB(24, 24, 30)
#define CLR_MASTER_CAP  RGB(120, 90, 220)

#define MASTER_STRIP_W  88
#define MASTER_GAP      10

#define WM_MIXER_UPDATE   (WM_USER + 1)
#define WM_ARDUINO_VOLUME (WM_USER + 2)
#define WM_ARDUINO_MUTE   (WM_USER + 3)

#define TIMER_REFRESH_MS  500
#define TIMER_ARDUINO_MS  50
#define TIMER_METER_MS    33

#define GUI_PART_NONE   0
#define GUI_PART_FADER  1
#define GUI_PART_MUTE   2
#define GUI_PART_PICKER  3
#define GUI_PART_POPUP   4
#define GUI_PART_MASTER_FADER 5
#define GUI_PART_MASTER_MUTE  6

typedef struct MasterStrip {
    float volume;
    float meter_level;
    int muted;
    int dragging;
    int hover_mute;
    RECT strip_rect;
    RECT meter_rect;
    RECT fader_rect;
    RECT mute_rect;
} MasterStrip;

typedef struct Channel {
    float volume;
    float meter_level;
    int muted;
    DWORD process_id;
    char process_name[MAX_PATH];
    char display_name[128];
    char exe_path[MAX_PATH];
    char icon_path[MAX_PATH];
    int dragging;
    int hover_mute;
    int hover_picker;
    RECT strip_rect;
    RECT picker_rect;
    RECT meter_rect;
    RECT fader_rect;
    RECT mute_rect;
} Channel;

#endif
