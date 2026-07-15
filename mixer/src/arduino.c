#include "arduino.h"



#include <stdio.h>

#include <stdlib.h>

#include <string.h>



static HWND g_hwnd = NULL;

static HANDLE g_port = INVALID_HANDLE_VALUE;

static HANDLE g_thread = NULL;

static volatile LONG g_running = 0;

static char g_port_name[32] = "";
static int g_last_posted_vol[NUM_CHANNELS];
static int g_last_posted_mute[NUM_CHANNELS];

static int open_port_handle(const char *name)

{

    DCB dcb = {0};

    COMMTIMEOUTS timeouts = {0};

    char path[64];



    snprintf(path, sizeof(path), "\\\\.\\%s", name);

    g_port = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);

    if (g_port == INVALID_HANDLE_VALUE)

        return 0;



    dcb.DCBlength = sizeof(dcb);

    if (!GetCommState(g_port, &dcb)) {

        CloseHandle(g_port);

        g_port = INVALID_HANDLE_VALUE;

        return 0;

    }



    dcb.BaudRate = CBR_115200;

    dcb.ByteSize = 8;

    dcb.Parity = NOPARITY;

    dcb.StopBits = ONESTOPBIT;



    if (!SetCommState(g_port, &dcb)) {

        CloseHandle(g_port);

        g_port = INVALID_HANDLE_VALUE;

        return 0;

    }



    timeouts.ReadIntervalTimeout = 50;

    timeouts.ReadTotalTimeoutConstant = 50;

    timeouts.ReadTotalTimeoutMultiplier = 10;

    timeouts.WriteTotalTimeoutConstant = 50;

    timeouts.WriteTotalTimeoutMultiplier = 10;

    SetCommTimeouts(g_port, &timeouts);

    return 1;

}



static void close_port_handle(void)

{

    if (g_port != INVALID_HANDLE_VALUE) {

        CloseHandle(g_port);

        g_port = INVALID_HANDLE_VALUE;

    }

    g_port_name[0] = '\0';

}



static int read_line_timeout(char *line, int max_len, int timeout_ms)

{

    int pos = 0;

    unsigned long start = GetTickCount();



    line[0] = '\0';

    while ((int)(GetTickCount() - start) < timeout_ms) {

        char ch;

        DWORD read = 0;



        if (!ReadFile(g_port, &ch, 1, &read, NULL) || read == 0)

            continue;



        if (ch == '\n' || ch == '\r') {

            if (pos > 0) {

                line[pos] = '\0';

                return 1;

            }

            continue;

        }



        if (pos < max_len - 1)

            line[pos++] = ch;

        else

            pos = 0;

    }



    return 0;

}



static int wait_for_ready(int timeout_ms)

{

    char line[64];

    unsigned long start = GetTickCount();



    while ((int)(GetTickCount() - start) < timeout_ms) {

        if (!read_line_timeout(line, sizeof(line), 100))

            continue;

        if (strcmp(line, "READY") == 0)

            return 1;

    }

    return 0;

}



static int probe_port(const char *name)

{

    char hello[] = "HELLO\n";

    DWORD written = 0;



    if (!open_port_handle(name))

        return 0;



    PurgeComm(g_port, PURGE_RXCLEAR | PURGE_TXCLEAR);

    Sleep(600);



    if (!wait_for_ready(800)) {

        WriteFile(g_port, hello, (DWORD)strlen(hello), &written, NULL);

        if (!wait_for_ready(1000)) {

            close_port_handle();

            return 0;

        }

    } else {

        WriteFile(g_port, hello, (DWORD)strlen(hello), &written, NULL);

    }



    strncpy(g_port_name, name, sizeof(g_port_name) - 1);

    g_port_name[sizeof(g_port_name) - 1] = '\0';

    return 1;

}



static int autodetect_port(void)

{

    char name[16];

    int i;



    for (i = 1; i <= 256; i++) {

        snprintf(name, sizeof(name), "COM%d", i);

        if (probe_port(name))

            return 1;

    }

    return 0;

}



static DWORD WINAPI arduino_thread_proc(LPVOID param)

