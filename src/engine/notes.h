// engine/notes.h - ExciteBBD: MIDI -> lanes: lane selection, voice allocation (assign / steal / keep low), mono / legato, unison stacks
// Included by ExciteBBD.cpp after the class (one translation unit: the MPC build compiles src/*.cpp only).
// SPDX-License-Identifier: MIT
#pragma once

inline bool ExciteBBD::laneGets(int l, int note, int ch) const
{
    if (lanes_[l].voices == 0) return false;
    switch (mode_)
    {
        case 1: return l == 0 ? note < split_ + splitFade_ : note >= split_;   // the overlap: both (keyGain fades)
        case 2: return ch == 0 ? l == 0 : (ch == 1 ? l == 1 : false);          // strict Channel: Ch 1 = Lane A, Ch 2 = Lane B
        default: return true;
    }
}

inline void ExciteBBD::handleMidi(const mpc::MidiEvent& e)
{
    if (e.isNoteOn())
    {
        ++age_;
        for (int l = 0; l < kLanes; ++l) if (laneGets(l, e.note(), e.channel())) noteOn(lanes_[l], e.note(), e.velocity());
    }
    else if (e.isNoteOff())
    {
        // whichever lane plays it; in CHANNEL mode strictly Ch 1 -> A, Ch 2 -> B
        for (int l = 0; l < kLanes; ++l)
            if (mode_ != 2 || e.channel() == l) noteOff(lanes_[l], e.note());
    }
    else if (e.isPitchBend()) bend_ = (float)e.pitchBend() / 8192.0f;
    else if (e.isController() && e.controller() == 1) wheel_ = (float)e.controllerValue() / 127.0f;
    else if (e.isAftertouch()) aftertouch_ = (float)e.data[1] / 127.0f;                     // channel pressure
    else if (e.status() == 0xA0)                                                              // polyphonic aftertouch
    {
        for (auto& ln : lanes_)
            for (auto& v : ln.v)
                if (v.active() && v.note() == (int)e.data[1]) v.setPressure((float)e.data[2] / 127.0f);
    }
    else if (e.isController() && e.controller() == 64)
    {
        const bool down = e.controllerValue() >= 64;
        for (auto& ln : lanes_)
        {
            ln.sustain = down;
            if (!down)
                for (int v = 0; v < kVoicesPerLane; ++v)
                    if (ln.sustained[v]) { ln.sustained[v] = false; ln.v[v].noteOff(); }
        }
    }
    else if (e.isController() && e.controller() == 121)                 // reset all controllers
    {
        bend_ = 0.0f; wheel_ = 0.0f; aftertouch_ = 0.0f;
        for (auto& ln : lanes_) for (auto& v : ln.v) v.setPressure(0.0f);
    }
    else if (e.isAllNotesOff())                                       // 123 all notes off: release; 120 all sound off: silence
    {
        const bool silence = e.controller() == 120;
        for (auto& ln : lanes_)
        {
            ln.nHeld = 0; ln.sustain = false;
            for (int v = 0; v < kVoicesPerLane; ++v) { ln.sustained[v] = false; if (silence) ln.v[v].reset(); else ln.v[v].noteOff(); }
        }
    }
}

