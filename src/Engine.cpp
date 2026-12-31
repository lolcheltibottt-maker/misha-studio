#include "Engine.h"
using namespace juce;

Engine::Engine()
{
    recs.reserve (4096); held.reserve (1024); insBuf.resize (kInserts + 1); insHot.resize (kInserts + 1); st.resize (kInserts + 1); evs.resize (160); for (auto& e : evs) e.reserve (256);
    for (auto& p : peak) p[0] = p[1] = 0; for (auto& s : scope) s = 0; prepareAll (44100, 512); disk.startThread();
}
Engine::~Engine() { writer = nullptr; writerOwn.reset(); disk.stopThread (2000); }

void Engine::prepareAll (double s, int b)
{
    const ScopedLock sl (procLock); sr = s; bs = jlimit (32, 1024, b); tmp.setSize (2, bs); dryBuf.setSize (2, bs); for (auto& x : insBuf) x.setSize (2, bs); lim.setSize (2, jmax (1, (int) (sr * .0015))); lim.clear(); limW = 0; limEnv = 1; for (auto& x : st) { x.lp.clear(); x.hp.clear(); }
    for (auto& n : nodes) n.second.node->prepare (sr, bs); for (auto& d : delays) d.second->b.clear();
}

Node::Ptr Engine::nodeFor (const String& id, const String& sig, std::function<Node::Ptr()> make)
{
    auto& r = nodes[id]; if (r.sig != sig || ! r.node) { r.node = make(); r.sig = sig; if (r.node && dynamic_cast<PluginNode*> (r.node.get()) == nullptr) r.node->prepare (sr, bs); } r.used = true; return r.node;
}
void Engine::sync (const Project& P, const String& patId, int only)
{
    Plan::Ptr q = new Plan(); q->bpm = P.bpm; q->songLen = P.songLen(); q->loopA = P.loopA; q->loopB = P.loopB; for (auto& n : nodes) n.second.used = false; chIds.clear();
    auto plug = [&] (const String& id, const PlugRef& ref, bool inst) -> Node::Ptr
    {
        return nodeFor (id, "plugin" + ref.xml, [&]() -> Node::Ptr { auto* n = new PluginNode (id, inst); n->onChanged = [this] { if (onNeedSync) onNeedSync(); }; auto r = ref; auto s = stash.find (id); if (s != stash.end()) { r.state = s->second; stash.erase (s); } n->load (r, sr, bs); return n; });
    };
    bool cs = false, ms = false; for (auto& c : P.channels) cs |= c.solo; for (size_t i = 1; i < P.mixer.size(); ++i) ms |= P.mixer[i].solo;
    int maxC = 0; std::vector<int> lat;
    for (auto& c : P.channels)
    {
        Plan::Ch x; x.node = c.type == "plugin" ? plug (c.id, c.plug, true) : nodeFor (c.id, c.type + c.kind, [&] { return makeInstrument (c.type, c.kind); });
        x.node->setParams (c.p); if (auto* b = dynamic_cast<BuiltinExtras*> (x.node.get())) { b->mono = c.mono; b->smp = samples().get (c.smp); }
        float g = c.mute || (cs && ! c.solo) ? 0 : c.vol * c.vol * 1.3f; x.l = g * jmin (1.f, 1 - c.pan); x.r = g * jmin (1.f, 1 + c.pan); x.ins = jlimit (0, kInserts, c.ins); if (c.isDrum ("hat") || c.isDrum ("ohat")) x.choke = x.ins;
        lat.push_back (x.node->latency()); maxC = jmax (maxC, lat.back()); q->ch.push_back (x); chIds.push_back (c.id); if ((int) q->ch.size() >= (int) evs.size()) break;
    }
    auto delay = [&] (const String& key, int d) -> DelayBuf::Ptr { if (d < 1) { delays.erase (key); return nullptr; } auto& r = delays[key]; if (! r || r->d != d) r = new DelayBuf (d); return r; };
    for (size_t i = 0; i < q->ch.size(); ++i) q->ch[i].dly = delay ("c" + chIds[i], maxC - lat[i]);
    std::vector<int> il; int maxI = 0;
    for (size_t i = 0; i < P.mixer.size(); ++i)
    {
        auto& m = P.mixer[i]; Plan::In x; int L = 0;
        for (auto& f : m.fx) { auto n = f.type == "plugin" ? plug (f.id, f.plug, false) : nodeFor (f.id, f.type, [&] { return makeEffect (f.type); }); n->setParams (f.p); if (! f.on) continue; int l = n->latency(); x.fx.push_back (n); x.mix.push_back (f.mix); x.dry.push_back (f.mix < .999f ? delay ("d" + f.id, l) : nullptr); L += l; }
        bool hear = i == 0 ? ! m.mute : ! m.mute && (! ms || m.solo) && (only < 0 || only == (int) i); float g = hear ? m.vol * m.vol * 1.25f : 0; x.l = g * jmin (1.f, 1 - m.pan); x.r = g * jmin (1.f, 1 + m.pan); q->ins.push_back (x); il.push_back (L); if (i) maxI = jmax (maxI, L);
    }
    // Звук с дорожек идёт прямо на канал микшера, ему нужна та же задержка, что и самому медленному инструменту.
    for (size_t i = 1; i < q->ins.size(); ++i) q->ins[i].dly = delay ("i" + String ((int) i), maxI - il[i]); q->latency = maxC + maxI + il[0] + lim.getNumSamples();
    const double sw = P.swing / 200.0; std::map<String, int> pi, ai, ci; for (size_t i = 0; i < chIds.size(); ++i) ci[chIds[i]] = (int) i;
    for (auto& p : P.patterns)
    {
        Plan::Pat z; z.len = p.len; auto put = [&] (double t, double l, int ch, int n, float v) { if (t >= p.len) return; double f = std::floor (t); if ((int) f % 2) t = jmin (t + sw, (double) p.len - .001); z.ev.push_back ({ t, l, ch, n, v }); };
        for (auto& c : P.channels) { auto k = ci.find (c.id); if (k == ci.end()) continue; if (p.hasNotes (c.id)) { for (auto& n : p.notes.at (c.id)) put (n.t, n.l, k->second, n.n, n.v); } else { auto s = p.steps.find (c.id); if (s != p.steps.end()) for (size_t i = 0; i < s->second.size(); ++i) if (s->second[i] > 0) put ((double) i, .9, k->second, c.note, s->second[i]); } }
        std::sort (z.ev.begin(), z.ev.end(), [] (auto& a, auto& b) { return a.t < b.t; }); pi[p.id] = (int) q->pats.size(); if (p.id == patId) q->patIdx = (int) q->pats.size(); q->pats.push_back (std::move (z));
    }
    for (auto& a : P.autos)
    {
        Plan::Au x; x.a = a; auto t = StringArray::fromTokens (a.target, ":", ""); static const StringArray kinds { "vol", "pan", "cut", "hp" }; int k = kinds.indexOf (t[0]);
        if (k >= 0) { x.kind = k; x.ins = jlimit (0, kInserts, t[1].getIntValue()); } else if ((t[0] == "fx" || t[0] == "ch") && nodes.count (t[1]) && nodes[t[1]].used) { x.kind = 4; x.node = nodes[t[1]].node.get(); x.idx = t[2].getIntValue(); }
        ai[a.id] = (int) q->autos.size(); q->autos.push_back (x);
    }
    for (auto& c : P.clips)
    {
        if (P.tracks[(size_t) c.tr].mute) continue; Plan::Cl x { 0, c.t, c.len, c.off, 0, P.tracks[(size_t) c.tr].ins, nullptr };
        if (c.kind == "pat") { auto i = pi.find (c.ref); if (i == pi.end()) continue; x.ref = i->second; } else if (c.kind == "auto") { auto i = ai.find (c.ref); if (i == ai.end()) continue; x.kind = 2; x.ref = i->second; } else { x.kind = 1; if (! (x.smp = samples().get (c.ref))) continue; } q->clips.push_back (x);
    }
    { const SpinLock::ScopedLockType sl (planLock); plan = q; } kept.push_back (q);
    // Удалённым плагинам сохраняем состояние: отмена вернёт их с теми же настройками.
    for (auto i = nodes.begin(); i != nodes.end();) if (! i->second.used) { if (auto* p = dynamic_cast<PluginNode*> (i->second.node.get())) { stash[i->first] = p->state(); p->closeEditor(); } i = nodes.erase (i); } else ++i;
    rebuildTrash();
}
void Engine::rebuildTrash() { for (size_t i = 0; i < kept.size();) if (kept[i]->getReferenceCount() == 1) kept.erase (kept.begin() + (long) i); else ++i; }
void Engine::storeStates (Project& P) { for (auto& c : P.channels) if (auto* n = plugin (c.id)) c.plug.state = n->state(); for (auto& m : P.mixer) for (auto& f : m.fx) if (auto* n = plugin (f.id)) f.plug.state = n->state(); }
void Engine::forget() { stash.clear(); }
PluginNode* Engine::plugin (const String& id) const { auto i = nodes.find (id); return i == nodes.end() ? nullptr : dynamic_cast<PluginNode*> (i->second.node.get()); }

