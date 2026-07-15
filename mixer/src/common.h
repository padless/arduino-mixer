#ifndef MIXER_COMMON_H
#define MIXER_COMMON_H

#define APP_VERSION "0.3.1"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>

#define NUM_CHANNELS 6
#define NUM_PHYSICAL  3
#define LOGICAL_MASTER 6
#define NUM_LOGICAL   7

#define CLR_BG          RGB(15, 19, 27)
#define CLR_BG_TOP      RGB(20, 25, 35)
#define CLR_BG_MID      RGB(15, 19, 27)
#define CLR_BG_BOTTOM   RGB(9, 11, 17)
#define CLR_PANEL       RGB(17, 20, 27)
#define CLR_MOD_OUTER   RGB(23, 28, 37)
#define CLR_MOD_INNER   RGB(16, 21, 29)
#define CLR_MOD_MASTER  RGB(26, 22, 38)
#define CLR_METAL       RGB(34, 40, 52)
#define CLR_METAL_HI    RGB(48, 54, 68)
#define CLR_METAL_LO    RGB(22, 26, 34)
#define CLR_CARD        RGB(22, 26, 34)
#define CLR_CARD_HOVER  RGB(28, 32, 42)
#define CLR_BORDER      RGB(35, 40, 52)
#define CLR_BORDER_SOFT RGB(28, 33, 44)
#define CLR_TEXT        RGB(232, 235, 242)
#define CLR_TEXT_DIM    RGB(108, 116, 132)
#define CLR_TEXT_MUTED  RGB(72, 78, 92)
#define CLR_FADER_TRACK RGB(6, 8, 12)
#define CLR_FADER_INSET RGB(3, 4, 7)
#define CLR_FADER_CAP   RGB(0, 200, 255)
#define CLR_FADER_CAP_HI RGB(120, 230, 255)
#define CLR_MUTE_ON     RGB(180, 32, 38)
#define CLR_MUTE_OFF    RGB(14, 16, 22)
#define CLR_MUTE_LED    RGB(255, 70, 74)
#define CLR_METER_GREEN RGB(34, 197, 94)
#define CLR_METER_YEL   RGB(234, 179, 8)
#define CLR_METER_ORG   RGB(249, 115, 22)
#define CLR_METER_RED   RGB(239, 68, 68)
#define CLR_ACCENT      RGB(0, 200, 255)
#define CLR_ACCENT_GLOW RGB(0, 140, 180)
#define CLR_ACCENT2     RGB(139, 92, 246)
#define CLR_DISABLED    RGB(14, 17, 24)
#define CLR_PICKER_HOVER RGB(24, 32, 46)
#define CLR_PICKER_CARD RGB(14, 18, 26)
#define CLR_POPUP_BG    RGB(15, 18, 26)
#define CLR_MASTER_CAP  RGB(139, 92, 246)
#define CLR_MASTER_GLOW RGB(100, 60, 200)
#define CLR_ASSIGN      RGB(18, 22, 30)
#define CLR_ASSIGN_ACT  RGB(16, 36, 52)

#define MASTER_STRIP_W  108
#define MASTER_GAP      20

#define WM_MIXER_UPDATE   (WM_USER + 1)
#define WM_ARDUINO_VOLUME (WM_USER + 2)
#define WM_ARDUINO_MUTE   (WM_USER + 3)
#define WM_ARDUINO_ASSIGN (WM_USER + 4)
#define WM_ARDUINO_LED    (WM_USER + 5)

#define LED_STATE_OFF         0
#define LED_STATE_ORANGE      1
#define LED_STATE_GREEN       2
#define LED_STATE_RED         3
#define LED_STATE_CYAN        4
#define LED_STATE_MONITOR_DIM 5
#define LED_STATE_PURPLE      6
#define LED_STATE_BLUE        7

#define TIMER_REFRESH_MS  500
#define TIMER_ARDUINO_MS  50
#define TIMER_METER_MS    33

#define GUI_PART_NONE   0
#define GUI_PART_FADER  1
#define GUI_PART_MUTE   2
#define GUI_PART_PICKER  3
#define GUI_PART_POPUP   4
#define GUI_PART_MASTER_FADER  5
#define GUI_PART_MASTER_MUTE   6
#define GUI_PART_ASSIGN        7
#define GUI_PART_MASTER_ASSIGN 8

typedef struct MasterStrip {
    float volume;
    float meter_level;
    float meter_peak;
    int muted;
    int dragging;
    int hover_mute;
    int hover_assign;
    int physical_slider;
    RECT strip_rect;
    RECT meter_rect;
    RECT fader_rect;
    RECT mute_rect;
    RECT assign_rect;
} MasterStrip;

typedef struct Channel {
    float volume;
    float meter_level;
    float meter_peak;
    int muted;
    DWORD process_id;
    char process_name[MAX_PATH];
    char display_name[128];
    char exe_path[MAX_PATH];
    char icon_path[MAX_PATH];
    int dragging;
    int hover_mute;
    int hover_picker;
    int hover_assign;
    int monitoring;
    int physical_slider;
    RECT strip_rect;
    RECT picker_rect;
    RECT assign_rect;
    RECT meter_rect;
    RECT fader_rect;
    RECT mute_rect;
} Channel;

#endif