inline void ExciteBBD::noteOn(Lane& ln, int note, int vel)
{
    if (ln.voices == 1)
    {
        // mono: last-note priority, legato slides without a retrigger
        removeHeld(ln, note);
        if (ln.nHeld < 16) { ln.held[ln.nHeld] = note; ln.heldVel[ln.nHeld++] = vel; }
        excite::Voice& v = ln.v[0];
        ln.sustained[0] = false;
        const bool wasActive = v.active();
        v.setUnison(0, 1, 0.0f, 0.0f, !wasActive);             // (it may have been a stack member before)
        if (ln.legato && v.gate()) v.slideTo(note);
        else v.noteOn(note, vel, age_, ln.s, true);
        if (!wasActive) v.beginBlock(ln.s);
        return;
    }
    if (ln.unison > 0) { noteOnUnison(ln, note, vel); return; }
    // poly: the card already on this note, else a sleeping one (ROTATE: the next in turn, RESET: the lowest), else the
    // oldest released, else the oldest held (KEEP LOW: never the lowest held note, the bass under a chord)
    const int nv = ln.voices;
    int pick = -1;
    for (int i = 0; i < nv && pick < 0; ++i) if (ln.v[i].active() && ln.v[i].note() == note) pick = i;
    for (int j = 0; j < nv && pick < 0; ++j)
    {
        const int i = ln.rotate ? (ln.next + j) % nv : j;
        if (!ln.v[i].active()) pick = i;
    }
    uint32_t best = 0xFFFFFFFFu;
    if (pick < 0) for (int i = 0; i < nv; ++i) if (!ln.v[i].gate() && ln.v[i].age() < best) { best = ln.v[i].age(); pick = i; }
    if (pick < 0)
    {
        int low = -1;
        if (ln.keepLow && nv > 1)
            for (int i = 0; i < nv; ++i) if (low < 0 || ln.v[i].note() < ln.v[low].note()) low = i;
        for (int i = 0; i < nv; ++i) if (i != low && ln.v[i].age() < best) { best = ln.v[i].age(); pick = i; }
    }
    if (pick < 0) return;
    ln.next = (pick + 1) % std::max(nv, 1);
    ln.sustained[pick] = false;
    const bool wasActive = ln.v[pick].active();
    ln.v[pick].setUnison(0, 1, 0.0f, 0.0f, true);
    ln.v[pick].noteOn(note, vel, age_, ln.s, true, ln.clean);
    if (!wasActive) ln.v[pick].beginBlock(ln.s);
}