void Engine::play (double from) { seekTo = from; wantPlay = true; playing = true; }
void Engine::stop() { wantStop = true; playing = false; }
void Engine::seek (double p) { seekTo = p; if (! playing) posNow = p; }
void Engine::push (int ch, const Ev& e) { const SpinLock::ScopedLockType sl (liveLock); int a, b, c, d; fifo.prepareToWrite (1, a, b, c, d); if (b > 0) { fifoBuf[(size_t) a] = { ch, e }; fifo.finishedWrite (1); } }
static int indexOf (const std::vector<String>& v, const String& s) { for (size_t i = 0; i < v.size(); ++i) if (v[i] == s) return (int) i; return -1; }
void Engine::noteOn (const String& ch, int n, float v) { int i = indexOf (chIds, ch); if (i >= 0) { Ev e; e.type = evOn; e.note = jlimit (0, 127, n); e.vel = v; push (i, e); } }
void Engine::noteOff (const String& ch, int n) { int i = indexOf (chIds, ch); if (i >= 0) { Ev e; e.type = evOff; e.note = jlimit (0, 127, n); push (i, e); } }
void Engine::handleIncomingMidiMessage (MidiInput*, const MidiMessage& m)
{
    int c = midiTarget; if (c < 0) return; ++midiActivity; Ev e; if (m.isNoteOn()) { e.type = evOn; e.note = m.getNoteNumber(); e.vel = m.getFloatVelocity(); } else if (m.isNoteOff()) { e.type = evOff; e.note = m.getNoteNumber(); } else if (m.getRawDataSize() <= 3 && ! m.isMidiClock() && ! m.isActiveSense()) { e.type = evRaw; std::memcpy (e.raw, m.getRawData(), (size_t) m.getRawDataSize()); e.raw[0] = (uint8) (e.raw[0] & 0xf0); } else return; push (c, e);
}
std::vector<Engine::RecEv> Engine::takeRecorded()
{
    std::vector<RecRaw> r; r.reserve (4096); { const SpinLock::ScopedLockType sl (recLock); if (recs.empty()) return {}; std::swap (r, recs); } std::vector<RecEv> o; for (auto& x : r) if (x.ch < (int) chIds.size()) o.push_back ({ chIds[(size_t) x.ch], x.note, x.vel, x.on, x.pos }); return o;
}

