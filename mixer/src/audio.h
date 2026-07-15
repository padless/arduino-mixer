#ifndef MIXER_AUDIO_H
#define MIXER_AUDIO_H

#include "common.h"

typedef struct AudioSessionInfo {
    DWORD process_id;
    char process_name[MAX_PATH];
    char display_name[128];
    char exe_path[MAX_PATH];
    char icon_path[MAX_PATH];
    int active;
} AudioSessionInfo;

int audio_init(void);
void audio_shutdown(void);

int audio_get_sessions(AudioSessionInfo *out, int max_count);
int audio_set_channel_binding(int channel, DWORD process_id, const char *process_name);
int audio_apply_channel(int channel, float volume, int muted);
int audio_read_channel(int channel, float *volume, int *muted);
int audio_read_peak(int channel, float *peak);
int audio_read_master(float *volume, int *muted);
int audio_apply_master(float volume, int muted);
int audio_read_master_peak(float *peak);
void audio_refresh_sessions(void);

#endif
