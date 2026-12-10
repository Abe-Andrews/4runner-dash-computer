// Color themes for the dashboard screens.
#pragma once
#include <stdint.h>

namespace oc {

struct Theme {
    const char* name;
    uint16_t title;  // headers, clock digits, selection
    uint16_t ghost;  // unlit 7-segment segments
    uint16_t ok;     // normal readings
    uint16_t warn;
    uint16_t crit;
    uint16_t text;   // labels, hints
    uint16_t info;   // secondary readings (outside temp, etc.)
    uint16_t panel;  // tile backgrounds
    uint16_t line;   // dividers, outlines
    uint16_t alertBg;
};

enum ThemeId { TH_CLASSIC, TH_VFD, TH_CRT, TH_NIGHT, TH_COUNT };

const Theme& theme();
const Theme& themeAt(int id);
void setTheme(int id);
int themeId();

}  // namespace oc