//==============================================================================  Звуковой поток
void Engine::emit (const Plan& p, int ch, int note, float v, double len, int off)
{
    auto& c = p.ch[(size_t) ch]; auto add = [&] (int k, Ev e) { auto& q = evs[(size_t) k]; if (q.size() < q.capacity()) q.push_back (e); };
    for (size_t i = 0; i < held.size();) if (held[i].node == c.node.get() && held[i].note == note) { Ev e; e.type = evOff; e.note = note; e.off = off; add (ch, e); held[i] = held.back(); held.pop_back(); } else ++i;
    if (c.choke >= 0) for (size_t k = 0; k < p.ch.size(); ++k) if ((int) k != ch && p.ch[k].choke == c.choke) { Ev e; e.type = evChoke; e.off = off; add ((int) k, e); }
    Ev e; e.type = evOn; e.note = note; e.vel = v; e.off = off; add (ch, e); if (held.size() < held.capacity()) held.push_back ({ c.node.get(), note, off + jmax (1.0, len * cx.sps * .98), true });
}
void Engine::collect (const Plan& p, double a, double b, int off, int n)
{
    auto run = [&] (const Plan::Pat& q, double base, double lo, double hi, double room)   // lo, hi в шагах паттерна
    {
        auto i = std::lower_bound (q.ev.begin(), q.ev.end(), lo, [] (const Plan::PN& x, double t) { return x.t < t; }); for (; i != q.ev.end() && i->t < hi; ++i) if (i->ch < (int) p.ch.size()) emit (p, i->ch, i->n, i->v, jmin (i->l, room - (base + i->t)), jlimit (0, bs - 1, off + (int) ((base + i->t - a) * cx.sps)));
    };
    if (metronome && ! oneShot) for (double k = std::ceil (a / 4 - 1e-9) * 4; k < b; k += 4) { clickEnv = .3f; clickPh = 0; clickF = (int) k % 16 ? 1175.f : 1760.f; }
    if (! song) { if (p.patIdx < (int) p.pats.size()) run (p.pats[(size_t) p.patIdx], 0, a, b, 1e9); return; }
    for (auto& c : p.clips)
    {
        const double s = jmax (a, (double) c.t), e = jmin (b, (double) c.t + c.len); if (s >= e) continue;
        if (c.kind == 0) { auto& q = p.pats[(size_t) c.ref]; double base = c.t - c.off + std::floor ((s - c.t + c.off) / q.len) * q.len; for (; base < e; base += q.len) run (q, base, jmax (0.0, s - base), jmin ((double) q.len, e - base), c.t + c.len); }
        else if (c.kind == 1)
        {
            auto& B = c.smp->buf; const int len = B.getNumSamples(), chs = B.getNumChannels(); const double step = c.smp->sr / sr, x0 = (s - c.t + c.off) * cx.sps * step, end = jmin ((double) len, (c.len + c.off) * cx.sps * step), first = c.off * cx.sps * step, fade = c.smp->sr * .004; int o = off + (int) ((s - a) * cx.sps), k = jmin (n - (o - off), (int) std::ceil ((e - s) * cx.sps)); auto& D = insBuf[(size_t) c.ins]; insHot[(size_t) c.ins] = 1;
            for (int ch2 = 0; ch2 < 2; ++ch2) { auto* d = D.getWritePointer (ch2); auto* r = B.getReadPointer (jmin (ch2, chs - 1)); double x = x0; for (int i = 0; i < k && o + i < bs; ++i, x += step) { if (x >= end - 1) break; int j = (int) x; float f = (float) (x - j); float y = r[j] + (r[jmin (j + 1, len - 1)] - r[j]) * f; d[o + i] += y * (float) jmin (1.0, (end - x) / fade, c.off ? (x - first) / fade : 1.0); } }
        }
    }
}
void Engine::applyAuto (const Plan& p, double at)
{
    for (auto& c : p.clips) if (c.kind == 2 && at >= c.t && at < c.t + c.len)
    {
        auto& a = p.autos[(size_t) c.ref]; float y = a.a.at ((float) ((at - c.t) / c.len)); auto& s = st[(size_t) a.ins];
        switch (a.kind) { case 0: s.av = y * y; break; case 1: s.ap = y * 2 - 1; break; case 2: s.ac = y; break; case 3: s.ah = y; break; case 4: a.node->automate (a.idx, y); break; default: break; }
    }
}
void Engine::clearAuto() { for (auto& s : st) { s.av = 1; s.ap = 0; s.ac = 1; s.ah = 0; } if (active) { for (auto& c : active->ch) c.node->clearAuto(); for (auto& i : active->ins) for (auto& f : i.fx) f->clearAuto(); } }