// UNISON (poly): the note takes a stack of cards. Fixed (2 / 4 / 8): that many (at most the lane's voices), stealing
// whole stacks when short (the oldest; KEEP LOW spares the lowest note). DYNAMIC: the lane's cards shared between the
// held notes, voices / notes each (at least 1): a new note takes free cards first, then cards from the biggest
// stacks. A released note's cards are not handed back to the notes still held (that would start new attacks
// inside a sounding note); the next note gets them.
inline void ExciteBBD::noteOnUnison(Lane& ln, int note, int vel)
{
    const int nv = ln.voices;
    bool mine[kVoicesPerLane] = {}, taken[kVoicesPerLane] = {};
    // the held notes (gated or held by the pedal) other than this one, and their stacks
    int notes[kVoicesPerLane], nNotes = 0;
    for (int i = 0; i < nv; ++i)
    {
        const excite::Voice& v = ln.v[i];
        if (v.note() == note && v.active()) { mine[i] = true; continue; }   // a repeated key: its own cards first
        if (!(v.gate() || ln.sustained[i])) continue;
        bool seen = false; for (int k = 0; k < nNotes; ++k) seen |= notes[k] == v.note();
        if (!seen) notes[nNotes++] = v.note();
    }
    const int fixed = ln.unison == 2 ? 2 : (ln.unison == 3 ? 4 : (ln.unison == 4 ? 8 : 0));
    const int want = std::max(1, std::min(nv, fixed > 0 ? fixed : nv / (nNotes + 1)));
    int got = 0, pick[kVoicesPerLane];
    auto take = [&](int i) { if (got < want && !taken[i]) { taken[i] = true; pick[got++] = i; } };
    for (int i = 0; i < nv; ++i) if (mine[i]) take(i);
    for (int j = 0; j < nv; ++j) { const int i = ln.rotate ? (ln.next + j) % nv : j; if (!ln.v[i].active()) take(i); }
    for (;;)                                                    // released cards, oldest first
    {
        int best = -1;
        for (int i = 0; i < nv; ++i)
            if (!taken[i] && ln.v[i].active() && !ln.v[i].gate() && !ln.sustained[i] && (best < 0 || ln.v[i].age() < ln.v[best].age())) best = i;
        if (best < 0 || got >= want) break;
        take(best);
    }
    auto stackOf = [&](int n, int* out) { int c = 0; for (int i = 0; i < nv; ++i) if (!taken[i] && (ln.v[i].gate() || ln.sustained[i]) && ln.v[i].note() == n) out[c++] = i; return c; };
    const int lowest = [&] { int lo = 128; for (int k = 0; k < nNotes; ++k) lo = std::min(lo, notes[k]); return lo; }();
    while (got < want)
    {
        // DYNAMIC: one card from the biggest stack still over its share; FIXED (or none over): a whole stack, the oldest
        int src = -1, srcSize = 0;
        if (fixed == 0)
            for (int k = 0; k < nNotes; ++k)
            {   // the biggest stack over its share; on a tie, KEEP LOW leaves the lowest note's stack for last
                int tmp[kVoicesPerLane]; const int c = stackOf(notes[k], tmp);
                const bool better = c > srcSize || (c == srcSize && ln.keepLow && src == lowest);
                if (c > want && better) { src = notes[k]; srcSize = c; }
            }
        if (src >= 0)
        {
            int tmp[kVoicesPerLane]; const int c = stackOf(src, tmp);
            take(tmp[c - 1]);
            continue;
        }
        int oldest = -1; uint32_t age = 0xFFFFFFFFu;
        for (int k = 0; k < nNotes; ++k)
        {
            if (ln.keepLow && nNotes > 1 && notes[k] == lowest) continue;
            int tmp[kVoicesPerLane]; const int c = stackOf(notes[k], tmp);
            for (int t = 0; t < c; ++t) if (ln.v[tmp[t]].age() < age) { age = ln.v[tmp[t]].age(); oldest = notes[k]; }
        }
        if (oldest < 0) break;
        int tmp[kVoicesPerLane]; const int c = stackOf(oldest, tmp);
        for (int t = 0; t < c; ++t) take(tmp[t]);
    }
    got = std::min(got, kVoicesPerLane);
    if (got == 0) return;
    std::sort(pick, pick + got);
    for (int k = 0; k < got; ++k)
    {
        const int i = pick[k];
        excite::Voice& v = ln.v[i];
        ln.sustained[i] = false;
        const bool wasActive = v.active();
        v.setUnison(k, got, ln.uniDet, ln.uniWidth, !wasActive);
        v.noteOn(note, vel, age_, ln.s, true, ln.clean);
        if (!wasActive) v.beginBlock(ln.s);
    }
    ln.next = (pick[got - 1] + 1) % std::max(nv, 1);
    // the stacks that gave cards up: their members fan out again over the new count
    for (int k = 0; k < nNotes; ++k)
    {
        int tmp[kVoicesPerLane], c = 0;
        for (int i = 0; i < nv; ++i) if (!taken[i] && (ln.v[i].gate() || ln.sustained[i]) && ln.v[i].note() == notes[k]) tmp[c++] = i;
        for (int t = 0; t < c; ++t) ln.v[tmp[t]].setUnison(t, c, ln.uniDet, ln.uniWidth, false);
    }
}

inline void ExciteBBD::noteOff(Lane& ln, int note)
{
    if (ln.voices == 1)
    {
        removeHeld(ln, note);
        excite::Voice& v = ln.v[0];
        if (v.note() != note || !v.gate()) return;
        if (ln.nHeld > 0)                                        // back to the last held note
        {
            const int back = ln.held[ln.nHeld - 1];
            if (ln.legato) v.slideTo(back); else v.noteOn(back, ln.heldVel[ln.nHeld - 1], age_, ln.s, true);   // as it was played
            return;
        }
        if (ln.sustain) { ln.sustained[0] = true; return; }
        v.noteOff();
        return;
    }
    for (int i = 0; i < kVoicesPerLane; ++i)
        if (ln.v[i].gate() && ln.v[i].note() == note)
        {
            if (ln.sustain) ln.sustained[i] = true; else ln.v[i].noteOff();
        }
}

inline void ExciteBBD::removeHeld(Lane& ln, int note)
{
    int k = 0;
    for (int j = 0; j < ln.nHeld; ++j) if (ln.held[j] != note) { ln.heldVel[k] = ln.heldVel[j]; ln.held[k++] = ln.held[j]; }
    ln.nHeld = k;
}
