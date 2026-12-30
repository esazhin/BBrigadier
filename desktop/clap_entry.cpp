// clap_entry.cpp - ExciteBBD as a CLAP plugin (Bitwig, MorningDAW, Reaper ...). The same engine as the MPC build:
// this file wraps the MPC SDK's mpc::Plugin interface (parameters, MIDI, state, programs) in CLAP.
//   parameters  floats as 0..1 (the engine's curves, text shows real values); choices / ints / switches stepped.
//               Plus PRESET (the built-in programs). Grouped into remote-control pages (Bitwig's device panel).
//   notes       one note-in port (CLAP notes or MIDI; pitch bend through MIDI).
//   audio       in: stereo "Exciter in" (the EXT IN source); out: stereo main.
//   state       the MPC chunk format + the shown preset.
//   editor      editor.h (X11 + cairo): preset browser + all parameters in signal-flow order.
#ifndef _USE_MATH_DEFINES
#define _USE_MATH_DEFINES
#endif
#include <clap/clap.h>
#include <clap/ext/remote-controls.h>
#if __has_include(<clapwrapper/vst3.h>)
#include <clapwrapper/vst3.h>
#define EXCITEBBD_HAS_VST3_EXT 1
#endif

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#define EXCITEBBD_DESKTOP 1
#include "ExciteBBD.cpp"
#include "editor_bind.h"
#include <mutex>

