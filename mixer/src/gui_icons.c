#include "gui_icons.h"

#include <shellapi.h>
#include <stdio.h>
#include <string.h>

#define ICON_CACHE_MAX 96
#define ICON_SIZE 16

typedef struct IconCacheEntry {
    char key[MAX_PATH];
    HICON icon;
} IconCacheEntry;

static IconCacheEntry g_cache[ICON_CACHE_MAX];
static int g_cache_count = 0;

static HICON cache_lookup(const char *key)
{
    int i;
    for (i = 0; i < g_cache_count; i++) {
        if (_stricmp(g_cache[i].key, key) == 0)
            return g_cache[i].icon;
    }
    return NULL;
}

static void cache_store(const char *key, HICON icon)
{
    if (!icon || !key || !key[0])
        return;
    if (g_cache_count < ICON_CACHE_MAX) {
        strncpy(g_cache[g_cache_count].key, key, MAX_PATH - 1);
        g_cache[g_cache_count].icon = icon;
        g_cache_count++;
    }
}

static HICON load_icon_from_spec(const char *spec)
{
    char path[MAX_PATH];
    char *comma;
    int index = 0;
    HICON large = NULL;
    HICON small = NULL;
    SHFILEINFOA sfi;

    if (!spec || !spec[0])
        return NULL;

    strncpy(path, spec, MAX_PATH - 1);
    path[MAX_PATH - 1] = '\0';
    comma = strrchr(path, ',');
    if (comma) {
        *comma = '\0';
        index = atoi(comma + 1);
    }

    if (ExtractIconExA(path, index, &large, &small, 1) > 0) {
        if (large)
            DestroyIcon(large);
        if (small)
            return small;
    }

    memset(&sfi, 0, sizeof(sfi));
    if (SHGetFileInfoA(path, 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_SMALLICON))
        return sfi.hIcon;

    return NULL;
}

void gui_icons_init(void)
{
    g_cache_count = 0;
}

void gui_icons_shutdown(void)
{
    int i;
    for (i = 0; i < g_cache_count; i++) {
        if (g_cache[i].icon)
            DestroyIcon(g_cache[i].icon);
        g_cache[i].icon = NULL;
        g_cache[i].key[0] = '\0';
    }
    g_cache_count = 0;
}

HICON gui_icons_get(const char *icon_path, const char *exe_path)
{
    const char *key = (icon_path && icon_path[0]) ? icon_path :
                      (exe_path && exe_path[0]) ? exe_path : NULL;
    HICON icon;

    if (!key)
        return NULL;

    icon = cache_lookup(key);
    if (icon)
        return icon;

    if (icon_path && icon_path[0]) {
        icon = load_icon_from_spec(icon_path);
        if (icon) {
            cache_store(key, icon);
            return icon;
        }
    }

    if (exe_path && exe_path[0]) {
        icon = load_icon_from_spec(exe_path);
        if (icon) {
            cache_store(key, icon);
            return icon;
        }
    }

    return NULL;
}

HICON gui_icons_get_session(const AudioSessionInfo *session)
{
    if (!session)
        return NULL;
    return gui_icons_get(session->icon_path, session->exe_path);
}

HICON gui_icons_get_channel(const Channel *ch)
{
    if (!ch)
        return NULL;
    return gui_icons_get(ch->icon_path, ch->exe_path);
}
