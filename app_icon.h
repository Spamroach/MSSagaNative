#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <initializer_list>
#include "resource.h"

inline void set_app_icon(HWND window) {
    for (int size : {ICON_SMALL, ICON_BIG}) {
        int px = GetSystemMetrics(size == ICON_SMALL ? SM_CXSMICON : SM_CXICON);
        auto icon = LoadImageW(nullptr, MAKEINTRESOURCEW(32512),
                               IMAGE_ICON, px, px, LR_SHARED);
        if (icon) SendMessageW(window, WM_SETICON, size, reinterpret_cast<LPARAM>(icon));
    }
}