namespace {

struct Engine : public ExciteBBD
{
    void activate(double sr, int maxFrames)
    {
        sampleRate_ = sr; blockSize_ = maxFrames;
        prepare(sr, maxFrames); prepared_ = true;
        reset();
    }
    void run(const float* const* ins, int nIns, float* const* outs, int nOuts, int frames, const mpc::MidiEvent* midi, int nMidi, const mpc::Transport& t = {})
    {
        mpc::ScopedDenormalsOff denormalsOff;
        if (!prepared_) { prepare(sampleRate_, blockSize_ > 0 ? blockSize_ : frames); prepared_ = true; }
        if (stateLoadPending_.exchange(false, std::memory_order_acq_rel)) reset();
        for (int c = 0; c < nOuts; ++c) std::memset(outs[c], 0, sizeof(float) * (size_t)frames);
        mpc::ProcessContext ctx;
        ctx.inputs = ins; ctx.numInputs = nIns; ctx.outputs = outs; ctx.numOutputs = nOuts; ctx.numFrames = frames;
        ctx.midi = midi; ctx.numMidiEvents = nMidi; ctx.sampleRate = sampleRate_; ctx.transport = t;
        process(ctx);
    }
};

const char* const kFeatures[] = { CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_SYNTHESIZER, CLAP_PLUGIN_FEATURE_STEREO, nullptr };

const clap_plugin_descriptor_t kDesc = {
    CLAP_VERSION_INIT, "org.excitebbd.excitebbd", "BBrigadier", "esazhin", "", "", "", "1.2.0",
    "Exciter / bucket-brigade resonator synth: 2 lanes x 8 voice cards, 2 exciters per voice", kFeatures,
};

// a section title for the host: without the separator the editor puts before a value it shows in the title
inline std::string plainTitle(const char* t)
{
    std::string s = t;
    for (const char* tail : { " \u00b7 ", " " }) while (s.size() >= std::strlen(tail) && s.compare(s.size() - std::strlen(tail), std::strlen(tail), tail) == 0) s.resize(s.size() - std::strlen(tail));
    return s;
}
// remote-control pages (Bitwig's device panel, controller knobs) and host "modules": generated from the editor's
// sections, per lane (a section with more than 8 controls takes two pages)
struct PageDef { std::string section, name; int ids[8]; };
using E = ExciteBBD;
// a section's ids are lane-local on the lane pages and on extra pages marked lane (MOD), absolute elsewhere (FX)
inline bool laneLocal(const ebui::Section& sec) { return sec.page == 0 || ebui::excFrame().pages[(size_t)sec.page - 1].lane; }
inline std::vector<PageDef> makePages()
{
    std::vector<PageDef> pages;
    for (int l = 0; l < E::kLanes; ++l)
        for (const auto& sec : ebui::excSections())
            for (size_t k0 = 0; k0 < sec.ids.size() && laneLocal(sec) && !sec.slot; k0 += 8)   // routing slots: below
            {
                PageDef p; p.section = std::string("Lane ") + (char)('A' + l); p.name = plainTitle(sec.title);
                if (k0 > 0) p.name += " 2";
                for (int k = 0; k < 8; ++k) p.ids[k] = k0 + k < sec.ids.size() && sec.ids[k0 + k] >= 0 ? E::laneIndex(l, sec.ids[k0 + k]) : -1;
                pages.push_back(p);
            }
    for (int l = 0; l < E::kLanes; ++l)                                 // the routing depths, 8 to a page
        for (int m0 = 0; m0 < excite::kModSlots; m0 += 8)
        {
            PageDef p; p.section = std::string("Lane ") + (char)('A' + l); p.name = m0 ? "MOD DEPTHS 9-16" : "MOD DEPTHS 1-8";
            for (int k = 0; k < 8; ++k) p.ids[k] = E::laneIndex(l, E::modDep(m0 + k));
            pages.push_back(p);
        }
    PageDef g; g.section = "Global"; g.name = "Lanes";
    const int gi[8] = { E::kMode, E::kSplit, E::kMaster, E::laneIndex(0, E::kVoices), E::laneIndex(1, E::kVoices),
                        E::laneIndex(0, E::kLevel), E::laneIndex(1, E::kLevel), -1 };
    std::memcpy(g.ids, gi, sizeof gi);
    pages.push_back(g);
    for (const auto& sec : ebui::excSections())                       // the FX page's sections (absolute ids)
        if (!laneLocal(sec))
            for (size_t k0 = 0; k0 < sec.ids.size(); k0 += 8)
            {
                PageDef p; p.section = "FX"; p.name = plainTitle(sec.title);
                for (int k = 0; k < 8; ++k) p.ids[k] = k0 + k < sec.ids.size() ? sec.ids[k0 + k] : -1;
                pages.push_back(p);
            }
    return pages;
}
const std::vector<PageDef>& pages() { static const std::vector<PageDef> p = makePages(); return p; }
std::string moduleOf(int id)
{
    for (const auto& sec : ebui::excSections())
        if (!laneLocal(sec)) for (int x : sec.ids) if (x == id) return std::string("FX ") + plainTitle(sec.title);
    if (id >= 2 * E::kLaneParams) return "Global";
    const int l = id / E::kLaneParams, k = id % E::kLaneParams;
    for (const auto& sec : ebui::excSections())
        if (laneLocal(sec) && sec.slot && (k == sec.titleId || std::find(sec.ids.begin(), sec.ids.end(), k) != sec.ids.end()))
            return std::string(l == 0 ? "A" : "B") + " MOD";
        else if (laneLocal(sec)) for (int x : sec.ids) if (x == k && x >= 0) return std::string(l == 0 ? "A " : "B ") + plainTitle(sec.title);
    return l == 0 ? "A" : "B";
}

struct Plug
{
    clap_plugin_t plugin;
    const clap_host_t* host = nullptr;
    const clap_host_params_t* hostParams = nullptr;
    std::unique_ptr<Engine> eng;
    int nParams = 0;                     // engine parameters: CLAP id = engine index (frozen from 1.2: tools/render/frozen_params.h)
    static constexpr int kPresetId = 100000;   // PRESET: an id of its own, so that new parameters never move it
    bool validId(clap_id id) const { return id < (clap_id)nParams || id == (clap_id)kPresetId; }
    std::vector<mpc::MidiEvent> midi;
    std::vector<float> inCopy;                         // sized in activate (no allocation while processing)
    std::atomic<int> pendingProgram{ -1 };
    std::atomic<int> program{ 0 };
    UserPresets user;                                  // the user's own presets (editor only: see user_presets.h)
    std::mutex userMx; UserPresets::Item pendingUser;  // one picked in the editor, loaded on the main thread
    // the editor: its edits are reported to the host (value / gesture begin / gesture end) from process / flush
#if defined(_WIN32)
    std::unique_ptr<ebui::Win32Window> gui;
#else
    std::unique_ptr<ebui::X11Window> gui;
#endif
    struct OutEv { int type; int id; double v; };
    std::mutex outMx;
    std::vector<OutEv> outQ;
    void queue(int type, int id, double v)
    {
        { std::lock_guard<std::mutex> l(outMx); if (outQ.size() < 4096) outQ.push_back({ type, id, v }); }
        if (hostParams) hostParams->request_flush(host);
    }
    void emitQueued(const clap_output_events_t* out)
    {
        if (!out) return;
        std::unique_lock<std::mutex> l(outMx, std::try_to_lock);   // never blocks the audio thread
        if (!l.owns_lock() || outQ.empty()) return;
        for (auto& q : outQ)
        {
            if (q.type == 0)
            {
                clap_event_param_value_t e{}; e.header.size = sizeof e; e.header.space_id = CLAP_CORE_EVENT_SPACE_ID; e.header.type = CLAP_EVENT_PARAM_VALUE;
                e.param_id = (clap_id)q.id; e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1; e.value = q.v;
                out->try_push(out, &e.header);
            }
            else
            {
                clap_event_param_gesture_t e{}; e.header.size = sizeof e; e.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
                e.header.type = q.type == 1 ? CLAP_EVENT_PARAM_GESTURE_BEGIN : CLAP_EVENT_PARAM_GESTURE_END; e.param_id = (clap_id)q.id;
                out->try_push(out, &e.header);
            }
        }
        outQ.clear();
    }
    ebui::EditorHost editorHost()
    {
        return ebui::bindEngine(eng.get(),
            [this](int id, float v) { if (id < 0 || id >= nParams) return; eng->setNormalised(id, v); queue(0, id, toHost(id)); },
            [this](int id, bool on) { queue(on ? 1 : 2, id, 0.0); },
            [this] { const int q = pendingProgram.load(); return q >= 0 ? q : program.load(); },   // (the editor shows the choice at once)
            [this](int prog) { pendingProgram.store(prog); if (host) host->request_callback(host); },
            &user,
            [this](UserPresets::Item it) {
                user.setCurrent(it); pendingProgram.store(-1);
                { std::lock_guard<std::mutex> l(userMx); pendingUser = std::move(it); }
                if (host) host->request_callback(host);
            });
    }
    void applyUser()
    {
        UserPresets::Item it;
        { std::lock_guard<std::mutex> l(userMx); std::swap(it, pendingUser); }
        presetfile::Entry e;
        if (it.path.empty() || !presetfile::parse(it.path, e)) return;
        eng->loadPresetValues(eng->presetValues(e));
        if (hostParams) hostParams->rescan(host, CLAP_PARAM_RESCAN_VALUES);
    }

