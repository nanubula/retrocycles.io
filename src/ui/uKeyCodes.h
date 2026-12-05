/*
SPDX-License-Identifier: GPL-2.0-or-later

This file is part of the browser and platform additions to Armagetron Advanced.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#ifndef ArmageTron_UKEYCODES_H
#define ArmageTron_UKEYCODES_H

/* The page's name of a key (KeyboardEvent.code) and the game's key number, both ways: the browser's SDL shim and the
   desktop client's bridge share this table. The numbers are SDL 1.2's, the ones user.cfg's KEYBOARD lines hold,
   written out because the native SDL headers have other values under most of these names (rSDL.h). */

#include <cstdio>
#include <cstdlib>
#include <cstring>

struct uKeyName
{
    char const* code;
    int sym;
};

// physical key (KeyboardEvent.code) -> SDL 1.2 keysym of the US layout
static uKeyName const su_keyCodes[] = {
    {"Escape", 27}, {"Enter", 13}, {"Tab", 9}, {"Space", 32},
    {"Backspace", 8}, {"Delete", 127}, {"Insert", 277},
    {"Home", 278}, {"End", 279}, {"PageUp", 280}, {"PageDown", 281},
    {"ArrowUp", 273}, {"ArrowDown", 274}, {"ArrowLeft", 276}, {"ArrowRight", 275},
    {"ShiftLeft", 304}, {"ShiftRight", 303}, {"ControlLeft", 306},
    {"ControlRight", 305}, {"AltLeft", 308}, {"AltRight", 307},
    {"MetaLeft", 310}, {"MetaRight", 309}, {"OSLeft", 311}, {"OSRight", 312},
    {"CapsLock", 301}, {"NumLock", 300}, {"ScrollLock", 302},
    {"Pause", 19}, {"PrintScreen", 316}, {"ContextMenu", 319},
    {"Minus", 45}, {"Equal", 61}, {"BracketLeft", 91},
    {"BracketRight", 93}, {"Backslash", 92}, {"Semicolon", 59},
    {"Quote", 39}, {"Backquote", 96}, {"Comma", 44}, {"Period", 46},
    {"Slash", 47}, {"IntlBackslash", 60},
    {"Numpad0", 256}, {"Numpad1", 257}, {"Numpad2", 258}, {"Numpad3", 259},
    {"Numpad4", 260}, {"Numpad5", 261}, {"Numpad6", 262}, {"Numpad7", 263},
    {"Numpad8", 264}, {"Numpad9", 265}, {"NumpadDecimal", 266},
    {"NumpadDivide", 267}, {"NumpadMultiply", 268}, {"NumpadSubtract", 269},
    {"NumpadAdd", 270}, {"NumpadEnter", 271}, {"NumpadEqual", 272},
};

inline int su_KeySymFromCode(char const* code)
{
    size_t const len = strlen(code);
    if (len == 4 && strncmp(code, "Key", 3) == 0 && code[3] >= 'A' && code[3] <= 'Z')
        return 'a' + (code[3] - 'A');
    if (len == 6 && strncmp(code, "Digit", 5) == 0 && code[5] >= '0' && code[5] <= '9')
        return code[5];
    if (code[0] == 'F' && len >= 2 && len <= 3)
    {
        int n = atoi(code + 1);
        if (n >= 1 && n <= 15)
            return 282 + n - 1;
    }
    for (uKeyName const& k : su_keyCodes)
        if (strcmp(k.code, code) == 0)
            return k.sym;
    return 0;
}

inline char const* su_KeyCodeFromSym(int keysym)
{
    static char name[16];
    if (keysym >= 'a' && keysym <= 'z')
    {
        snprintf(name, sizeof(name), "Key%c", 'A' + (keysym - 'a'));
        return name;
    }
    if (keysym >= '0' && keysym <= '9')
    {
        snprintf(name, sizeof(name), "Digit%d", keysym - '0');
        return name;
    }
    if (keysym >= 282 && keysym <= 296)
    {
        snprintf(name, sizeof(name), "F%d", keysym - 282 + 1);
        return name;
    }
    for (uKeyName const& k : su_keyCodes)
        if (k.sym == keysym)
            return k.code;
    return "";
}

/* A key with its modifiers as the page writes it (web/page/src/platform/clipKey.ts): the modifiers Ctrl, Alt, Shift,
   then the key's code, joined by "+" ("F8", "Alt+F10", "Ctrl+Shift+KeyV"). */
struct uKeyCombo
{
    int sym = 0;
    bool ctrl = false, alt = false, shift = false;
};

//! the combination read; false (and combo empty) for text that is none, or a key the game has no number for. symOfCode
//! names the key (the desktop client: the player's layout)
inline bool su_KeyComboFromText(char const* text, uKeyCombo& combo, int (*symOfCode)(char const*) = su_KeySymFromCode)
{
    combo = uKeyCombo();
    uKeyCombo read;
    char part[32];
    for (char const* at = text ? text : ""; ; )
    {
        char const* end = strchr(at, '+');
        size_t const len = end ? size_t(end - at) : strlen(at);
        if (len == 0 || len >= sizeof(part))
            return false;
        memcpy(part, at, len);
        part[len] = 0;
        if (!end)
        {
            read.sym = symOfCode(part);
            if (read.sym == 0)
                return false;
            combo = read;
            return true;
        }
        bool* mod = strcmp(part, "Ctrl") == 0 ? &read.ctrl : strcmp(part, "Alt") == 0 ? &read.alt : strcmp(part, "Shift") == 0 ? &read.shift : nullptr;
        if (!mod || *mod)
            return false;
        *mod = true;
        at = end + 1;
    }
}

#endif
