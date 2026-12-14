// editor.h - ExciteBBD's editor (desktop CLAP, Linux X11 + cairo): preset browser, LANE A / B tabs, the global
// controls (mode, split, master) in the header, and the shown lane's parameters in signal-flow order:
//   EXCITER 1 -> ENVELOPE 1, EXCITER 2 (+ blend) -> ENVELOPE 2, INPUT FILTER -> RESONATOR -> FEEDBACK,
//   MODULATION | VOICES | OUTPUT
// Kinds: knob (drag / wheel / double-click = default), selector (click / right-click), stepper (- n +), header box.
// Knobs: drag up/down (shift = fine), wheel, double-click = default. Selectors: click = next, right-click = back,
// wheel. Preset: arrows, or click the name for the list.
// The window runs on its own thread with its own X connection; edits go to the engine through EditorHost.
#pragma once
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include <windows.h>
#include <windowsx.h>
#include <cairo/cairo.h>
#else
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <cairo/cairo-xlib.h>
#undef Bool          // Xlib macros that collide with the engine's names (Param::Kind::Bool)
#undef None
#endif
#include <atomic>
#include <chrono>
#include <algorithm>
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>
#include "skin_steampunk.h"

// the editor, one file per area (desktop/editor/)
#include "editor/model.h"
#include "editor/ui.h"
#include "editor/ui_input.h"
#include "editor/ui_anim.h"
#include "editor/ui_layout.h"
#include "editor/ui_dice.h"
#include "editor/ui_draw.h"
#include "editor/ui_draw_ctl.h"
#include "editor/ui_pipes.h"
#if defined(_WIN32)
#include "editor/window_win32.h"
#else
#include "editor/window_x11.h"
#endif
#include "editor/png.h"
