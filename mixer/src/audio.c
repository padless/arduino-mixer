#define INITGUID
#include "audio.h"

#include <audioclient.h>
#include <audiopolicy.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <psapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "debug_log.h"

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")

/* MinGW may lack session IAudioMeterInformation declarations */
#ifndef __IAudioMeterInformation_INTERFACE_DEFINED__
#define __IAudioMeterInformation_INTERFACE_DEFINED__
typedef struct IAudioMeterInformationVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *, REFIID, void **);
    ULONG (STDMETHODCALLTYPE *AddRef)(void *);
    ULONG (STDMETHODCALLTYPE *Release)(void *);
    HRESULT (STDMETHODCALLTYPE *GetPeakValue)(void *, float *);
    HRESULT (STDMETHODCALLTYPE *GetMeteringChannelCount)(void *, UINT *);
    HRESULT (STDMETHODCALLTYPE *GetChannelsPeakValues)(void *, UINT32, float *);
    HRESULT (STDMETHODCALLTYPE *QueryHardwareSupport)(void *, DWORD *);
} IAudioMeterInformationVtbl;
typedef struct IAudioMeterInformation {
    IAudioMeterInformationVtbl *lpVtbl;
} IAudioMeterInformation;
DEFINE_GUID(IID_IAudioMeterInformation, 0xC02216F6, 0x8C67, 0x4B5B, 0x9D, 0x00, 0xD0, 0x08, 0xE7, 0x3E, 0x00, 0x64);
#endif

typedef struct ChannelBinding {
    DWORD process_id;
    char process_name[MAX_PATH];
    ISimpleAudioVolume *volume_iface;
    IAudioMeterInformation *meter_iface;
    IAudioSessionControl *session_control;
} ChannelBinding;

static IMMDeviceEnumerator *g_enumerator = NULL;
static IMMDevice *g_device = NULL;
static IAudioSessionManager2 *g_session_manager = NULL;
static IAudioEndpointVolume *g_endpoint_volume = NULL;
static IAudioMeterInformation *g_endpoint_meter = NULL;
static ChannelBinding g_bindings[NUM_CHANNELS];

static void release_binding(ChannelBinding *b)
{
    if (b->volume_iface) {
        b->volume_iface->lpVtbl->Release(b->volume_iface);
        b->volume_iface = NULL;
    }
    if (b->meter_iface) {
        b->meter_iface->lpVtbl->Release(b->meter_iface);
        b->meter_iface = NULL;
    }
    if (b->session_control) {
        b->session_control->lpVtbl->Release(b->session_control);
        b->session_control = NULL;
    }
}

static void get_process_path(DWORD pid, char *path, size_t path_size)
{
    HANDLE proc;

    path[0] = '\0';
    if (pid == 0)
        return;

    proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc)
        return;

    if (!GetModuleFileNameExA(proc, NULL, path, (DWORD)path_size)) {
        DWORD size = (DWORD)path_size;
        if (!QueryFullProcessImageNameA(proc, 0, path, &size))
            path[0] = '\0';
    }
    CloseHandle(proc);
}

static void get_process_name(DWORD pid, char *out, size_t out_size)
{
    char path[MAX_PATH];
    const char *slash;

    out[0] = '\0';
    get_process_path(pid, path, sizeof(path));
    if (!path[0])
        return;

    slash = strrchr(path, '\\');
    strncpy(out, slash ? slash + 1 : path, out_size - 1);
    out[out_size - 1] = '\0';
}

static int query_version_string(void *data, const char *name, char *out, size_t out_size)
{
    UINT len = 0;
    struct LANGANDCODEPAGE {
        WORD wLanguage;
        WORD wCodePage;
    } *translate = NULL;
    char block[80];
    char *value = NULL;
    UINT i;

    if (!VerQueryValueA(data, "\\VarFileInfo\\Translation", (void **)&translate, &len) || !translate)
        return 0;

    for (i = 0; i < len / sizeof(*translate); i++) {
        snprintf(block, sizeof(block), "\\StringFileInfo\\%04x%04x\\%s",
                 translate[i].wLanguage, translate[i].wCodePage, name);
        if (VerQueryValueA(data, block, (void **)&value, &len) && value && value[0]) {
            strncpy(out, value, out_size - 1);
            out[out_size - 1] = '\0';
            return 1;
        }
    }
    return 0;
}