    static Plug* of(const clap_plugin_t* p) { return static_cast<Plug*>(p->plugin_data); }
    bool isFloat(int i) const { return eng->param(i).kind == mpc::Param::Kind::Float; }
    double toHost(int i) const { return isFloat(i) ? (double)eng->getNormalised(i) : (double)eng->get(i); }
    void fromHost(int i, double v)
    {
        if (i == kPresetId)
        {   // PRESET: only a change loads one (hosts re-send automation values; re-loading would wipe the edits)
            const int pr = (int)std::lround(v);
            if (pr == program.load()) { pendingProgram.store(-1); return; }   // (back before the other one was loaded)
            if (pr == pendingProgram.load()) return;
            pendingProgram.store(pr); if (host) host->request_callback(host); return;
        }
        if (i < 0 || i >= nParams) return;
        if (isFloat(i)) eng->setNormalised(i, (float)v); else eng->set(i, (float)v);
    }
    // (main thread) a preset that was chosen but not loaded yet
    void applyPending()
    {
        const int prog = pendingProgram.exchange(-1);
        if (prog >= 0) applyProgram(prog);
        applyUser();
    }
    void applyProgram(int prog)
    {
        if (prog < 0 || prog >= eng->numPrograms()) return;
        user.clear();
        const float quality = eng->get(Engine::kQuality);       // QUALITY is the user's choice (CPU), not the preset's
        const float skin = eng->get(Engine::kSkin);             // SKIN is the user's choice, not the preset's
        eng->setProgram(prog);
        eng->set(Engine::kQuality, quality);
        eng->set(Engine::kSkin, skin);
        program = prog;                                         // last: a new number means its sound is there (GitHub issue 6)
        if (hostParams) hostParams->rescan(host, CLAP_PARAM_RESCAN_VALUES);
    }
    // events beyond the reserved room are dropped (a push_back would allocate on the audio thread)
    void pushMidi(const mpc::MidiEvent& m) { if (midi.size() < midi.capacity()) midi.push_back(m); }
    void handleEvent(const clap_event_header_t* h)
    {
        if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) return;
        switch (h->type)
        {
            case CLAP_EVENT_PARAM_VALUE:
            {
                auto* e = reinterpret_cast<const clap_event_param_value_t*>(h);
                fromHost((int)e->param_id, e->value);
                break;
            }
            case CLAP_EVENT_NOTE_ON: case CLAP_EVENT_NOTE_OFF: case CLAP_EVENT_NOTE_CHOKE:
            {
                auto* e = reinterpret_cast<const clap_event_note_t*>(h);
                if (e->key < 0 || e->key > 127) break;
                const int ch = e->channel < 0 ? 0 : (e->channel & 15);
                const bool on = h->type == CLAP_EVENT_NOTE_ON && e->velocity > 0.0;
                pushMidi(on ? mpc::MidiEvent::noteOn(ch, (int)e->key, std::max(1, (int)std::lround(e->velocity * 127.0)), (int)h->time)
                                  : mpc::MidiEvent::noteOff(ch, (int)e->key, (int)h->time));
                break;
            }
            case CLAP_EVENT_NOTE_EXPRESSION:
            {   // CLAP pressure (hosts on the CLAP note dialect send aftertouch this way): per key -> polyphonic
                // aftertouch, for every key -> channel pressure
                auto* e = reinterpret_cast<const clap_event_note_expression_t*>(h);
                if (e->expression_id != CLAP_NOTE_EXPRESSION_PRESSURE) break;
                const int ch = e->channel < 0 ? 0 : (e->channel & 15);
                const int val = std::clamp((int)std::lround(e->value * 127.0), 0, 127);
                mpc::MidiEvent m; m.sampleOffset = (int)h->time;
                if (e->key >= 0 && e->key <= 127) { m.size = 3; m.data[0] = (uint8_t)(0xA0 | ch); m.data[1] = (uint8_t)e->key; m.data[2] = (uint8_t)val; }
                else { m.size = 2; m.data[0] = (uint8_t)(0xD0 | ch); m.data[1] = (uint8_t)val; m.data[2] = 0; }
                pushMidi(m);
                break;
            }
            case CLAP_EVENT_MIDI:
            {
                auto* e = reinterpret_cast<const clap_event_midi_t*>(h);
                mpc::MidiEvent m; m.sampleOffset = (int)h->time; m.size = 3;
                m.data[0] = e->data[0]; m.data[1] = e->data[1]; m.data[2] = e->data[2];
                pushMidi(m);
                break;
            }
            default: break;
        }
    }
};

