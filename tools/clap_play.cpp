// clap_play.cpp - test ExciteBBD.clap through the CLAP API, no DAW: load, list params / pages, pick a preset, play
// notes (CLAP note events), feed the audio input, write a WAV, check the state round trip and parameter text.
//   clap_play <plugin.clap> <preset-index> <out.wav> [notes...]      (EXTIN=1: a 110 Hz saw on the audio input; EXTIN=side: on the sidechain port)
#include <clap/clap.h>
#include <clap/ext/remote-controls.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static const void* hostExt(const clap_host_t*, const char* id)
{
    static const clap_host_params_t params = { [](const clap_host_t*, clap_param_rescan_flags) {}, [](const clap_host_t*, clap_id, clap_param_clear_flags) {},
                                               [](const clap_host_t*) {} };
    return !std::strcmp(id, CLAP_EXT_PARAMS) ? &params : nullptr;
}
static bool g_cb = false;
static clap_host_t g_host = { CLAP_VERSION_INIT, nullptr, "clap_play", "excitebbd", "", "0.1", hostExt,
                              [](const clap_host_t*) {}, [](const clap_host_t*) {}, [](const clap_host_t*) { g_cb = true; } };

struct Events { std::vector<std::vector<uint8_t>> ev; };
static uint32_t evSize(const clap_input_events_t* l) { return (uint32_t)static_cast<Events*>(l->ctx)->ev.size(); }
static const clap_event_header_t* evGet(const clap_input_events_t* l, uint32_t i) { return reinterpret_cast<const clap_event_header_t*>(static_cast<Events*>(l->ctx)->ev[i].data()); }
static bool outPush(const clap_output_events_t*, const clap_event_header_t*) { return true; }
template <class T> static void add(Events& e, const T& ev) { std::vector<uint8_t> b(sizeof ev); std::memcpy(b.data(), &ev, sizeof ev); e.ev.push_back(b); }
static clap_event_note_t note(bool on, int key, uint32_t t)
{
    clap_event_note_t n{}; n.header.size = sizeof n; n.header.time = t; n.header.space_id = CLAP_CORE_EVENT_SPACE_ID;
    n.header.type = on ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF; n.note_id = -1; n.port_index = 0; n.channel = 0; n.key = (int16_t)key; n.velocity = on ? 0.8 : 0.0;
    return n;
}

struct Buf { std::vector<uint8_t> d; size_t pos = 0; };