static void trim_string(char *s)
{
    char *end;
    size_t n;

    if (!s || !s[0])
        return;
    while (*s == ' ' || *s == '\t')
        memmove(s, s + 1, strlen(s));
    n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = '\0';
    end = s;
    while (*end) {
        if (*end == '\r' || *end == '\n')
            *end = ' ';
        end++;
    }
}

static void friendly_name_from_exe(const char *exe_path, char *out, size_t out_size)
{
    DWORD handle = 0;
    UINT size;
    void *data;
    char temp[256];

    out[0] = '\0';
    if (!exe_path || !exe_path[0])
        return;

    size = GetFileVersionInfoSizeA(exe_path, &handle);
    if (size == 0)
        return;

    data = malloc(size);
    if (!data)
        return;

    if (GetFileVersionInfoA(exe_path, 0, size, data)) {
        if (query_version_string(data, "FileDescription", temp, sizeof(temp)) ||
            query_version_string(data, "ProductName", temp, sizeof(temp))) {
            trim_string(temp);
            if (temp[0])
                strncpy(out, temp, out_size - 1);
        }
    }
    free(data);
    out[out_size - 1] = '\0';
}

static void resolve_display_name(DWORD pid, const char *exe_path, const char *session_name,
                                 char *display, size_t display_size)
{
    char from_exe[128];

    display[0] = '\0';
    if (session_name && session_name[0]) {
        strncpy(display, session_name, display_size - 1);
        display[display_size - 1] = '\0';
        trim_string(display);
    }

    if (display[0] && exe_path[0]) {
        const char *slash = strrchr(exe_path, '\\');
        const char *exe = slash ? slash + 1 : exe_path;
        if (_stricmp(display, exe) == 0)
            display[0] = '\0';
    }

    if (!display[0] && exe_path[0]) {
        friendly_name_from_exe(exe_path, from_exe, sizeof(from_exe));
        if (from_exe[0])
            strncpy(display, from_exe, display_size - 1);
    }

    if (!display[0] && exe_path[0]) {
        const char *slash = strrchr(exe_path, '\\');
        const char *exe = slash ? slash + 1 : exe_path;
        strncpy(display, exe, display_size - 1);
        char *dot = strrchr(display, '.');
        if (dot && _stricmp(dot, ".exe") == 0)
            *dot = '\0';
    }

    if (!display[0] && pid != 0)
        snprintf(display, display_size, "Process %lu", (unsigned long)pid);
    else if (!display[0])
        strncpy(display, "System Sounds", display_size);

    display[display_size - 1] = '\0';
}

static void wide_to_utf8(LPCWSTR wide, char *out, size_t out_size)
{
    if (!wide || !wide[0]) {
        out[0] = '\0';
        return;
    }
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out, (int)out_size, NULL, NULL);
    out[out_size - 1] = '\0';
}

static int session_sort_cmp(const void *a, const void *b)
{
    const AudioSessionInfo *sa = (const AudioSessionInfo *)a;
    const AudioSessionInfo *sb = (const AudioSessionInfo *)b;
    const char *na = sa->display_name[0] ? sa->display_name : sa->process_name;
    const char *nb = sb->display_name[0] ? sb->display_name : sb->process_name;
    return _stricmp(na, nb);
}

static int finalize_sessions(AudioSessionInfo *sessions, int count)
{
    int i, write;

    if (count <= 1)
        return count;

    qsort(sessions, (size_t)count, sizeof(AudioSessionInfo), session_sort_cmp);

    write = 1;
    for (i = 1; i < count; i++) {
        if (sessions[i].process_id != 0 &&
            sessions[i].process_id == sessions[i - 1].process_id) {
            continue;
        }
        if (sessions[i].process_id == 0 &&
            _stricmp(sessions[i].process_name, sessions[i - 1].process_name) == 0) {
            continue;
        }
        if (write != i)
            sessions[write] = sessions[i];
        write++;
    }
    return write;
}

