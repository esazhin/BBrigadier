// editor_png.cpp - render the ExciteBBD editor headless (no window, no host) and drive it with a script:
//   editor_png <out.png> [script]
//   script items, space separated:  c<x>,<y> click   r<x>,<y> right-click   d<x>,<y>,<x2>,<y2> drag   w<x>,<y>,<dir> wheel
//                                    e escape        v<id> print a parameter      P print the preset   L<n> show lane n
//                                    n<note> play the note for 0.3 s (the meters show it)
//                                    k<text> type (\\ = space)   K<code> a key: 8 backspace, 13 return, 27 escape
// User presets go to $BBRIGADIER_USER_PRESETS (set it: the real folder otherwise)
// coordinates are the editor's own (1480 x 880).
#define EXCITEBBD_DESKTOP 1
#include "ExciteBBD.cpp"
#include "editor_bind.h"
#include <cstdio>
#include <sstream>

int main(int argc, char** argv)
{
    if (argc < 2) { std::fprintf(stderr, "usage: editor_png <out.png> [script]\n"); return 1; }
    ExciteBBD eng; eng.setProgram(0);
    int prog = 0;
    UserPresets user;
    ebui::Ui ui(ebui::bindEngine(&eng, [&](int i, float v) { eng.setNormalised(i, v); }, [](int, bool) {},
                                 [&] { return prog; }, [&](int k) { prog = k; eng.setProgram(k); }, &user,
                                 [&](UserPresets::Item it) { user.setCurrent(it); presetfile::Entry e; if (presetfile::parse(it.path, e)) eng.loadPresetValues(eng.presetValues(e)); }),
                ebui::excSections(), ebui::excFrame());
    std::istringstream in(argc > 2 ? argv[2] : "");
    std::string t;
    while (in >> t)
    {
        double a = 0, b = 0, c = 0, d = 0;
        switch (t[0])
        {
            case 'c': std::sscanf(t.c_str() + 1, "%lf,%lf", &a, &b); ui.mouseDown(a, b, 1, false); ui.mouseUp(); break;
            case 'r': std::sscanf(t.c_str() + 1, "%lf,%lf", &a, &b); ui.mouseDown(a, b, 3, false); ui.mouseUp(); break;
            case 'd': std::sscanf(t.c_str() + 1, "%lf,%lf,%lf,%lf", &a, &b, &c, &d); ui.mouseDown(a, b, 1, false); ui.mouseDrag(c, d); ui.mouseUp(); break;
            case 'w': std::sscanf(t.c_str() + 1, "%lf,%lf,%lf", &a, &b, &c); ui.wheel(a, b, (int)c, false); break;
            case 'e': ui.escape(); break;
            case 'k': for (size_t i = 1; i < t.size(); ++i) ui.key(t[i] == '\\' ? ' ' : t[i]); break;
            case 'K': ui.key(std::atoi(t.c_str() + 1)); break;
            case 'v': { const int id = std::atoi(t.c_str() + 1); std::printf("%s = %.3f\n", eng.param(id).name.c_str(), eng.get(id)); break; }
            case 'L': ui.setLane(std::atoi(t.c_str() + 1)); break;
            case 'n':
            {
                static bool ready = false;
                if (!ready) { eng.prepare(48000.0, 128); eng.reset(); ready = true; }
                std::vector<float> bl(128), br(128), z(128, 0.0f);
                for (int done = 0; done < 14400; done += 128)
                {
                    std::fill(bl.begin(), bl.end(), 0.0f); std::fill(br.begin(), br.end(), 0.0f);
                    float* outs[2] = { bl.data(), br.data() }; const float* ins[2] = { z.data(), z.data() };
                    mpc::ProcessContext pc; pc.inputs = ins; pc.numInputs = 2; pc.outputs = outs; pc.numOutputs = 2; pc.numFrames = 128; pc.sampleRate = 48000.0;
                    mpc::MidiEvent on = mpc::MidiEvent::noteOn(0, std::atoi(t.c_str() + 1), 110, 0);
                    pc.midi = done == 0 ? &on : nullptr; pc.numMidiEvents = done == 0 ? 1 : 0;
                    eng.process(pc);
                    if ((done / 128) % 12 == 0) ui.advanceAnim(12.0 * 128.0 / 48000.0);
                }
                break;
            }
            case 'P': std::printf("preset %d: %s\n", prog, user.current().name.empty() ? eng.programName(prog) : ("user: " + user.current().name).c_str()); break;
            default: break;
        }
    }
    return ebui::renderPng(ui, argv[1]) ? 0 : 1;
}