// ---- clap_plugin ------------------------------------------------------------------------------------------------
bool pInit(const clap_plugin_t* p)
{
    Plug* s = Plug::of(p);
    s->eng = std::make_unique<Engine>();
    s->nParams = s->eng->numParams();
    s->eng->setProgram(0);                 // a new instance plays the preset it names (it had the bare defaults under preset 1's name)
    s->hostParams = static_cast<const clap_host_params_t*>(s->host->get_extension(s->host, CLAP_EXT_PARAMS));
    s->midi.reserve(4096);
    return true;
}
void pDestroy(const clap_plugin_t* p) { Plug* s = Plug::of(p); s->gui.reset(); delete s; }
bool pActivate(const clap_plugin_t* p, double sr, uint32_t, uint32_t maxFrames)
{
    Plug* s = Plug::of(p);
    s->midi.reserve(4096); s->outQ.reserve(4096);
    s->inCopy.assign(2 * (size_t)std::max<uint32_t>(maxFrames, 1), 0.0f);
    s->eng->activate(sr, (int)maxFrames);
    return true;
}
void pDeactivate(const clap_plugin_t*) {}
bool pStart(const clap_plugin_t*) { return true; }
void pStop(const clap_plugin_t*) {}
void pReset(const clap_plugin_t* p) { Plug::of(p)->eng->reset(); }

clap_process_status pProcess(const clap_plugin_t* p, const clap_process_t* pr)
{
    Plug* s = Plug::of(p);
    const int frames = (int)pr->frames_count;
    s->midi.clear();
    if (pr->in_events)
    {
        const uint32_t n = pr->in_events->size(pr->in_events);
        for (uint32_t k = 0; k < n; ++k) s->handleEvent(pr->in_events->get(pr->in_events, k));
    }
    for (auto& m : s->midi) if (m.sampleOffset >= frames) m.sampleOffset = frames > 0 ? frames - 1 : 0;
    if (pr->audio_outputs_count < 1 || !pr->audio_outputs[0].data32 || pr->audio_outputs[0].channel_count < 2) return CLAP_PROCESS_ERROR;
    mpc::Transport t;                                         // tempo for LFO / delay sync
    if (pr->transport)
    {
        const clap_event_transport_t* ct = pr->transport;
        t.valid = true;
        t.playing = (ct->flags & CLAP_TRANSPORT_IS_PLAYING) != 0;
        t.tempoValid = (ct->flags & CLAP_TRANSPORT_HAS_TEMPO) != 0;
        t.ppqValid = (ct->flags & CLAP_TRANSPORT_HAS_BEATS_TIMELINE) != 0;
        if (t.tempoValid) t.bpm = ct->tempo;
        if (t.ppqValid) t.ppqPos = (double)ct->song_pos_beats / (double)CLAP_BEATTIME_FACTOR;
    }
    // in chunks of the size given at activate: the inputs are copied first (CLAP hosts may give the same buffers for in
    // and out), the main input + the sidechain summed; a host that sends more frames than it promised gets chunks, not an
    // allocation on the audio thread. MIDI offsets are moved into each chunk (the events come in time order)
    const int cap = std::max(1, (int)s->inCopy.size() / 2);
    float* const cl = s->inCopy.data();
    float* const cr = s->inCopy.data() + cap;
    int ev = 0;
    for (int off = 0; off < frames || (frames == 0 && off == 0); off += cap)
    {
        const int n = std::min(cap, frames - off);
        std::fill(cl, cl + n, 0.0f); std::fill(cr, cr + n, 0.0f);
        for (uint32_t p = 0; p < pr->audio_inputs_count && p < 2; ++p)
        {
            const auto& in = pr->audio_inputs[p];
            if (!in.data32 || in.channel_count == 0 || !in.data32[0]) continue;
            const float* l = in.data32[0] + off;
            const float* r = (in.channel_count > 1 && in.data32[1] ? in.data32[1] : in.data32[0]) + off;
            for (int i = 0; i < n; ++i) { cl[i] += l[i]; cr[i] += r[i]; }
        }
        const float* insC[2] = { cl, cr };
        float* outs[2] = { pr->audio_outputs[0].data32[0] + off, pr->audio_outputs[0].data32[1] + off };
        const int first = ev;
        while (ev < (int)s->midi.size() && (s->midi[(size_t)ev].sampleOffset < off + n || off + n >= frames)) s->midi[(size_t)ev++].sampleOffset -= off;
        s->eng->run(insC, 2, outs, 2, n, s->midi.data() + first, ev - first, t);
        if (n <= 0) break;
    }
    s->emitQueued(pr->out_events);
    return CLAP_PROCESS_CONTINUE;
}