static void try_bind_channel(int ch, IAudioSessionControl *control)
{
    IAudioSessionControl2 *control2 = NULL;
    ISimpleAudioVolume *volume = NULL;
    IAudioMeterInformation *meter = NULL;
    DWORD pid = 0;
    AudioSessionState state;
    char proc_name[MAX_PATH];
    HRESULT hr;

    if (g_bindings[ch].process_id == 0 && g_bindings[ch].process_name[0] == '\0')
        return;

    hr = control->lpVtbl->QueryInterface(control, &IID_IAudioSessionControl2, (void **)&control2);
    if (FAILED(hr))
        return;

    control2->lpVtbl->GetProcessId(control2, &pid);
    get_process_name(pid, proc_name, sizeof(proc_name));

    control->lpVtbl->GetState(control, &state);
    control2->lpVtbl->Release(control2);

    if (state == AudioSessionStateExpired)
        return;

    if (g_bindings[ch].process_id != 0) {
        if (pid != g_bindings[ch].process_id)
            return;
    } else if (g_bindings[ch].process_name[0] != '\0') {
        if (_stricmp(proc_name, g_bindings[ch].process_name) != 0)
            return;
    } else {
        return;
    }

    hr = control->lpVtbl->QueryInterface(control, &IID_ISimpleAudioVolume, (void **)&volume);
    if (FAILED(hr))
        return;

    control->lpVtbl->QueryInterface(control, &IID_IAudioMeterInformation, (void **)&meter);

    release_binding(&g_bindings[ch]);
    g_bindings[ch].volume_iface = volume;
    g_bindings[ch].meter_iface = meter;
    g_bindings[ch].session_control = control;
    control->lpVtbl->AddRef(control);
    g_bindings[ch].process_id = pid;
    strncpy(g_bindings[ch].process_name, proc_name, MAX_PATH - 1);
}

int audio_init(void)
{
    HRESULT hr;
    int i;

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    for (i = 0; i < NUM_CHANNELS; i++) {
        g_bindings[i].process_id = 0;
        g_bindings[i].process_name[0] = '\0';
        g_bindings[i].volume_iface = NULL;
        g_bindings[i].session_control = NULL;
    }

    hr = CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL,
                          &IID_IMMDeviceEnumerator, (void **)&g_enumerator);
    if (FAILED(hr))
        return 0;

    hr = g_enumerator->lpVtbl->GetDefaultAudioEndpoint(g_enumerator, eRender, eConsole, &g_device);
    if (FAILED(hr))
        return 0;

    hr = g_device->lpVtbl->Activate(g_device, &IID_IAudioSessionManager2, CLSCTX_ALL, NULL,
                                    (void **)&g_session_manager);
    if (FAILED(hr))
        return 0;

    g_device->lpVtbl->Activate(g_device, &IID_IAudioEndpointVolume, CLSCTX_ALL, NULL,
                               (void **)&g_endpoint_volume);
    g_device->lpVtbl->Activate(g_device, &IID_IAudioMeterInformation, CLSCTX_ALL, NULL,
                               (void **)&g_endpoint_meter);
    return g_session_manager != NULL;
}

void audio_shutdown(void)
{
    int i;

    for (i = 0; i < NUM_CHANNELS; i++)
        release_binding(&g_bindings[i]);

    if (g_endpoint_meter) {
        g_endpoint_meter->lpVtbl->Release(g_endpoint_meter);
        g_endpoint_meter = NULL;
    }
    if (g_endpoint_volume) {
        g_endpoint_volume->lpVtbl->Release(g_endpoint_volume);
        g_endpoint_volume = NULL;
    }
    if (g_session_manager) {
        g_session_manager->lpVtbl->Release(g_session_manager);
        g_session_manager = NULL;
    }
    if (g_device) {
        g_device->lpVtbl->Release(g_device);
        g_device = NULL;
    }
    if (g_enumerator) {
        g_enumerator->lpVtbl->Release(g_enumerator);
        g_enumerator = NULL;
    }
    CoUninitialize();
}

