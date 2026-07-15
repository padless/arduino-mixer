#ifndef MIXER_GUI_ICONS_H
#define MIXER_GUI_ICONS_H

#include "audio.h"
#include "common.h"

void gui_icons_init(void);
void gui_icons_shutdown(void);
HICON gui_icons_get(const char *icon_path, const char *exe_path);
HICON gui_icons_get_session(const AudioSessionInfo *session);
HICON gui_icons_get_channel(const Channel *ch);
void gui_icons_draw(HDC hdc, int x, int y, int size, HICON icon);

#endif