void Engine::block (int n)
{
    { const SpinLock::ScopedTryLockType sl (planLock); if (sl.isLocked() && plan != active) active = plan; }
    if (! active) return; auto& p = *active; const int nc = (int) p.ch.size(); for (int i = 0; i < nc; ++i) evs[(size_t) i].clear(); for (size_t i = 0; i < insBuf.size(); ++i) { insBuf[i].clear (0, n); insHot[i] = 0; }
    cx.bpm = p.bpm; cx.sr = sr; cx.sps = sr * 15 / p.bpm; cx.head = this;
    if (wantStop.exchange (false)) { cx.playing = false; held.clear(); Ev e; e.type = evKill; for (int i = 0; i < nc; ++i) evs[(size_t) i].push_back (e); clearAuto(); }
    double sk = seekTo.exchange (-1); if (sk >= 0) { pos = sk; if (cx.playing) { held.clear(); Ev e; e.type = evChoke; for (int i = 0; i < nc; ++i) evs[(size_t) i].push_back (e); } }
    if (wantPlay.exchange (false)) { cx.playing = true; ended = false; }
    // Живая игра: клавиатура, мышь, MIDI.
    { int a, b, c, d; fifo.prepareToRead (fifo.getNumReady(), a, b, c, d); auto take = [&] (int s, int k) { for (int i = 0; i < k; ++i) { auto& l = fifoBuf[(size_t) (s + i)]; if (l.ch >= nc) continue; auto& q = evs[(size_t) l.ch]; if (q.size() < q.capacity()) q.push_back (l.e); if (recording && cx.playing && l.e.type <= evOn) { const SpinLock::ScopedTryLockType rl (recLock); if (rl.isLocked() && recs.size() < recs.capacity()) recs.push_back ({ l.ch, l.e.note, l.e.vel, l.e.type == evOn, pos }); } } }; take (a, b); take (c, d); fifo.finishedRead (b + d); }
    for (size_t i = 0; i < held.size();) { auto& h = held[i]; if (h.left < n) { for (int k = 0; k < nc; ++k) if (p.ch[(size_t) k].node.get() == h.node) { Ev e; e.type = evOff; e.note = h.note; e.off = (int) h.left; auto& q = evs[(size_t) k]; if (q.size() < q.capacity()) q.push_back (e); } h = held.back(); held.pop_back(); } else { h.left -= n; ++i; } }
    cx.pos = pos;
    if (cx.playing && ! ended)
    {
        double A = 0, B = song ? p.songLen : p.patIdx < (int) p.pats.size() ? p.pats[(size_t) p.patIdx].len : 16; if (song && ! oneShot && p.loopB > p.loopA) { A = p.loopA; B = p.loopB; }
        if (pos >= B || pos < 0) { pos = A; cx.pos = pos; } if (song) applyAuto (p, pos);
        for (int o = 0; o < n;)
        {
            int k = jlimit (1, n - o, (int) std::ceil ((B - pos) * cx.sps)); double to = pos + k / cx.sps; if (to >= B - 1e-7) to = B; collect (p, pos, to, o, k); pos = to; o += k;
            if (pos >= B) { if (oneShot) { ended = true; break; } pos = A; }
        }
        for (auto& h : held) if (h.fresh) { h.left -= n; h.fresh = false; }
    }
    // Короткие ноты, которые кончились внутри этого же блока.
    for (size_t i = 0; i < held.size();) if (held[i].left <= 0) { for (int k = 0; k < nc; ++k) if (p.ch[(size_t) k].node.get() == held[i].node) { Ev e; e.type = evOff; e.note = held[i].note; e.off = jlimit (0, n - 1, (int) (held[i].left + n)); auto& q = evs[(size_t) k]; if (q.size() < q.capacity()) q.push_back (e); } held[i] = held.back(); held.pop_back(); } else ++i;
    auto ramp = [n] (AudioBuffer<float>& s, AudioBuffer<float>& d, float& l0, float& r0, float l, float r) { d.addFromWithRamp (0, 0, s.getReadPointer (0), n, l0, l); d.addFromWithRamp (1, 0, s.getReadPointer (1), n, r0, r); l0 = l; r0 = r; };
    for (int i = 0; i < nc; ++i)
    {
        auto& c = p.ch[(size_t) i]; auto& q = evs[(size_t) i]; for (size_t a = 1; a < q.size(); ++a) for (size_t b = a; b > 0 && q[b].off < q[b - 1].off; --b) std::swap (q[b], q[b - 1]);
        bool hot = c.node->process (tmp, n, &q, cx); if (! hot && ! c.dly) { c.node->gl = c.l; c.node->gr = c.r; continue; } if (! hot) tmp.clear (0, n); if (c.dly) c.dly->run (tmp, n); ramp (tmp, insBuf[(size_t) c.ins], c.node->gl, c.node->gr, c.l, c.r); insHot[(size_t) c.ins] = 1;
    }
    for (int i = (int) p.ins.size() - 1; i >= 0; --i)
    {
        auto& s = p.ins[(size_t) i]; auto& z = st[(size_t) i]; auto& b = insBuf[(size_t) i]; if (insHot[(size_t) i]) z.tail = (int) (sr * 12); else if (i && z.tail <= 0) { peak[i][0] = peak[i][0] * .8f; peak[i][1] = peak[i][1] * .8f; continue; } else z.tail -= n;
        for (size_t k = 0; k < s.fx.size(); ++k)
        {
            bool blend = s.mix[k] < .999f; if (blend) { for (int c = 0; c < 2; ++c) dryBuf.copyFrom (c, 0, b, c, 0, n); if (s.dry[k]) s.dry[k]->run (dryBuf, n); }
            s.fx[k]->process (b, n, nullptr, cx); if (blend) for (int c = 0; c < 2; ++c) { b.applyGain (c, 0, n, s.mix[k]); b.addFrom (c, 0, dryBuf, c, 0, n, 1 - s.mix[k]); }
        }
        if (z.ac < .995f) { z.lp.set (Biquad::lp, 60 * std::pow (340.0, (double) z.ac), 0, 0, sr); for (int c = 0; c < 2; ++c) { auto* d = b.getWritePointer (c); for (int j = 0; j < n; ++j) d[j] = z.lp.run (d[j], c); } }
        if (z.ah > .005f) { z.hp.set (Biquad::hp, 10 * std::pow (500.0, (double) z.ah), 0, 0, sr); for (int c = 0; c < 2; ++c) { auto* d = b.getWritePointer (c); for (int j = 0; j < n; ++j) d[j] = z.hp.run (d[j], c); } }
        float l = s.l * z.av * jmin (1.f, 1 - z.ap), r = s.r * z.av * jmin (1.f, 1 + z.ap); if (s.dly) s.dly->run (b, n);
        if (i) ramp (b, insBuf[0], z.l, z.r, l, r); else { b.applyGainRamp (0, 0, n, z.l, l); b.applyGainRamp (1, 0, n, z.r, r); z.l = l; z.r = r; }
        for (int c = 0; c < 2; ++c) { float m = b.getMagnitude (c, 0, n) * (i ? (c ? r : l) : 1.f), o = peak[i][c]; peak[i][c] = jmax (m, o * .9f); }
    }
    // Мастер: лимитер с заглядыванием вперёд и мягкий потолок.
    auto *L = insBuf[0].getWritePointer (0), *R = insBuf[0].getWritePointer (1); const int N = lim.getNumSamples(); const float at = 1 - std::exp (-4.f / (float) N), rl = 1 - std::exp (-1 / (.12f * (float) sr)); int w = scopeW;
    for (int i = 0; i < n; ++i)
    {
        float pk = jmax (std::abs (L[i]), std::abs (R[i])), t = pk > .89f ? .89f / pk : 1; if (t <= limHold) { limHold = t; limLeft = N; } else if (--limLeft <= 0) limHold = t; limEnv += (limHold - limEnv) * (limHold < limEnv ? at : rl); float l = lim.getSample (0, limW), r = lim.getSample (1, limW); lim.setSample (0, limW, L[i]); lim.setSample (1, limW, R[i]); if (++limW >= N) limW = 0;
        auto soft = [] (float x) { float a = std::abs (x); return a < .85f ? x : std::copysign (.85f + .14f * std::tanh ((a - .85f) / .14f), x); }; L[i] = soft (l * limEnv); R[i] = soft (r * limEnv); if ((i & 3) == 0) { scope[w & 511] = (L[i] + R[i]) * .5f; ++w; }
        if (clickEnv > .001f && ! oneShot) { float c = std::sin (clickPh) * clickEnv; clickPh += MathConstants<float>::twoPi * clickF / (float) sr; clickEnv *= std::exp (-1 / (.012f * (float) sr)); L[i] += c; R[i] += c; }
    }
    scopeW = w & 511; posNow = pos;
}
void Engine::process (float* const* out, int nOut, int n)
{
    ScopedNoDenormals nd; for (int o = 0; o < n;) { int k = jmin (bs, n - o); block (k); for (int c = 0; c < nOut; ++c) if (out[c]) { if (active && c < 2) { if (nOut == 1) { FloatVectorOperations::copyWithMultiply (out[c] + o, insBuf[0].getReadPointer (0), .5f, k); FloatVectorOperations::addWithMultiply (out[c] + o, insBuf[0].getReadPointer (1), .5f, k); } else FloatVectorOperations::copy (out[c] + o, insBuf[0].getReadPointer (c), k); } else FloatVectorOperations::clear (out[c] + o, k); } o += k; }
}
void Engine::audioDeviceIOCallbackWithContext (const float* const* in, int nIn, float* const* out, int nOut, int n, const AudioIODeviceCallbackContext&)
{
    const ScopedTryLock sl (procLock); if (! sl.isLocked()) { for (int c = 0; c < nOut; ++c) if (out[c]) FloatVectorOperations::clear (out[c], n); return; }
    auto t0 = Time::getHighResolutionTicks(); float ip = 0; for (int c = 0; c < nIn; ++c) if (in[c]) { auto r = FloatVectorOperations::findMinAndMax (in[c], n); ip = jmax (ip, -r.getStart(), r.getEnd()); } inputPeak = jmax (ip, inputPeak * .9f);
    if (auto* w = writer.load()) if (nIn > 0 && in[0]) { if (recStart < 0) recStart = cx.playing ? pos : posNow.load(); const float* two[2] { in[0], nIn > 1 && in[1] ? in[1] : in[0] }; w->write (two, n); }
    process (out, nOut, n); float u = (float) (Time::highResolutionTicksToSeconds (Time::getHighResolutionTicks() - t0) * sr / n); cpu = cpu * .95f + u * .05f;
}
void Engine::audioDeviceAboutToStart (AudioIODevice* d) { inputLatency = d->getInputLatencyInSamples(); outputLatency = d->getOutputLatencyInSamples(); prepareAll (d->getCurrentSampleRate(), jmin (512, d->getCurrentBufferSizeSamples())); MessageManager::callAsync ([this] { if (onNeedSync) onNeedSync(); }); }
Optional<AudioPlayHead::PositionInfo> Engine::getPosition() const
{
    PositionInfo i; i.setBpm (cx.bpm); i.setIsPlaying (cx.playing); i.setIsRecording (recording); i.setPpqPosition (cx.pos / 4); i.setPpqPositionOfLastBarStart (std::floor (cx.pos / 16) * 4); i.setBarCount ((int64_t) (cx.pos / 16)); i.setTimeInSamples ((int64_t) (cx.pos * cx.sps)); i.setTimeInSeconds (cx.pos * cx.sps / cx.sr); i.setTimeSignature (TimeSignature { 4, 4 }); return i;
}