// ---- params -----------------------------------------------------------------------------------------------------
uint32_t parCount(const clap_plugin_t* p) { return (uint32_t)Plug::of(p)->nParams + 1; }
bool parInfo(const clap_plugin_t* p, uint32_t index, clap_param_info_t* info)
{
    Plug* s = Plug::of(p);
    if ((int)index > s->nParams) return false;
    std::memset(info, 0, sizeof *info);
    info->id = index;
    if ((int)index == s->nParams)
    {
        info->id = Plug::kPresetId;
        info->flags = CLAP_PARAM_IS_STEPPED | CLAP_PARAM_IS_ENUM | CLAP_PARAM_IS_AUTOMATABLE;
        std::snprintf(info->name, sizeof info->name, "Preset");
        std::snprintf(info->module, sizeof info->module, "Preset");
        info->min_value = 0; info->max_value = s->eng->numPrograms() - 1; info->default_value = 0;
        return true;
    }
    const mpc::Param& q = s->eng->param((int)index);
    std::snprintf(info->name, sizeof info->name, "%s", q.name.c_str());
    std::snprintf(info->module, sizeof info->module, "%s", moduleOf((int)index).c_str());
    if (q.kind == mpc::Param::Kind::Float) { info->min_value = 0.0; info->max_value = 1.0; info->default_value = q.toNormalised(q.def); }
    else
    {
        info->flags |= CLAP_PARAM_IS_STEPPED;
        if (q.kind == mpc::Param::Kind::Choice) { info->flags |= CLAP_PARAM_IS_ENUM; info->min_value = 0; info->max_value = (double)std::max<size_t>(1, q.choices.size()) - 1; }
        else { info->min_value = q.min; info->max_value = q.max; }
        info->default_value = q.def;
    }
    info->flags |= q.automatable ? CLAP_PARAM_IS_AUTOMATABLE : CLAP_PARAM_IS_HIDDEN;   // (MPC skin pages, SKIN: UI state; the old AMP ENV)
    if ((int)index == E::kCpuLoad) info->flags |= CLAP_PARAM_IS_READONLY;
    return true;
}
bool parValue(const clap_plugin_t* p, clap_id id, double* v)
{
    Plug* s = Plug::of(p);
    if ((int)id == Plug::kPresetId) { *v = s->program; return true; }
    if (!s->validId(id)) return false;
    *v = s->toHost((int)id); return true;
}
std::string textOf(Plug* s, int id, double v)
{
    if (id == Plug::kPresetId) return s->eng->programName((int)std::lround(v));
    const mpc::Param& q = s->eng->param(id);
    const float plain = q.kind == mpc::Param::Kind::Float ? q.toPlain((float)v) : (float)v;
    std::string t;
    if (!s->eng->formatValue(id, plain, t)) { t = q.display(plain); if (!q.unit.empty()) t += " " + q.unit; }
    return t;
}
bool parToText(const clap_plugin_t* p, clap_id id, double v, char* out, uint32_t size)
{
    Plug* s = Plug::of(p);
    if (!s->validId(id)) return false;
    std::snprintf(out, size, "%s", textOf(s, (int)id, v).c_str());
    return true;
}
bool parFromText(const clap_plugin_t* p, clap_id id, const char* text, double* v)
{
    Plug* s = Plug::of(p);
    if (!s->validId(id)) return false;
    if ((int)id == Plug::kPresetId)
    {
        for (int k = 0; k < s->eng->numPrograms(); ++k) if (std::strcmp(text, s->eng->programName(k)) == 0) { *v = k; return true; }
        return false;
    }
    const int i = (int)id;
    const mpc::Param& q = s->eng->param(i);
    if (q.kind == mpc::Param::Kind::Choice)
        for (size_t k = 0; k < q.choices.size(); ++k) if (q.choices[k] == text) { *v = (double)k; return true; }
    // a number, read as the value shown (Hz, ms, %, st ...; "k" = x1000, " s" = seconds); accepted if it formats back
    char* end = nullptr; const double x = std::strtod(text, &end);
    const bool fl = q.kind == mpc::Param::Kind::Float;
    double typed = x;                         // the number in the parameter's own unit: "4 kHz" = 4000, "1.5 s" = 1500 (ms)
    auto fromPlain = [&](double plain) { return fl ? (double)q.toNormalised((float)plain) : std::clamp(std::round(plain), (double)q.min, (double)q.max); };
    if (end != text)
    {
        double plain = x;
        if (end[0] == ' ' && end[1] == 'k') plain *= 1000.0;
        if (end[0] == ' ' && end[1] == 's' && end[2] == 0) plain *= 1000.0;
        const double c = fromPlain(plain);
        if (textOf(s, i, c) == text) { *v = c; return true; }
    }
    // the engine's own texts (Saw, Tri>Saw 40 %, White, C, L50, On ...): find the value that shows exactly this
    const int steps = fl ? 4000 : (int)(q.max - q.min);
    for (int k = 0; k <= steps; ++k)
    {
        const double c = fl ? (double)k / steps : q.min + k;
        if (textOf(s, i, c) == text) { *v = c; return true; }
    }
    if (end == text) return false;
    while (*end == ' ') ++end;
    if (q.unit == "Hz" && (*end == 'k' || *end == 'K')) typed *= 1000.0;
    if (q.unit == "ms" && *end == 's') typed *= 1000.0;
    *v = fromPlain(typed);                        // a plain number typed by the user
    return true;
}
void parFlush(const clap_plugin_t* p, const clap_input_events_t* in, const clap_output_events_t* out)
{
    Plug* s = Plug::of(p);
    s->emitQueued(out);
    if (!in) return;
    const uint32_t n = in->size(in);
    for (uint32_t k = 0; k < n; ++k)
    {
        const clap_event_header_t* h = in->get(in, k);
        if (h->space_id == CLAP_CORE_EVENT_SPACE_ID && h->type == CLAP_EVENT_PARAM_VALUE) s->handleEvent(h);
    }
}
const clap_plugin_params_t kParams = { parCount, parInfo, parValue, parToText, parFromText, parFlush };

