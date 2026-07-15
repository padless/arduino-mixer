#ifndef MIXER_DEBUG_LOG_H
#define MIXER_DEBUG_LOG_H

#include <stdio.h>
#include <windows.h>

static inline void debug_log(const char *hypothesisId, const char *location,
                             const char *message, const char *data_json)
{
    FILE *f;
    // #region agent log
    f = fopen("e:\\projects\\c\\debug-0c734f.log", "a");
    if (f) {
        fprintf(f,
                "{\"sessionId\":\"0c734f\",\"hypothesisId\":\"%s\",\"location\":\"%s\","
                "\"message\":\"%s\",\"data\":%s,\"timestamp\":%llu}\n",
                hypothesisId, location, message, data_json,
                (unsigned long long)GetTickCount64());
        fclose(f);
    }
    // #endregion
}

#endif
