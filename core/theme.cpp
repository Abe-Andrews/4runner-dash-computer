#include "theme.h"

#include "gfx.h"

namespace oc {

static const Theme THEMES[TH_COUNT] = {
    // name       title               ghost             ok                 warn               crit               text               info               panel           line            alertBg
    {"CLASSIC", col::amber,          rgb(26, 16, 4),   col::green,        col::yellow,       col::red,          col::grey,         col::cyan,         col::panel,     col::line,      col::red},
    {"VFD",     rgb(80, 240, 215),   rgb(6, 28, 26),   rgb(80, 240, 215), rgb(255, 190, 60), rgb(255, 70, 60),  rgb(50, 130, 120), rgb(160, 255, 240), rgb(6, 22, 22), rgb(20, 60, 56), rgb(200, 40, 30)},
    {"CRT",     rgb(90, 255, 120),   rgb(8, 34, 14),   rgb(90, 255, 120), rgb(210, 255, 150), rgb(255, 255, 255), rgb(40, 140, 60), rgb(150, 255, 170), rgb(6, 20, 8),  rgb(20, 70, 30), rgb(30, 120, 40)},
    {"NIGHT",   rgb(255, 45, 30),    rgb(30, 4, 3),    rgb(220, 35, 25),  rgb(255, 120, 60), rgb(255, 225, 205), rgb(130, 22, 16), rgb(255, 70, 50),  rgb(18, 4, 3),  rgb(64, 10, 8), rgb(140, 0, 0)},
};

static int g_theme = TH_CLASSIC;

const Theme& theme() { return THEMES[g_theme]; }
const Theme& themeAt(int id) { return THEMES[(id % TH_COUNT + TH_COUNT) % TH_COUNT]; }
void setTheme(int id) { g_theme = (id % TH_COUNT + TH_COUNT) % TH_COUNT; }
int themeId() { return g_theme; }

}  // namespace oc