// ---- state ------------------------------------------------------------------------------------------------------
bool stSave(const clap_plugin_t* p, const clap_ostream_t* os)
{
    Plug* s = Plug::of(p);
    s->applyPending();                                          // never a bit of two presets in a saved project
    std::vector<uint8_t> data = s->eng->internalSaveState();
    // a user preset's name (v1.2), between the chunk and the last byte: versions before 1.2 skip it
    if (const std::string u = s->user.current().name; !u.empty())
    {
        const size_t len = std::min<size_t>(u.size(), 255);
        data.insert(data.end(), u.begin(), u.begin() + (std::ptrdiff_t)len);
        data.push_back((uint8_t)len);
        for (char c : { 'U', 'P', 'R', 'E' }) data.push_back((uint8_t)c);
    }
    data.push_back((uint8_t)(s->program & 0xFF));
    size_t done = 0;
    while (done < data.size())
    {
        const int64_t w = os->write(os, data.data() + done, data.size() - done);
        if (w <= 0) return false;
        done += (size_t)w;
    }
    return true;
}
bool stLoad(const clap_plugin_t* p, const clap_istream_t* is)
{
    Plug* s = Plug::of(p);
    std::vector<uint8_t> data; uint8_t buf[4096];
    for (;;) { const int64_t r = is->read(is, buf, sizeof buf); if (r < 0) return false; if (r == 0) break; data.insert(data.end(), buf, buf + r); }
    if (data.empty()) return false;
    const int prog = data.back();
    // a state saved by an older version lacks the parameters added since: those start from their defaults, not from
    // whatever this instance had (the SDK loader sets only the ids it finds). A state that does not load changes nothing
    std::vector<float> before((size_t)s->nParams);
    for (int i = 0; i < s->nParams; ++i) { before[(size_t)i] = s->eng->get(i); s->eng->set(i, s->eng->param(i).def); }
    s->eng->beginStateLoad();
    if (!s->eng->internalLoadState(data.data(), data.size() - 1))
    {
        for (int i = 0; i < s->nParams; ++i) s->eng->set(i, before[(size_t)i]);
        return false;
    }
    s->pendingProgram.store(-1);                              // (the state is newer than a preset still waiting)
    { std::lock_guard<std::mutex> l(s->userMx); s->pendingUser = {}; }
    s->eng->endStateLoad();                                   // (a state from before v0.8: its attack times converted)
    s->program = prog < s->eng->numPrograms() ? prog : 0;
    s->user.clear();
    if (const size_t n = data.size() - 1; n > 5 && std::memcmp(data.data() + n - 4, "UPRE", 4) == 0 && (size_t)data[n - 5] + 5 <= n)
    {
        const char* end = reinterpret_cast<const char*>(data.data() + n - 5);
        s->user.scan();
        s->user.selectByName(std::string(end - data[n - 5], end));
    }
    if (s->hostParams) s->hostParams->rescan(s->host, CLAP_PARAM_RESCAN_VALUES);
    return true;
}
const clap_plugin_state_t kState = { stSave, stLoad };

