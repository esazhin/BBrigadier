// Offline stereo factory-bank loudness check. Requires libebur128.
#define EXCITEBBD_DESKTOP 1
#ifndef EXCITEBBD_HQ
#define EXCITEBBD_MPC_DSP 1
#endif
#include "ExciteBBD.cpp"
#include <ebur128.h>
#include <memory>
#include <cstdio>

int main(int argc, char** argv)
{
    constexpr int block = 128;
    const char* configured = std::getenv("BBRIGADIER_TEST_RATE");
    const int rate = configured ? std::atoi(configured) : 48000;
    if (rate != 44100 && rate != 48000) return 2;
    if (argc != 2) return 2;
    const int index = std::atoi(argv[1]) - 1;
    auto e = std::make_unique<ExciteBBD>();
    if (index < 0 || index >= e->numPrograms()) return 2;
    e->prepare(rate, block);
    e->setProgram(index);
    e->reset();
    const bool drum = std::string(e->programName(index)) == "Drum Resonator";
    using M = mpc::MidiEvent;
    std::vector<M> events;
    auto note = [&](int ms, int key, int velocity, int length) {
        events.push_back(M::noteOn(0, key, velocity, ms * rate / 1000));
        events.push_back(M::noteOff(0, key, (ms + length) * rate / 1000));
    };
    int t = 0;
    for (int k : {36, 43, 48, 55, 60, 64, 67, 72}) { note(t, k, 96, 350); t += 500; }
    for (int k : {48, 50, 52, 55, 57, 60, 64, 67, 72, 67, 64, 60, 57, 55, 52, 50})
        { note(t, k, 110, 105); t += 125; }
    for (int root : {45, 48, 53}) {
        for (int step : {0, 7, 12, 16}) note(t, root + step, root == 48 ? 112 : 80, 1450);
        t += 2000;
    }
    std::stable_sort(events.begin(), events.end(), [](const M& a, const M& b){ return a.sampleOffset < b.sampleOffset; });
    auto* meter = ebur128_init(2, rate, EBUR128_MODE_I | EBUR128_MODE_TRUE_PEAK);
    if (!meter) return 2;
    size_t next = 0;
    for (int pos = 0; pos < rate * 13; pos += block) {
        const int frames = std::min(block, rate * 13 - pos);
        float input[block] = {}, l[block] = {}, r[block] = {}, stereo[2*block];
        if (drum) for (int i = 0; i < frames; ++i) {
            double s = ((pos+i) % (rate / 4)) / double(rate);
            input[i] = float(0.5 * std::exp(-18*s) * std::sin(2*M_PI*(70*s + 1.6*(1-std::exp(-80*s)))));
        }
        std::vector<M> midi;
        while (next < events.size() && events[next].sampleOffset < pos + frames) {
            midi.push_back(events[next++]); midi.back().sampleOffset -= pos;
        }
        float* outputs[] = {l,r}; const float* inputs[] = {input,input};
        mpc::ProcessContext c{};
        c.inputs = inputs; c.outputs = outputs; c.numInputs = c.numOutputs = 2;
        c.numFrames = frames; c.sampleRate = rate; c.midi = midi.data(); c.numMidiEvents = (int)midi.size();
        e->process(c);
        for (int i = 0; i < frames; ++i) { stereo[2*i] = l[i]; stereo[2*i+1] = r[i]; }
        if (ebur128_add_frames_float(meter, stereo, frames)) return 2;
    }
    double lu, left, right;
    if (ebur128_loudness_global(meter, &lu) || ebur128_true_peak(meter, 0, &left) ||
        ebur128_true_peak(meter, 1, &right) || !std::isfinite(lu)) return 2;
    std::printf("%02d\t%.1f\t%.2f\t%.2f\t%s\n", index+1, e->get(ExciteBBD::kMaster),
                lu, 20*std::log10(std::max(left,right)), e->programName(index));
    ebur128_destroy(&meter);
}
