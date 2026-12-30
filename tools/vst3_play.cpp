// vst3_play.cpp - test BBrigadier.vst3 through the VST3 API, no DAW (built by desktop/CMakeLists.txt: target bb_vst3_play; the
// Windows one runs under wine).   vst3_play <BBrigadier.vst3>      exit 1 if a check fails
// Checks: what hosts list (names, hidden switches), typed values, that pitch bend / mod wheel / aftertouch arrive through the VST3
// controller parameters, that automation of the hidden AMP ENV switch still works, state round trip.
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "public.sdk/source/common/memorystream.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <tuple>
#include <cstdio>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
using namespace Steinberg;
using namespace Steinberg::Vst;

static std::string str(const TChar* s) { std::string o; for (; *s; ++s) o += *s < 128 ? (char)*s : '?'; return o; }
static constexpr double kPi = 3.14159265358979323846;
static int fails = 0;
static void check(bool ok, const char* what, const std::string& more = "") { std::printf("%-4s %s%s%s\n", ok ? "ok" : "FAIL", what, more.empty() ? "" : ": ", more.c_str()); fails += !ok; }

struct Inst
{
    static constexpr double kFs = 48000.0; static constexpr int kN = 256;
    IPtr<IComponent> comp; FUnknownPtr<IEditController> ctl; FUnknownPtr<IAudioProcessor> proc; FUnknownPtr<IMidiMapping> map;
    std::map<std::string, ParameterInfo> byName;
    Inst(const VST3::Hosting::PluginFactory& f, FUnknown* host) : comp(make(f)), ctl(comp), proc(comp)
    {
        if (!comp || comp->initialize(host) != kResultOk || !ctl || !proc) { std::printf("FAIL no component\n"); std::exit(1); }
        map = FUnknownPtr<IMidiMapping>(comp);                       // (the wrapper offers it once initialised, not before)
        SpeakerArrangement in[2] = { SpeakerArr::kStereo, SpeakerArr::kStereo }, out = SpeakerArr::kStereo;
        proc->setBusArrangements(in, comp->getBusCount(kAudio, kInput), &out, 1);
        ProcessSetup ps{ kRealtime, kSample32, kN, kFs };
        proc->setupProcessing(ps);
        for (int32 b = 0; b < comp->getBusCount(kAudio, kInput); ++b) comp->activateBus(kAudio, kInput, b, true);
        comp->activateBus(kAudio, kOutput, 0, true); comp->activateBus(kEvent, kInput, 0, true);
        for (int32 i = 0; i < ctl->getParameterCount(); ++i) { ParameterInfo pi{}; ctl->getParameterInfo(i, pi); byName[str(pi.title)] = pi; }
        comp->setActive(true); proc->setProcessing(true);
    }
    ~Inst() { proc->setProcessing(false); comp->setActive(false); comp->terminate(); }
    static IPtr<IComponent> make(const VST3::Hosting::PluginFactory& f)
    {
        for (auto& c : f.classInfos()) if (c.category() == kVstAudioEffectClass) return f.createInstance<IComponent>(c.ID());
        return nullptr;
    }
    ParamID id(const std::string& n) { auto i = byName.find(n); if (i == byName.end()) { std::printf("FAIL no parameter %s\n", n.c_str()); std::exit(1); } return i->second.id; }
    // plays; notes / values sent in the first block
    std::vector<float> run(double seconds, std::vector<int> on, std::vector<std::pair<ParamID, double>> vals = {}, std::vector<int> off = {})
    {
        std::vector<float> o; bool first = true;
        HostProcessData d; d.prepare(*comp, kN, kSample32); d.numSamples = kN; d.processMode = kRealtime;
        for (int done = 0; done < (int)(seconds * kFs); done += kN, first = false)
        {
            EventList ev; ParameterChanges pc, po;
            if (first)
            {
                for (int k : on) { Event e{}; e.type = Event::kNoteOnEvent; e.noteOn = { 0, (int16)k, 0.0f, 0.8f, 0, -1 }; ev.addEvent(e); }
                for (int k : off) { Event e{}; e.type = Event::kNoteOffEvent; e.noteOff = { 0, (int16)k, 0.0f, -1, 0.0f }; ev.addEvent(e); }
                for (auto& [p, v] : vals) { int32 ix = 0; if (auto* q = pc.addParameterData(p, ix)) q->addPoint(0, v, ix); }
            }
            d.inputEvents = &ev; d.inputParameterChanges = &pc; d.outputParameterChanges = &po;
            for (int32 b = 0; b < d.numInputs; ++b) for (int32 c = 0; c < d.inputs[b].numChannels; ++c) std::fill_n(d.inputs[b].channelBuffers32[c], kN, 0.0f);
            proc->process(d);
            o.insert(o.end(), d.outputs[0].channelBuffers32[0], d.outputs[0].channelBuffers32[0] + kN);
        }
        return o;
    }
    ParamID cc(int c) { ParamID p = kNoParamId; if (!map || map->getMidiControllerAssignment(0, 0, (CtrlNumber)c, p) != kResultOk) std::printf("FAIL controller %d is not mapped\n", c), ++fails; return p; }
};
static double rms(const std::vector<float>& x, double from = 0.0) { double s = 0; size_t a = (size_t)(from * x.size()); for (size_t i = a; i < x.size(); ++i) s += x[i] * x[i]; return std::sqrt(s / (double)(x.size() - a)); }
static double db(double a, double b) { return 20.0 * std::log10((a + 1e-9) / (b + 1e-9)); }
// strength at f
static double tone(const std::vector<float>& x, double f)
{
    const size_t a = x.size() / 2; double c = 0, s = 0;
    for (size_t i = a; i < x.size(); ++i) { const double w = 0.5 - 0.5 * std::cos(2 * kPi * (double)(i - a) / (double)(x.size() - a)), p = 2 * kPi * f * (double)i / Inst::kFs; c += w * x[i] * std::cos(p); s += w * x[i] * std::sin(p); }
    return std::sqrt(c * c + s * s) / (double)(x.size() - a);
}
int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    std::string err; auto mod = VST3::Hosting::Module::create(argv[1], err);
    if (!mod) { std::printf("FAIL load: %s\n", err.c_str()); return 1; }
    HostApplication host;
    auto fresh = [&] { return std::make_unique<Inst>(mod->getFactory(), &host); };
    {   // what a host lists
        auto p = fresh(); std::set<std::string> names; int midi = 0, dup = 0, hiddenAuto = 0;
        for (int32 i = 0; i < p->ctl->getParameterCount(); ++i)
        {
            ParameterInfo pi{}; p->ctl->getParameterInfo(i, pi); const std::string n = str(pi.title);
            dup += !names.insert(n).second; midi += n.rfind("Ch ", 0) == 0;
            hiddenAuto += (pi.flags & ParameterInfo::kIsHidden) && (pi.flags & ParameterInfo::kCanAutomate);
        }
        check(dup == 0, "every parameter has its own name", std::to_string(names.size()) + " names, " + std::to_string(midi) + " MIDI controllers, " + std::to_string(dup) + " repeated");
        check(names.count("Ch 1 CC 74") && names.count("Ch 16 Pitch Bend") && names.count("Ch 2 Aftertouch"), "MIDI controllers are named");
        auto fl = [&](const char* n) { p->id(n); return p->byName[n].flags; };
        bool hid = true; for (const char* n : { "A Amp Env", "B Amp Env", "Skin", "CPU Notice", "Dice", "CPU Load", "FX More Page" }) hid &= (fl(n) & ParameterInfo::kIsHidden) != 0;
        check(hid && !hiddenAuto, "the old Amp Env and the display's parameters are hidden");
        check((fl("A Amp Amount") & ParameterInfo::kCanAutomate) && !(fl("A Amp Amount") & ParameterInfo::kIsHidden), "Amp Amount is shown");
        // typed values
        auto typed = [&](const char* n, const char* t) {
            String128 s{}, back{}; for (int i = 0; t[i]; ++i) s[i] = (TChar)t[i];
            ParamValue v = -1; if (p->ctl->getParamValueByString(p->id(n), s, v) != kResultOk) return std::string("refused");
            p->ctl->getParamStringByValue(p->id(n), v, back); return str(back); };
        std::string got; bool ok = true;
        for (auto [n, t, want] : { std::tuple{ "A Fb Cut", "4 kHz", "4.0 kHz" }, std::tuple{ "A Fb Cut", "4000", "4.0 kHz" }, std::tuple{ "A Level Out", "-26 dB", "-26.0 dB" }, std::tuple{ "A Attack", "1.5 s", "1.50 s" }, std::tuple{ "A Fb Cut", "4k", "4.0 kHz" } })
        { const std::string g = typed(n, t); got += std::string(t) + " > " + g + "  "; ok &= g == want; }
        check(ok, "typed values", got);
    }
    // a plain, held, ringing note
    auto sound = [&](Inst& p, std::vector<std::pair<ParamID, double>> v) {
        for (auto [n, x] : { std::pair{ "B Voices", 0.0 }, std::pair{ "A Analog", 0.0 }, std::pair{ "A Sustain", 100.0 / 100.0 }, std::pair{ "A BBD Hiss", 0.0 }, std::pair{ "A Attack", 0.0 } }) v.push_back({ p.id(n), x });
        p.run(0.1, {}, v); };
    {
        auto p = fresh(); sound(*p, {});
        p->run(0.4, { 57 }); const auto a = p->run(0.6, {}), b = p->run(0.6, {}, { { p->cc(kPitchBend), 1.0 } });      // A3 = 220 Hz, bend range 2
        const double up = 220.0 * std::pow(2.0, 2.0 / 12.0);
        check(db(tone(a, 220), tone(a, up)) > 20 && db(tone(b, up), tone(b, 220)) > 20, "pitch bend arrives", std::to_string(db(tone(b, up), tone(b, 220))) + " dB for the bent note");
    }
    // MOD 1: source > LEVEL OUT (a target is the lane parameter's number), full depth down
    auto routed = [&](const char* what, double source, int ctrl) {
        auto p = fresh(); const int level = (int)p->id("A Level Out");
        sound(*p, { { p->id("A Mod 1 Source"), source / p->byName["A Mod 1 Source"].stepCount }, { p->id("A Mod 1 Target"), (level + 1.0) / p->byName["A Mod 1 Target"].stepCount }, { p->id("A Mod 1 Depth"), 0.0 } });
        p->run(0.4, { 57 }); const double a = rms(p->run(0.5, {})), b = rms(p->run(1.5, {}, { { p->cc(ctrl), 1.0 } }), 0.7);
        check(db(b, a) < -12, what, std::to_string(db(b, a)) + " dB"); };
    routed("mod wheel arrives", 7, kCtrlModWheel);
    routed("aftertouch arrives", 8, kAfterTouch);
    {   // the hidden switch: automation of an old project
        auto level = [&](double on) { auto p = fresh(); sound(*p, { { p->id("A Amp Sustain"), 0.0 }, { p->id("A Amp Decay"), 0.0 }, { p->id("A Amp Env"), on } }); p->run(0.5, { 57 }); return rms(p->run(0.5, {})); };
        const double off = level(0.0), on = level(1.0);
        check(off > 1e-3 && db(on, off) < -40, "automation of the hidden Amp Env still works", std::to_string(db(on, off)) + " dB");
    }
    {   // state
        auto p = fresh(), q = fresh();
        p->run(0.05, {}, { { p->id("A Fold"), 0.42 }, { p->id("B Voices"), 0.5 }, { p->id("Delay Fb"), 0.3 }, { p->id("A Amp Env"), 1.0 } });
        MemoryStream s; p->comp->getState(&s); s.seek(0, IBStream::kIBSeekSet, nullptr);
        q->comp->setState(&s); s.seek(0, IBStream::kIBSeekSet, nullptr); q->ctl->setComponentState(&s);
        auto v = [&](Inst& i, const char* n) { return i.ctl->getParamNormalized(i.id(n)); };
        check(std::fabs(v(*q, "A Fold") - 0.42) < 1e-4 && std::fabs(v(*q, "Delay Fb") - 0.3) < 1e-4 && v(*q, "A Amp Amount") > 0.999, "state: values back, Amp Env On comes back as Amp Amount 100 %");
    }
    std::printf("%d failures\n", fails);
    return fails ? 1 : 0;
}