// ---- ports ------------------------------------------------------------------------------------------------------
// audio inputs: the main input and a SIDECHAIN (a non-main input: what hosts offer as a sidechain route for an
// instrument); both feed EXT IN (summed). One main output
uint32_t apCount(const clap_plugin_t*, bool isInput) { return isInput ? 2 : 1; }
bool apGet(const clap_plugin_t*, uint32_t index, bool isInput, clap_audio_port_info_t* info)
{
    if (index >= (isInput ? 2u : 1u)) return false;
    std::memset(info, 0, sizeof *info);
    info->id = isInput ? (index == 0 ? 0 : 2) : 1;
    std::snprintf(info->name, sizeof info->name, "%s", isInput ? (index == 0 ? "Exciter in" : "Sidechain") : "Main");
    info->flags = index == 0 ? CLAP_AUDIO_PORT_IS_MAIN : 0;
    info->channel_count = 2; info->port_type = CLAP_PORT_STEREO; info->in_place_pair = CLAP_INVALID_ID;
    return true;
}
const clap_plugin_audio_ports_t kAudioPorts = { apCount, apGet };

uint32_t npCount(const clap_plugin_t*, bool isInput) { return isInput ? 1 : 0; }
bool npGet(const clap_plugin_t*, uint32_t index, bool isInput, clap_note_port_info_t* info)
{
    if (index != 0 || !isInput) return false;
    std::memset(info, 0, sizeof *info);
    info->id = 0;
    info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
    info->preferred_dialect = CLAP_NOTE_DIALECT_MIDI;      // MIDI: pitch bend arrives as MIDI
    std::snprintf(info->name, sizeof info->name, "Notes");
    return true;
}
const clap_plugin_note_ports_t kNotePorts = { npCount, npGet };

// ---- remote controls ----------------------------------------------------------------------------------------------
uint32_t rcCount(const clap_plugin_t*) { return (uint32_t)pages().size(); }
bool rcGet(const clap_plugin_t*, uint32_t i, clap_remote_controls_page_t* page)
{
    if (i >= (uint32_t)pages().size()) return false;
    const PageDef& pg = pages()[i];
    std::memset(page, 0, sizeof *page);
    std::snprintf(page->section_name, sizeof page->section_name, "%s", pg.section.c_str());
    std::snprintf(page->page_name, sizeof page->page_name, "%s", pg.name.c_str());
    page->page_id = i;
    for (int k = 0; k < CLAP_REMOTE_CONTROLS_COUNT; ++k)
        page->param_ids[k] = pg.ids[k] < 0 ? CLAP_INVALID_ID : (clap_id)pg.ids[k];
    return true;
}
const clap_plugin_remote_controls_t kRemote = { rcCount, rcGet };