void audio_refresh_sessions(void)
{
    IAudioSessionEnumerator *enumerator = NULL;
    int count, i, ch;

    if (!g_session_manager)
        return;

    for (ch = 0; ch < NUM_CHANNELS; ch++) {
        if (g_bindings[ch].session_control) {
            AudioSessionState state;
            g_bindings[ch].session_control->lpVtbl->GetState(g_bindings[ch].session_control, &state);
            if (state == AudioSessionStateExpired)
                release_binding(&g_bindings[ch]);
        }
    }

    if (FAILED(g_session_manager->lpVtbl->GetSessionEnumerator(g_session_manager, &enumerator)))
        return;

    enumerator->lpVtbl->GetCount(enumerator, &count);
    for (i = 0; i < count; i++) {
        IAudioSessionControl *control = NULL;
        if (SUCCEEDED(enumerator->lpVtbl->GetSession(enumerator, i, &control))) {
            for (ch = 0; ch < NUM_CHANNELS; ch++)
                try_bind_channel(ch, control);
            control->lpVtbl->Release(control);
        }
    }
    enumerator->lpVtbl->Release(enumerator);
}

int audio_get_sessions(AudioSessionInfo *out, int max_count)
{
    IAudioSessionEnumerator *enumerator = NULL;
    int count = 0, total, i;

    if (!g_session_manager || !out || max_count <= 0)
        return 0;

    if (FAILED(g_session_manager->lpVtbl->GetSessionEnumerator(g_session_manager, &enumerator)))
        return 0;

    enumerator->lpVtbl->GetCount(enumerator, &total);
    for (i = 0; i < total && count < max_count; i++) {
        IAudioSessionControl *control = NULL;
        IAudioSessionControl2 *control2 = NULL;
        ISimpleAudioVolume *vol = NULL;
        AudioSessionState state;
        DWORD pid = 0;
        LPWSTR display = NULL;
        LPWSTR icon_path_w = NULL;
        char session_name[128];
        float level = 0.0f;

        if (FAILED(enumerator->lpVtbl->GetSession(enumerator, i, &control)))
            continue;

        control->lpVtbl->GetState(control, &state);
        if (state == AudioSessionStateExpired) {
            control->lpVtbl->Release(control);
            continue;
        }

        if (FAILED(control->lpVtbl->QueryInterface(control, &IID_IAudioSessionControl2, (void **)&control2))) {
            control->lpVtbl->Release(control);
            continue;
        }
        control2->lpVtbl->GetProcessId(control2, &pid);
        control2->lpVtbl->GetDisplayName(control2, &display);
        control2->lpVtbl->GetIconPath(control2, &icon_path_w);
        control2->lpVtbl->Release(control2);

        out[count].exe_path[0] = '\0';
        out[count].icon_path[0] = '\0';
        get_process_path(pid, out[count].exe_path, sizeof(out[count].exe_path));
        get_process_name(pid, out[count].process_name, MAX_PATH);

        wide_to_utf8(display, session_name, sizeof(session_name));
        if (display) {
            CoTaskMemFree(display);
            display = NULL;
        }
        wide_to_utf8(icon_path_w, out[count].icon_path, sizeof(out[count].icon_path));
        if (icon_path_w) {
            CoTaskMemFree(icon_path_w);
            icon_path_w = NULL;
        }

        out[count].process_id = pid;
        out[count].active = 1;

        resolve_display_name(pid, out[count].exe_path, session_name,
                             out[count].display_name, sizeof(out[count].display_name));

        if (out[count].process_name[0] == '\0' && out[count].display_name[0]) {
            strncpy(out[count].process_name, out[count].display_name, MAX_PATH - 1);
            out[count].process_name[MAX_PATH - 1] = '\0';
        } else if (out[count].process_name[0] == '\0' && pid != 0) {
            snprintf(out[count].process_name, MAX_PATH, "pid_%lu", (unsigned long)pid);
        } else if (out[count].process_name[0] == '\0') {
            strncpy(out[count].process_name, "System Sounds", MAX_PATH - 1);
        }

        if (SUCCEEDED(control->lpVtbl->QueryInterface(control, &IID_ISimpleAudioVolume, (void **)&vol))) {
            vol->lpVtbl->GetMasterVolume(vol, &level);
            vol->lpVtbl->Release(vol);
        }

        (void)level;
        control->lpVtbl->Release(control);
        count++;
    }

    count = finalize_sessions(out, count);

    enumerator->lpVtbl->Release(enumerator);

    // #region agent log
    {
        char buf[384];
        if (count > 0) {
            snprintf(buf, sizeof(buf),
                     "{\"total_raw\":%d,\"returned\":%d,\"first\":\"%s\",\"first_pid\":%lu}",
                     total, count, out[0].process_name, (unsigned long)out[0].process_id);
        } else {
            snprintf(buf, sizeof(buf), "{\"total_raw\":%d,\"returned\":0}", total);
        }
        debug_log("H2", "audio.c:audio_get_sessions", "session enumeration", buf);
    }
    // #endregion

    return count;
}