{

    char line[64];

    int pos = 0;

    (void)param;



    while (InterlockedCompareExchange(&g_running, 1, 1)) {

        if (g_port == INVALID_HANDLE_VALUE) {

            if (!autodetect_port()) {

                Sleep(1000);

                continue;

            }

            if (g_hwnd)

                InvalidateRect(g_hwnd, NULL, FALSE);

        }



        while (g_port != INVALID_HANDLE_VALUE) {

            char ch;

            DWORD read = 0;



            if (!ReadFile(g_port, &ch, 1, &read, NULL) || read == 0) {

                if (GetLastError() != ERROR_SUCCESS && GetLastError() != ERROR_TIMEOUT)

                    break;

                continue;

            }



            if (ch == '\n' || ch == '\r') {

                int ch_idx, val;

                if (pos > 0) {

                    line[pos] = '\0';

                    if (sscanf(line, "V%d:%d", &ch_idx, &val) == 2 && ch_idx >= 0 && ch_idx < NUM_CHANNELS) {
                        if (g_last_posted_vol[ch_idx] != val) {
                            g_last_posted_vol[ch_idx] = val;
                            PostMessage(g_hwnd, WM_ARDUINO_VOLUME, (WPARAM)ch_idx, (LPARAM)val);
                        }
                    } else if (sscanf(line, "M%d:%d", &ch_idx, &val) == 2 && ch_idx >= 0 && ch_idx < NUM_CHANNELS) {
                        int mute = val ? 1 : 0;
                        if (g_last_posted_mute[ch_idx] != mute) {
                            g_last_posted_mute[ch_idx] = mute;
                            PostMessage(g_hwnd, WM_ARDUINO_MUTE, (WPARAM)ch_idx, (LPARAM)mute);
                        }
                    } else if (sscanf(line, "A:%d", &ch_idx) == 1 && ch_idx >= 0 && ch_idx < NUM_PHYSICAL) {
                        PostMessage(g_hwnd, WM_ARDUINO_ASSIGN, (WPARAM)ch_idx, 0);
                    } else if (line[0] == 'L' && line[1] == 'S' && line[2] == ',') {
                        int s0 = 0, s1 = 0, s2 = 0;
                        if (sscanf(line, "LS,%d,%d,%d", &s0, &s1, &s2) == 3) {
                            WPARAM packed = (WPARAM)((s2 << 16) | ((s1 & 0xFF) << 8) | (s0 & 0xFF));
                            PostMessage(g_hwnd, WM_ARDUINO_LED, packed, 0);
                        }
                    } else if (strcmp(line, "READY") == 0) {
                        int i;
                        for (i = 0; i < NUM_CHANNELS; i++) {
                            g_last_posted_vol[i] = -1;
                            g_last_posted_mute[i] = -1;
                        }
                        PostMessage(g_hwnd, WM_MIXER_UPDATE, 0, 0);

                    }

                    pos = 0;

                }

            } else if (pos < (int)sizeof(line) - 1) {

                line[pos++] = ch;

            } else {

                pos = 0;

            }

        }



        close_port_handle();

        if (g_hwnd)

            InvalidateRect(g_hwnd, NULL, FALSE);

        Sleep(500);

    }

    return 0;

}



int arduino_init(HWND hwnd)
{
    int i;
    g_hwnd = hwnd;
    for (i = 0; i < NUM_CHANNELS; i++) {
        g_last_posted_vol[i] = -1;
        g_last_posted_mute[i] = -1;
    }
    InterlockedExchange(&g_running, 1);

    g_thread = CreateThread(NULL, 0, arduino_thread_proc, NULL, 0, NULL);

    return g_thread != NULL;

}



void arduino_shutdown(void)

{

    InterlockedExchange(&g_running, 0);

    if (g_thread) {

        WaitForSingleObject(g_thread, 2000);

        CloseHandle(g_thread);

        g_thread = NULL;

    }

    close_port_handle();

}



void arduino_send_channel(int channel, float volume, int muted)

{

    char buf[32];

    int pct;

    DWORD written = 0;



    if (g_port == INVALID_HANDLE_VALUE || channel < 0 || channel >= NUM_CHANNELS)

        return;



    pct = (int)(volume * 100.0f + 0.5f);

    if (pct < 0) pct = 0;

    if (pct > 100) pct = 100;

    snprintf(buf, sizeof(buf), "S,%d,%d,%d\n", channel, pct, muted ? 1 : 0);

    WriteFile(g_port, buf, (DWORD)strlen(buf), &written, NULL);

}



void arduino_send_assign(int enable)

{

    char buf[16];

    DWORD written = 0;



    if (g_port == INVALID_HANDLE_VALUE)

        return;



    if (enable)

        snprintf(buf, sizeof(buf), "ASSIGN\n");

    else

        snprintf(buf, sizeof(buf), "ASSIGN,OFF\n");

    WriteFile(g_port, buf, (DWORD)strlen(buf), &written, NULL);

}



void arduino_send_binding(int physical, int logical)

{

    char buf[24];

    DWORD written = 0;



    if (g_port == INVALID_HANDLE_VALUE || physical < 0 || physical >= NUM_PHYSICAL)

        return;



    snprintf(buf, sizeof(buf), "B,%d,%d\n", physical, logical);

    WriteFile(g_port, buf, (DWORD)strlen(buf), &written, NULL);

}



int arduino_is_connected(void)

{

    return g_port != INVALID_HANDLE_VALUE;

}



const char *arduino_port_name(void)

{

    return g_port_name;

}