// ---- gui (Win32 / X11, resizable with a fixed aspect) -------------------------------------------------------------
using EUi = ebui::Ui;
#if defined(_WIN32)
constexpr const char* kGuiApi = CLAP_WINDOW_API_WIN32;
#else
constexpr const char* kGuiApi = CLAP_WINDOW_API_X11;
#endif
bool guiApi(const clap_plugin_t*, const char* api, bool floating) { return api && !std::strcmp(api, kGuiApi) && !floating; }
bool guiPref(const clap_plugin_t*, const char** api, bool* floating) { *api = kGuiApi; *floating = false; return true; }
bool guiCreate(const clap_plugin_t* p, const char* api, bool floating)
{
    if (!guiApi(p, api, floating)) return false;
    Plug* s = Plug::of(p);
#if defined(_WIN32)
    s->gui = std::make_unique<ebui::Win32Window>(s->editorHost(), ebui::excSections(), ebui::excFrame());
#else
    s->gui = std::make_unique<ebui::X11Window>(s->editorHost(), ebui::excSections(), ebui::excFrame());
#endif
    return true;
}
void guiDestroy(const clap_plugin_t* p) { Plug::of(p)->gui.reset(); }
bool guiScale(const clap_plugin_t* p, double scale)
{
#if defined(_WIN32)
    Plug* s = Plug::of(p);
    if (s->gui) s->gui->setScale(scale);
    return true;
#else
    (void)p; (void)scale;
    return false;
#endif
}
bool guiSize(const clap_plugin_t* p, uint32_t* w, uint32_t* h)
{
    Plug* s = Plug::of(p);
    *w = s->gui ? (uint32_t)s->gui->width() : (uint32_t)EUi::W; *h = s->gui ? (uint32_t)s->gui->height() : (uint32_t)EUi::H;
    return true;
}
bool guiCanResize(const clap_plugin_t*) { return true; }
bool guiHints(const clap_plugin_t*, clap_gui_resize_hints_t* r)
{
    r->can_resize_horizontally = r->can_resize_vertically = true; r->preserve_aspect_ratio = true;
    r->aspect_ratio_width = EUi::W; r->aspect_ratio_height = EUi::H;
    return true;
}
bool guiAdjust(const clap_plugin_t*, uint32_t* w, uint32_t* h)
{
    const double k = std::clamp(std::min(*w / (double)EUi::W, *h / (double)EUi::H), 0.5, 3.0);
    *w = (uint32_t)std::lround(EUi::W * k); *h = (uint32_t)std::lround(EUi::H * k);
    return true;
}
bool guiSetSize(const clap_plugin_t* p, uint32_t w, uint32_t h)
{
    Plug* s = Plug::of(p);
    if (!s->gui || w < 300 || h < 180) return false;
    s->gui->setSize((int)w, (int)h);
    return true;
}
bool guiParent(const clap_plugin_t* p, const clap_window_t* win)
{
    Plug* s = Plug::of(p);
    if (!s->gui || !win) return false;
#if defined(_WIN32)
    return s->gui->open(win->win32);
#else
    return s->gui->open((unsigned long)win->x11);
#endif
}
bool guiTransient(const clap_plugin_t*, const clap_window_t*) { return false; }
void guiTitle(const clap_plugin_t*, const char*) {}
bool guiShow(const clap_plugin_t* p) { Plug* s = Plug::of(p); if (!s->gui) return false; s->gui->setVisible(true); return true; }
bool guiHide(const clap_plugin_t* p) { Plug* s = Plug::of(p); if (!s->gui) return false; s->gui->setVisible(false); return true; }
const clap_plugin_gui_t kGui = { guiApi, guiPref, guiCreate, guiDestroy, guiScale, guiSize, guiCanResize, guiHints, guiAdjust, guiSetSize,
                                 guiParent, guiTransient, guiTitle, guiShow, guiHide };

#ifdef EXCITEBBD_HAS_VST3_EXT
uint32_t vst3MidiCh(const clap_plugin_t*, uint32_t) { return 16; }
uint32_t vst3NoteExpr(const clap_plugin_t*) { return AS_VST3_NOTE_EXPRESSION_PRESSURE; }
const clap_plugin_as_vst3_t kAsVst3 = { vst3MidiCh, vst3NoteExpr };
#endif

// ---- main thread / extensions -----------------------------------------------------------------------------------
const void* pExt(const clap_plugin_t*, const char* id)
{
    if (!std::strcmp(id, CLAP_EXT_GUI)) return &kGui;
    if (!std::strcmp(id, CLAP_EXT_PARAMS)) return &kParams;
    if (!std::strcmp(id, CLAP_EXT_STATE)) return &kState;
    if (!std::strcmp(id, CLAP_EXT_AUDIO_PORTS)) return &kAudioPorts;
    if (!std::strcmp(id, CLAP_EXT_NOTE_PORTS)) return &kNotePorts;
    if (!std::strcmp(id, CLAP_EXT_REMOTE_CONTROLS)) return &kRemote;
#ifdef EXCITEBBD_HAS_VST3_EXT
    if (!std::strcmp(id, CLAP_PLUGIN_AS_VST3)) return &kAsVst3;
#endif
    return nullptr;
}
void pMain(const clap_plugin_t* p)
{
    Plug* s = Plug::of(p);
    s->applyPending();
}

const clap_plugin_t* fCreate(const clap_plugin_factory_t*, const clap_host_t* host, const char* id)
{
    if (std::strcmp(id, kDesc.id) != 0) return nullptr;
    Plug* s = new Plug;
    s->host = host;
    s->plugin = { &kDesc, s, pInit, pDestroy, pActivate, pDeactivate, pStart, pStop, pReset, pProcess, pExt, pMain };
    return &s->plugin;
}
uint32_t fCount(const clap_plugin_factory_t*) { return 1; }
const clap_plugin_descriptor_t* fDesc(const clap_plugin_factory_t*, uint32_t i) { return i == 0 ? &kDesc : nullptr; }
const clap_plugin_factory_t kFactory = { fCount, fDesc, fCreate };

bool eInit(const char*) { return true; }
void eDeinit() {}
const void* eFactory(const char* id) { return !std::strcmp(id, CLAP_PLUGIN_FACTORY_ID) ? &kFactory : nullptr; }

} // namespace

bool excitebbd_clap_init(const char* path) { return eInit(path); }
void excitebbd_clap_deinit(void) { eDeinit(); }
const void* excitebbd_clap_get_factory(const char* id) { return eFactory(id); }

#ifndef EXCITEBBD_NO_CLAP_EXPORT
extern "C" CLAP_EXPORT const clap_plugin_entry_t clap_entry = { CLAP_VERSION_INIT, eInit, eDeinit, eFactory };
#endif
