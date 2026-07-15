#include "gui_icons.h"

#include <shellapi.h>
#include <stdio.h>
#include <string.h>

#define ICON_CACHE_MAX 96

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
        g_cache[g_cache_count].key[MAX_PATH - 1] = '\0';
        g_cache[g_cache_count].icon = icon;
        g_cache_count++;
    }
}

static HICON extract_icon_sized(const char *path, int index, int size)
{
    HICON icon = NULL;
    UINT got;

    if (!path || !path[0])
        return NULL;

    got = PrivateExtractIconsA(path, index, size, size, &icon, NULL, 1, 0);
    if (got > 0 && icon)
        return icon;
    return NULL;
}

static HICON load_large_icon_from_exe(const char *path)
{
    HICON icon;
    SHFILEINFOA sfi;

    icon = extract_icon_sized(path, 0, 256);
    if (icon)
        return icon;
    icon = extract_icon_sized(path, 0, 128);
    if (icon)
        return icon;
    icon = extract_icon_sized(path, 0, 64);
    if (icon)
        return icon;

    memset(&sfi, 0, sizeof(sfi));
    if (SHGetFileInfoA(path, 0, &sfi, sizeof(sfi),
                       SHGFI_ICON | SHGFI_LARGEICON | SHGFI_ADDOVERLAYS))
        return sfi.hIcon;

    return NULL;
}

static HICON load_icon_from_spec(const char *spec)
{
    char path[MAX_PATH];
    char *comma;
    int index = 0;
    HICON icon = NULL;

    if (!spec || !spec[0])
        return NULL;

    strncpy(path, spec, MAX_PATH - 1);
    path[MAX_PATH - 1] = '\0';
    comma = strrchr(path, ',');
    if (comma) {
        *comma = '\0';
        index = atoi(comma + 1);
    }

    icon = extract_icon_sized(path, index, 256);
    if (icon)
        return icon;
    icon = extract_icon_sized(path, index, 128);
    if (icon)
        return icon;
    icon = extract_icon_sized(path, index, 64);
    if (icon)
        return icon;

    return load_large_icon_from_exe(path);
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
        icon = load_large_icon_from_exe(exe_path);
        if (!icon)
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

void gui_icons_draw(HDC hdc, int x, int y, int size, HICON icon)
{
    HDC src_dc;
    HBITMAP src_bmp, old_bmp;
    BITMAPINFO bmi;
    void *bits;
    BLENDFUNCTION bf;
    int src_size;

    if (!icon || size <= 0)
        return;

    src_size = size * 3;
    if (src_size < 64)
        src_size = 64;
    if (src_size > 256)
        src_size = 256;

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = src_size;
    bmi.bmiHeader.biHeight = -src_size;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;

    src_dc = CreateCompatibleDC(hdc);
    if (!src_dc) {
        DrawIconEx(hdc, x, y, icon, size, size, 0, NULL, DI_NORMAL);
        return;
    }

    src_bmp = CreateDIBSection(src_dc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!src_bmp) {
        DeleteDC(src_dc);
        SetStretchBltMode(hdc, HALFTONE);
        SetBrushOrgEx(hdc, x, y, NULL);
        DrawIconEx(hdc, x, y, icon, size, size, 0, NULL, DI_NORMAL);
        return;
    }

    old_bmp = (HBITMAP)SelectObject(src_dc, src_bmp);
    memset(bits, 0, (size_t)src_size * (size_t)src_size * 4U);
    DrawIconEx(src_dc, 0, 0, icon, src_size, src_size, 0, NULL, DI_NORMAL);

    bf.BlendOp = AC_SRC_OVER;
    bf.BlendFlags = 0;
    bf.SourceConstantAlpha = 255;
    bf.AlphaFormat = AC_SRC_ALPHA;
    GdiAlphaBlend(hdc, x, y, size, size, src_dc, 0, 0, src_size, src_size, bf);

    SelectObject(src_dc, old_bmp);
    DeleteObject(src_bmp);
    DeleteDC(src_dc);
}
