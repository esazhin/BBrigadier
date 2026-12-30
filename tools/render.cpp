// render.cpp - offline tests for the ExciteBBD engine (no host):
//   render  <program> <out.wav> [notes...]   play each note 1.2 s (gate 0.6 s) and write a WAV (48 kHz stereo)
//   pitch   [stages 0-3] [pol 0-1]            tuning error in cents across the keyboard (resonator only, long feedback)
//   bench                                     CPU: seconds of audio per second of CPU, per stage count, at several notes
#define EXCITEBBD_DESKTOP 1
#include "ExciteBBD.cpp"

#include <chrono>
#include <clocale>
#include <atomic>
#include <chrono>
#include <thread>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <memory>
#include <new>

#include "render/host.h"
#include "render/measure_delay.h"
#include "render/spectrum.h"

constexpr int kNotMine = -12345;            // a command group: not one of its commands

#include "render/cmd_play.h"
#include "render/cmd_fx.h"
#include "render/cmd_voice.h"
#include "render/cmd_filter_unison.h"
#include "render/cmd_delay.h"
#include "render/frozen_params.h"
#include "render/cmd_regress.h"
#include "render/cmd_osc.h"
#include "render/cmd_stress.h"

int main(int argc, char** argv)
{
    const std::string cmd = argc > 1 ? argv[1] : "";
    for (auto group : { cmdPlay, cmdFx, cmdVoice, cmdFilterUnison, cmdDelay, cmdRegress, cmdOsc, cmdStress })
        if (const int r = group(cmd, argc, argv); r != kNotMine) return r;
    std::fprintf(stderr, "usage: render render <program> <out.wav> [notes] | pitch [stages] [pol] | bench | randomroll [n]\n");
    return 1;
}