int audio_set_channel_binding(int channel, DWORD process_id, const char *process_name)
{
    if (channel < 0 || channel >= NUM_CHANNELS)
        return 0;

    release_binding(&g_bindings[channel]);
    g_bindings[channel].process_id = process_id;
    if (process_name)
        strncpy(g_bindings[channel].process_name, process_name, MAX_PATH - 1);
    else
        g_bindings[channel].process_name[0] = '\0';

    audio_refresh_sessions();
    return 1;
}

int audio_apply_channel(int channel, float volume, int muted)
{
    HRESULT hr;

    if (channel < 0 || channel >= NUM_CHANNELS)
        return 0;

    audio_refresh_sessions();

    if (!g_bindings[channel].volume_iface)
        return 0;

    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;

    hr = g_bindings[channel].volume_iface->lpVtbl->SetMasterVolume(
        g_bindings[channel].volume_iface, volume, NULL);
    if (FAILED(hr))
        return 0;

    hr = g_bindings[channel].volume_iface->lpVtbl->SetMute(
        g_bindings[channel].volume_iface, muted ? TRUE : FALSE, NULL);
    return SUCCEEDED(hr);
}

int audio_read_channel(int channel, float *volume, int *muted)
{
    BOOL m = FALSE;
    float v = 0.0f;

    if (channel < 0 || channel >= NUM_CHANNELS || !volume || !muted)
        return 0;

    if (!g_bindings[channel].volume_iface)
        return 0;

    if (FAILED(g_bindings[channel].volume_iface->lpVtbl->GetMasterVolume(
            g_bindings[channel].volume_iface, &v)))
        return 0;

    if (FAILED(g_bindings[channel].volume_iface->lpVtbl->GetMute(
            g_bindings[channel].volume_iface, &m)))
        return 0;

    *volume = v;
    *muted = m ? 1 : 0;
    return 1;
}

int audio_read_peak(int channel, float *peak)
{
    if (channel < 0 || channel >= NUM_CHANNELS || !peak)
        return 0;

    *peak = 0.0f;
    if (!g_bindings[channel].meter_iface)
        return 0;

    if (FAILED(g_bindings[channel].meter_iface->lpVtbl->GetPeakValue(
            g_bindings[channel].meter_iface, peak)))
        return 0;

    if (*peak < 0.0f) *peak = 0.0f;
    if (*peak > 1.0f) *peak = 1.0f;
    return 1;
}

int audio_read_master(float *volume, int *muted)
{
    BOOL m = FALSE;
    float v = 0.0f;

    if (!volume || !muted || !g_endpoint_volume)
        return 0;

    if (FAILED(g_endpoint_volume->lpVtbl->GetMasterVolumeLevelScalar(g_endpoint_volume, &v)))
        return 0;
    if (FAILED(g_endpoint_volume->lpVtbl->GetMute(g_endpoint_volume, &m)))
        return 0;

    *volume = v;
    *muted = m ? 1 : 0;
    return 1;
}

int audio_apply_master(float volume, int muted)
{
    HRESULT hr;

    if (!g_endpoint_volume)
        return 0;

    if (volume < 0.0f) volume = 0.0f;
    if (volume > 1.0f) volume = 1.0f;

    hr = g_endpoint_volume->lpVtbl->SetMasterVolumeLevelScalar(g_endpoint_volume, volume, NULL);
    if (FAILED(hr))
        return 0;

    hr = g_endpoint_volume->lpVtbl->SetMute(g_endpoint_volume, muted ? TRUE : FALSE, NULL);
    return SUCCEEDED(hr);
}

int audio_read_master_peak(float *peak)
{
    if (!peak)
        return 0;

    *peak = 0.0f;
    if (!g_endpoint_meter)
        return 0;

    if (FAILED(g_endpoint_meter->lpVtbl->GetPeakValue(g_endpoint_meter, peak)))
        return 0;

    if (*peak < 0.0f) *peak = 0.0f;
    if (*peak > 1.0f) *peak = 1.0f;
    return 1;
}