int main(int argc, char** argv)
{
    if (argc < 4) { std::fprintf(stderr, "usage: clap_play <plugin.clap> <preset> <out.wav> [notes]\n"); return 1; }
    void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib) { std::fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
    auto* entry = (const clap_plugin_entry_t*)dlsym(lib, "clap_entry");
    if (!entry || !entry->init(argv[1])) { std::fprintf(stderr, "no clap_entry\n"); return 1; }
    auto* fac = (const clap_plugin_factory_t*)entry->get_factory(CLAP_PLUGIN_FACTORY_ID);
    const clap_plugin_descriptor_t* d = fac->get_plugin_descriptor(fac, 0);
    std::printf("plugin: %s (%s) %s\n", d->name, d->id, d->version);
    const clap_plugin_t* p = fac->create_plugin(fac, &g_host, d->id);
    if (!p || !p->init(p)) { std::fprintf(stderr, "create/init failed\n"); return 1; }
    auto* params = (const clap_plugin_params_t*)p->get_extension(p, CLAP_EXT_PARAMS);
    auto* state = (const clap_plugin_state_t*)p->get_extension(p, CLAP_EXT_STATE);
    auto* rc = (const clap_plugin_remote_controls_t*)p->get_extension(p, CLAP_EXT_REMOTE_CONTROLS);
    const uint32_t np = params->count(p);
    std::printf("%u params:\n", np);
    int presetId = -1, textDiffs = 0, idFails = 0;
    std::vector<clap_id> ids(np);
    for (uint32_t i = 0; i < np; ++i)
    {
        clap_param_info_t info; params->get_info(p, i, &info);
        ids[i] = info.id;
        // frozen from 1.2: id = the engine index (regress guards those), PRESET its own
        idFails += info.id != (std::strcmp(info.name, "Preset") ? i : 100000u);
        double v; params->get_value(p, info.id, &v);
        char txt[64]; params->value_to_text(p, info.id, v, txt, sizeof txt);
        double back = -1; const bool ok = params->text_to_value(p, info.id, txt, &back);
        char txt2[64] = ""; if (ok) params->value_to_text(p, info.id, back, txt2, sizeof txt2);
        const bool rt = ok && !std::strcmp(txt, txt2);                 // same text back (several values may show one text)
        std::printf("  %2u %-10s %-12s = %-14s%s\n", info.id, info.module, info.name, txt, rt ? "" : "   (text round trip differs)");
        textDiffs += !rt;
        if (!std::strcmp(info.name, "Preset")) presetId = (int)info.id;
    }
    if (rc) for (uint32_t i = 0; i < rc->count(p); ++i) { clap_remote_controls_page_t pg; rc->get(p, i, &pg); std::printf("page %s / %s\n", pg.section_name, pg.page_name); }

    const double sr = 48000.0; const uint32_t B = 256;
    // OVERSIZE=1: the host promises 100 frames at activate and then sends 256 (the plugin must chunk, not allocate)
    const bool oversize = std::getenv("OVERSIZE") != nullptr;
    p->activate(p, sr, 32, oversize ? 100 : B);
    p->start_processing(p);
    // preset via a parameter event, applied on the main thread
    {
        Events e; clap_event_param_value_t pv{}; pv.header.size = sizeof pv; pv.header.space_id = CLAP_CORE_EVENT_SPACE_ID; pv.header.type = CLAP_EVENT_PARAM_VALUE;
        pv.param_id = (clap_id)presetId; pv.note_id = -1; pv.port_index = -1; pv.channel = -1; pv.key = -1; pv.value = std::atof(argv[2]);
        add(e, pv);
        clap_input_events_t in{ &e, evSize, evGet };
        params->flush(p, &in, nullptr);
        if (g_cb) { p->on_main_thread(p); g_cb = false; }
        double v; params->get_value(p, (clap_id)presetId, &v); char t[64]; params->value_to_text(p, (clap_id)presetId, v, t, sizeof t);
        std::printf("preset: %s\n", t);
    }
    // EXTIN: lane A's EXT IN all the way up (input only), so the input must be what is heard
    if (std::getenv("EXTIN"))
        for (uint32_t i = 0; i < params->count(p); ++i)
        {
            clap_param_info_t info; params->get_info(p, i, &info);
            if (std::strcmp(info.name, "A Ext In") != 0) continue;
            Events e; clap_event_param_value_t pv{}; pv.header.size = sizeof pv; pv.header.space_id = CLAP_CORE_EVENT_SPACE_ID; pv.header.type = CLAP_EVENT_PARAM_VALUE;
            pv.param_id = info.id; pv.note_id = -1; pv.port_index = -1; pv.channel = -1; pv.key = -1; pv.value = info.max_value;
            add(e, pv);
            clap_input_events_t in{ &e, evSize, evGet };
            params->flush(p, &in, nullptr);
            std::printf("EXTIN: %s / %s set to %g\n", info.module, info.name, info.max_value);
        }
    std::vector<int> notes;
    for (int k = 4; k < argc; ++k) notes.push_back(std::atoi(argv[k]));
    if (notes.empty()) notes = { 48, 55, 60, 67 };
    const bool extIn = std::getenv("EXTIN") != nullptr;

    std::vector<float> L, R, inL(B), inR(B), oL(B), oR(B);
    double ph = 0;
    const uint32_t per = (uint32_t)(1.0 * sr), gate = (uint32_t)(0.5 * sr);
    const uint64_t total = per * notes.size();
    for (uint64_t t0 = 0; t0 < total; t0 += B)
    {
        Events e;
        for (uint32_t k = 0; k < B; ++k)
        {
            const uint64_t t = t0 + k, idx = t / per, off = t % per;
            if (idx < notes.size() && off == 0) add(e, note(true, notes[idx], k));
            if (idx < notes.size() && off == gate) add(e, note(false, notes[idx], k));
            const float s = extIn ? (float)(0.5 * (2.0 * ph - 1.0)) : 0.0f;
            ph += 110.0 / sr; if (ph >= 1.0) ph -= 1.0;
            inL[k] = inR[k] = s;
        }
        float* ins[2] = { inL.data(), inR.data() }; float* outs[2] = { oL.data(), oR.data() };
        // EXTIN=side: the saw on the SIDECHAIN port (input 2), the main input silent
        static std::vector<float> zL, zR; zL.assign(inL.size(), 0.0f); zR.assign(inR.size(), 0.0f);
        float* zs[2] = { zL.data(), zR.data() };
        const bool side = extIn && std::string(std::getenv("EXTIN")) == "side";
        clap_audio_buffer_t ainv[2]{}; ainv[0].data32 = side ? zs : ins; ainv[0].channel_count = 2; ainv[1].data32 = side ? ins : zs; ainv[1].channel_count = 2;
        clap_audio_buffer_t& ain = ainv[0];
        clap_audio_buffer_t aout{}; aout.data32 = outs; aout.channel_count = 2;
        clap_input_events_t in{ &e, evSize, evGet };
        clap_output_events_t out{ nullptr, outPush };
        clap_process_t pr{}; pr.steady_time = (int64_t)t0; pr.frames_count = B;
        pr.audio_inputs = &ain; pr.audio_inputs_count = 2; pr.audio_outputs = &aout; pr.audio_outputs_count = 1;
        pr.in_events = &in; pr.out_events = &out;
        if (p->process(p, &pr) != CLAP_PROCESS_CONTINUE) { std::fprintf(stderr, "process error\n"); return 1; }
        L.insert(L.end(), oL.begin(), oL.end()); R.insert(R.end(), oR.begin(), oR.end());
    }
    float peak = 0; bool bad = false;
    for (size_t i = 0; i < L.size(); ++i) { peak = std::max(peak, std::fabs(L[i])); if (!std::isfinite(L[i]) || !std::isfinite(R[i])) bad = true; }
    std::printf("rendered %zu frames, peak %.3f, %s\n", L.size(), peak, bad ? "NON-FINITE SAMPLES" : "all finite");

    // state round trip
    Buf buf;
    clap_ostream_t os{ &buf, [](const clap_ostream_t* s, const void* data, uint64_t n) -> int64_t {
        auto* b = static_cast<Buf*>(s->ctx); auto* c = static_cast<const uint8_t*>(data); b->d.insert(b->d.end(), c, c + n); return (int64_t)n; } };
    state->save(p, &os);
    std::vector<double> before(np);
    for (uint32_t i = 0; i < np; ++i) params->get_value(p, ids[i], &before[i]);
    const clap_plugin_t* q = fac->create_plugin(fac, &g_host, d->id); q->init(q);
    auto* qs = (const clap_plugin_state_t*)q->get_extension(q, CLAP_EXT_STATE);
    auto* qp = (const clap_plugin_params_t*)q->get_extension(q, CLAP_EXT_PARAMS);
    clap_istream_t is{ &buf, [](const clap_istream_t* s, void* data, uint64_t n) -> int64_t {
        auto* b = static_cast<Buf*>(s->ctx); const size_t k = std::min<size_t>(n, b->d.size() - b->pos);
        std::memcpy(data, b->d.data() + b->pos, k); b->pos += k; return (int64_t)k; } };
    const bool loaded = qs->load(q, &is);
    int diff = 0;
    for (uint32_t i = 0; i < np; ++i) { double v = 0; qp->get_value(q, ids[i], &v); if (std::fabs(v - before[i]) > 1e-6) ++diff; }
    std::printf("state: %zu bytes, load %s, %d params differ after the round trip\n", buf.d.size(), loaded ? "ok" : "FAILED", diff);
    // a preset picked by the host: its number shows only once its sound is loaded; a save in between loads it first; a
    // state loaded in between wins (GitHub issue 6)
    int presetFails = 0;
    {
        auto pick = [&](double n) {
            Events e; clap_event_param_value_t pv{}; pv.header.size = sizeof pv; pv.header.space_id = CLAP_CORE_EVENT_SPACE_ID; pv.header.type = CLAP_EVENT_PARAM_VALUE;
            pv.param_id = (clap_id)presetId; pv.note_id = -1; pv.port_index = -1; pv.channel = -1; pv.key = -1; pv.value = n; add(e, pv);
            clap_input_events_t in{ &e, evSize, evGet }; qp->flush(q, &in, nullptr);
        };
        auto all = [&] { std::vector<double> v(np); for (uint32_t i = 0; i < np; ++i) qp->get_value(q, ids[i], &v[i]); return v; };
        const int now = std::atoi(argv[2]), other = now == 5 ? 6 : 5;
        const std::vector<double> v0 = all();
        pick(other); presetFails += all() != v0;                              // waiting: number and sound both the old ones
        Buf mid; clap_ostream_t ms{ &mid, os.write }; qs->save(q, &ms);
        const std::vector<double> v1 = all(); double num = -1; qp->get_value(q, (clap_id)presetId, &num);
        presetFails += (int)num != other || v1 == v0 || mid.d.empty() || mid.d.back() != (uint8_t)other;
        Buf ref; clap_ostream_t rs{ &ref, os.write }; q->on_main_thread(q); qs->save(q, &rs); presetFails += ref.d != mid.d;
        pick(now); buf.pos = 0; clap_istream_t again{ &buf, is.read }; qs->load(q, &again); q->on_main_thread(q); presetFails += all() != v0;
        pick(other); pick(now); q->on_main_thread(q); presetFails += all() != v0;   // there and back before it was loaded
    }
    std::printf("%s: a preset's number and its sound change together\n", presetFails ? "FAIL" : "preset ok");
    q->destroy(q);

    p->stop_processing(p); p->deactivate(p); p->destroy(p); entry->deinit();
    const bool failed = !loaded || diff > 0 || textDiffs > 0 || idFails > 0 || presetFails > 0;
    std::printf("%s: %d parameter ids differ from the frozen numbering\n", idFails ? "FAIL" : "ids ok", idFails);
    if (textDiffs) std::printf("FAIL: %d parameters' text does not round-trip\n", textDiffs);

    FILE* f = std::fopen(argv[3], "wb");
    const uint32_t n = (uint32_t)L.size(), bytes = n * 4;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16); u16(1); u16(2); u32((uint32_t)sr); u32((uint32_t)sr * 4); u16(4); u16(16); std::fwrite("data", 1, 4, f); u32(bytes);
    for (uint32_t i = 0; i < n; ++i)
    {
        int16_t a = (int16_t)std::lround(std::fmax(-1.0f, std::fmin(1.0f, L[i])) * 32767), b = (int16_t)std::lround(std::fmax(-1.0f, std::fmin(1.0f, R[i])) * 32767);
        std::fwrite(&a, 2, 1, f); std::fwrite(&b, 2, 1, f);
    }
    std::fclose(f);
    return bad || failed ? 1 : 0;
}
