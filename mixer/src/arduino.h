#ifndef MIXER_ARDUINO_H
#define MIXER_ARDUINO_H

#include "common.h"

int arduino_init(HWND hwnd);
void arduino_shutdown(void);
void arduino_send_channel(int channel, float volume, int muted);
void arduino_send_assign(int enable);
void arduino_send_binding(int physical, int logical);
int arduino_is_connected(void);
const char *arduino_port_name(void);

#endif