//==============================================================================  Запись и экспорт
bool Engine::startAudioRecord (const File& f)
{
    std::unique_ptr<OutputStream> os (f.createOutputStream()); if (! os) return false; WavAudioFormat wf; auto w = wf.createWriterFor (os, AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)); if (! w) return false;
    recStart = -1; writerOwn = std::make_unique<AudioFormatWriter::ThreadedWriter> (w.release(), disk, 65536); writer = writerOwn.get(); return true;
}
double Engine::stopAudioRecord() { writer = nullptr; { const ScopedLock sl (procLock); } writerOwn.reset(); return recStart; }
void Engine::beginRender (double s) { savedSr = sr; savedBs = bs; stop(); procLock.enter(); wantStop = false; prepareAll (s, 512); for (auto& n : nodes) if (auto* p = dynamic_cast<PluginNode*> (n.second.node.get())) p->setOffline (true); procLock.exit(); }
void Engine::endRender() { for (auto& n : nodes) if (auto* p = dynamic_cast<PluginNode*> (n.second.node.get())) p->setOffline (false); prepareAll (savedSr, savedBs); }
bool Engine::render (const Project& P, const String& patId, bool wholeSong, int, double, AudioBuffer<float>& out, std::function<bool (float)> prog)
{
    // План уже собран через sync(); здесь только прогон. Звуковая карта в это время получает тишину.
    const ScopedLock sl (procLock); int steps = 16; for (auto& p : P.patterns) if (p.id == patId) steps = p.len; if (wholeSong) steps = P.songLen(); const bool oldSong = song; const double oldPos = pos; song = wholeSong; oneShot = true;
    { const SpinLock::ScopedLockType pl (planLock); active = plan; } held.clear(); clearAuto(); for (auto& c : active->ch) { c.node->reset(); if (c.dly) c.dly->b.clear(); c.node->gl = c.l; c.node->gr = c.r; } for (size_t i = 0; i < active->ins.size(); ++i) { auto& x = active->ins[i]; for (auto& f : x.fx) f->reset(); for (auto& d : x.dry) if (d) d->b.clear(); if (x.dly) x.dly->b.clear(); st[i] = {}; st[i].l = x.l; st[i].r = x.r; } lim.clear(); limEnv = 1;
    wantStop = false; pos = 0; seekTo = 0; wantPlay = true; const int lat = active->latency, body = (int) (steps * sr * 15 / P.bpm), total = body + (int) (sr * 6); AudioBuffer<float> all (2, total + lat + 512); all.clear(); bool ok = true; int o = 0;
    for (; o < total + lat; o += 512) { int k = jmin (512, all.getNumSamples() - o); float* d[2] { all.getWritePointer (0, o), all.getWritePointer (1, o) }; process (d, 2, k); if ((o / 512) % 40 == 0 && prog && ! prog (jmin (1.f, (float) o / (float) (total + lat)))) { ok = false; break; } }
    // Хвост эха оставляем, тишину после него отрезаем.
    int end = total; while (end > body && all.getMagnitude (lat + jmax (0, end - 2048), jmin (2048, end)) < .0002f) end -= 2048; end = jmax (end, body); out.setSize (2, end); for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, all, c, lat, end);
    oneShot = false; ended = false; cx.playing = false; clearAuto(); held.clear(); song = oldSong; pos = oldPos; for (auto& c : active->ch) c.node->reset(); for (auto& x : active->ins) for (auto& f : x.fx) f->reset(); posNow = oldPos; return ok;
}
