// Kolobeat: плейлист и пианоролл.
#include "Ui.h"
using namespace juce;

namespace
{
struct HeadLine : Component { HeadLine() { setInterceptsMouseClicks (false, false); } void paint (Graphics& g) override { g.fillAll (Colours::white.withAlpha (.85f)); } };
struct Scroller : ScrollBar::Listener { std::function<void()> f; void scrollBarMoved (ScrollBar*, double) override { f(); } };

// Общая основа: прокрутка, масштаб, линейка.
struct Canvas : View
{
    ScrollBar hs { false }, vs { true }; Scroller sc; HeadLine line; double px = 12, ox = 0, oy = 0; int left = 150, top = 26, bottom = 0; int drag = 0; Point<int> last;
    Canvas() { addAndMakeVisible (hs); addAndMakeVisible (vs); addChildComponent (line); sc.f = [this] { ox = hs.getCurrentRangeStart(); oy = vs.getCurrentRangeStart(); repaint(); }; hs.addListener (&sc); vs.addListener (&sc); setMouseCursor (MouseCursor::NormalCursor); }
    virtual double contentW() const = 0; virtual double contentH() const = 0; int vw() const { return getWidth() - left - 10; } int vh() const { return getHeight() - top - bottom - 10; }
    void bars() { ox = jlimit (0.0, jmax (0.0, contentW() - vw()), ox); oy = jlimit (0.0, jmax (0.0, contentH() - vh()), oy); hs.setBounds (left, getHeight() - 10, vw(), 10); vs.setBounds (getWidth() - 10, top, 10, vh()); hs.setRangeLimits (0, jmax (contentW(), (double) vw()), dontSendNotification); hs.setCurrentRange (ox, vw(), dontSendNotification); vs.setRangeLimits (0, jmax (contentH(), (double) vh()), dontSendNotification); vs.setCurrentRange (oy, vh(), dontSendNotification); }
    void resized() override { bars(); } int X (double step) const { return left + roundToInt (step * px - ox); } double stepAt (int x) const { return (x - left + ox) / px; }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override
    {
        if (e.mods.isCommandDown() || e.mods.isCtrlDown()) { double s = stepAt (e.x); px = jlimit (minPx(), 60.0, px * std::pow (2.0, w.deltaY * 1.5)); ox = s * px - (e.x - left); } else if (e.mods.isShiftDown()) ox -= (w.deltaY + w.deltaX) * 300; else { ox -= w.deltaX * 300; oy -= w.deltaY * 220; } bars(); repaint();
    }
    void mouseMagnify (const MouseEvent& e, float f) override { double s = stepAt (e.x); px = jlimit (minPx(), 60.0, px * f); ox = s * px - (e.x - left); bars(); repaint(); }
    virtual double minPx() const { return 1; }
    void grid (Graphics& g, int len, int y0, int y1) { for (int s = jmax (0, (int) (ox / px)); s <= len; ++s) { int x = X (s); if (x > getWidth()) break; if (x < left) continue; if (s % 16 && (s % 4 || px * 4 < 9) && px < 8) continue; g.setColour (s % 16 == 0 ? col::line.brighter (.15f) : s % 4 == 0 ? col::line.withAlpha (.75f) : col::line.withAlpha (.3f)); g.fillRect (x, y0, 1, y1 - y0); } }
    void ruler (Graphics& g, int len) { g.setColour (col::pan); g.fillRect (left, 0, getWidth() - left, top); int every = px * 16 < 28 ? 4 : 1; for (int b = 0; b * 16 <= len; ++b) { int x = X (b * 16); if (x < left - 4 || x > getWidth()) continue; g.setColour (col::line); g.fillRect (x, top - 8, 1, 8); if (b % every == 0) drawText (g, String (b + 1), { x + 4, 0, 40, top }, 12, col::mut); } }
    void moveLine (double step, bool vis) { int x = X (step); line.setVisible (vis && x >= left && x < getWidth() - 10); line.setBounds (x, top, 2, vh() + bottom); }
};

//==============================================================================  Плейлист
struct Song final : Canvas
{
    static constexpr int TH = 46; double grabStep = 0; int mode = 0, point = -1; String hitId; Rectangle<int> box; std::vector<Clip> before; int dT = 0, dR = 0; bool changed = false;   // mode: 1 двигать, 2 длина, 3 рамка, 4 петля, 5 точка, 6 рисуем, 7 стираем
    Song() { px = 5; left = 158; setComponentID ("stage"); setHelpText ("Плейлист: тут из паттернов складывают трек. Щелчок ставит плашку, край тянет, правая кнопка стирает, двойной щелчок открывает"_u); }
    double contentW() const override { return (S->P.songLen() + 256) * px; } double contentH() const override { return kTracks * TH; } double minPx() const override { return .8; }
    int Y (int tr) const { return top + tr * TH - (int) oy; } int trackAt (int y) const { return jlimit (0, kTracks - 1, (int) ((y - top + oy) / TH)); } Rectangle<int> rect (const Clip& c) const { int x = X (c.t); return { x, Y (c.tr) + 1, jmax (4, X (c.t + c.len) - x - 1), TH - 3 }; }
    int snapped (double s) const { int q = px >= 9 ? 4 : 16; return jmax (0, (int) std::floor (s / q) * q); }
    Clip* find (const String& id) { for (auto& c : S->P.clips) if (c.id == id) return &c; return nullptr; }
    Clip* hit (Point<int> p) { for (size_t i = S->P.clips.size(); i-- > 0;) if (rect (S->P.clips[i]).contains (p)) return &S->P.clips[i]; return nullptr; }
    Point<float> pt (const Clip& c, std::pair<float, float> q) const { auto r = rect (c).toFloat().withTrimmedTop (14).reduced (0, 4); return { r.getX() + q.first * r.getWidth(), r.getBottom() - q.second * r.getHeight() }; }
    void sync() override { bars(); repaint(); } void tick() override { moveLine (S->eng->posNow, S->eng->song); }
    void paint (Graphics& g) override
    {
        g.fillAll (col::dark); auto& P = S->P; const int len = (int) (contentW() / px); { Graphics::ScopedSaveState ss (g); g.reduceClipRegion (left, top, vw(), vh()); for (int t = trackAt (top); t < kTracks && Y (t) < getHeight(); ++t) { if (t % 2) { g.setColour (Colour (0xff20111a)); g.fillRect (left, Y (t), getWidth(), TH); } g.setColour (col::line.withAlpha (.4f)); g.fillRect (left, Y (t) + TH - 1, getWidth(), 1); } grid (g, len, top, getHeight());
        for (auto& c : P.clips)
        {
            auto r = rect (c); if (r.getRight() < left || r.getX() > getWidth() || r.getBottom() < top || r.getY() > getHeight()) continue; const bool mute = P.tracks[(size_t) c.tr].mute; Colour k = col::mut; String nm; auto* p = c.kind == "pat" ? P.pat (c.ref) : nullptr; auto* a = c.kind == "auto" ? P.autom (c.ref) : nullptr; auto* s = c.kind == "audio" ? samples().get (c.ref) : nullptr; if (p) { k = p->color; nm = p->name; } if (a) { k = col::teal; nm = a->name; } if (s) { k = Colour (0xff8fc7ff); nm = s->name; } if (mute) k = k.withMultipliedSaturation (.2f).darker (.4f);
            g.setColour (k.withAlpha (.24f)); g.fillRoundedRectangle (r.toFloat(), 5); g.setColour (k); auto head = r.withHeight (14); g.fillRoundedRectangle (head.toFloat(), 4); auto vis = head.getIntersection ({ left, 0, getWidth(), getHeight() }); drawText (g, nm.isEmpty() ? "Файл не найден"_u : nm, vis.reduced (5, 0), 11, col::bg, Justification::centredLeft, 700); auto in = r.withTrimmedTop (15).reduced (0, 3); Graphics::ScopedSaveState cs (g); g.reduceClipRegion (r);
            if (p) { int lo = 127, hi = 0; for (auto& n : p->notes) for (auto& q : n.second) { lo = jmin (lo, q.n); hi = jmax (hi, q.n); } if (hi - lo < 10) { int m = (hi + lo) / 2; lo = m - 5; hi = m + 5; } g.setColour (k); for (int base = -(c.off % p->len); base < c.len; base += p->len) { int row = 0; for (auto& ch : P.channels) { if (p->hasNotes (ch.id)) for (auto& q : p->notes[ch.id]) { double t = base + q.t; if (t >= 0 && t < c.len) g.fillRect ((float) (r.getX() + t * px), (float) in.getY() + (float) (hi - q.n) / (float) (hi - lo + 1) * (float) in.getHeight(), (float) jmax (1.5, jmin (q.l, c.len - t) * px - 1), 2.4f); } else if (p->hasSteps (ch.id)) { auto& st = p->steps[ch.id]; for (int i = 0; i < jmin ((int) st.size(), p->len); ++i) if (st[(size_t) i] > 0 && base + i >= 0 && base + i < c.len) g.fillRect ((float) (r.getX() + (base + i) * px), (float) (in.getY() + row * 4), (float) jmax (1.5, px * .7), 3.f); } if (p->hasSteps (ch.id) && ! p->hasNotes (ch.id)) row = (row + 1) % 7; } if (base > 0) { g.setColour (col::bg.withAlpha (.5f)); g.fillRect (r.getX() + (int) (base * px), r.getY(), 1, r.getHeight()); g.setColour (k); } } }
            if (s) { g.setColour (k); const double per = 200.0 / (s->sr / jmax (64, (int) (s->sr / 200))) ; ignoreUnused (per); const double sd = 15 / P.bpm, pps = s->sr / jmax (64, (int) (s->sr / 200)); for (int x = jmax (left, r.getX()); x < jmin (getWidth(), r.getRight()); ++x) { int i = (int) (((x - r.getX()) / px + c.off) * sd * pps); if (i >= (int) s->peaks.size()) break; auto q = s->peaks[(size_t) jmax (0, i)]; float m = (float) in.getCentreY(), h = (float) in.getHeight() / 2; g.drawVerticalLine (x, m - q.second * h, m - q.first * h + 1); } }
            if (a) { Path q; for (size_t i = 0; i < a->pts.size(); ++i) { auto z = pt (c, a->pts[i]); if (! i) q.startNewSubPath ((float) r.getX(), z.y); q.lineTo (z); if (i + 1 == a->pts.size()) q.lineTo ((float) r.getRight(), z.y); } g.setColour (k); g.strokePath (q, PathStrokeType (2)); for (auto& z : a->pts) { auto o = pt (c, z); g.fillEllipse (o.x - 4, o.y - 4, 8, 8); } }
            if (c.sel) { g.setColour (Colours::white); g.drawRoundedRectangle (r.toFloat().reduced (1), 5, 2); }
        }
        if (P.clips.empty()) drawText (g, "Выбери паттерн сверху и щёлкни сюда: трек собирают из кусочков"_u, { left, top, vw(), 120 }, 15, col::mut, Justification::centred); if (mode == 3) { g.setColour (col::teal.withAlpha (.2f)); g.fillRect (box); g.setColour (col::teal); g.drawRect (box); } }
        ruler (g, len); if (P.loopB > P.loopA) { g.setColour (col::gold.withAlpha (.35f)); g.fillRect (jmax (left, X (P.loopA)), 0, X (P.loopB) - jmax (left, X (P.loopA)), top); }
        g.setColour (col::pan); g.fillRect (0, 0, left, getHeight()); for (int t = trackAt (top); t < kTracks && Y (t) < getHeight(); ++t) { auto& k = P.tracks[(size_t) t]; g.setColour (k.mute ? col::pan2.darker (.3f) : col::pan2); g.fillRoundedRectangle (4.f, (float) Y (t) + 2, (float) left - 10, (float) TH - 5, 6); g.setColour (k.mute ? col::line : col::gold); g.fillEllipse (12.f, (float) Y (t) + TH / 2.f - 5, 9, 9); drawText (g, k.name, { 28, Y (t), left - 40, TH - 3 }, 12.5f, k.mute ? col::mut : col::ink); } g.setColour (col::pan); g.fillRect (0, 0, left, top); drawText (g, "Дорожки"_u, { 12, 0, 90, top }, 12, col::mut);
    }
    void put (Point<int> p)
    {
        auto& P = S->P; int t = snapped (stepAt (p.x)), tr = trackAt (p.y); Clip c; c.id = newId(); c.kind = S->brushKind; c.ref = S->brush.isEmpty() ? S->curPat : S->brush; if (S->brush.isEmpty()) c.kind = "pat"; c.tr = tr; c.t = t; if (c.kind == "pat") { auto* q = P.pat (c.ref); if (! q) { c.ref = S->curPat; q = S->pat(); } c.len = q->len; } else if (auto* s = samples().get (c.ref)) c.len = jmax (1, (int) std::ceil (s->seconds() * P.bpm / 15)); else c.len = 64;
        for (auto& o : P.clips) if (o.tr == tr && o.t < t + c.len && t < o.t + o.len) return; P.clips.push_back (c); changed = true; repaint();
    }
    void mouseMove (const MouseEvent& e) override { auto* c = e.x > left && e.y > top ? hit (e.getPosition()) : nullptr; setMouseCursor (c && e.x > rect (*c).getRight() - 8 ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor); }
    void mouseDown (const MouseEvent& e) override
    {
        auto& P = S->P; auto p = e.getPosition(); last = p; changed = false; mode = 0; grabKeyboardFocus(); if (p.x < left) { if (p.y < top) return; int t = trackAt (p.y); if (e.mods.isPopupMenu()) { trackMenu (t); return; } if (p.x < 26) { P.tracks[(size_t) t].mute = ! P.tracks[(size_t) t].mute; S->commit(); } return; }
        if (p.y < top) { mode = 4; grabStep = snapped (stepAt (p.x)); return; } auto* c = hit (p); if (c) hitId = c->id;
        if (c && c->kind == "auto" && p.y > rect (*c).getY() + 14 && S->tool != toErase && S->tool != toCut) if (auto* a = P.autom (c->ref)) { point = -1; for (size_t i = 0; i < a->pts.size(); ++i) if (pt (*c, a->pts[i]).getDistanceFrom (p.toFloat()) < 9) point = (int) i; if (point >= 0) { if (e.mods.isPopupMenu()) { if (a->pts.size() > 1) a->pts.erase (a->pts.begin() + point); S->commit(); } else mode = 5; return; } if (e.getNumberOfClicks() > 1) { auto r = rect (*c).toFloat().withTrimmedTop (14).reduced (0, 4); std::pair<float, float> q { jlimit (0.f, 1.f, ((float) p.x - r.getX()) / r.getWidth()), jlimit (0.f, 1.f, (r.getBottom() - (float) p.y) / r.getHeight()) }; auto i = std::upper_bound (a->pts.begin(), a->pts.end(), q); point = (int) (i - a->pts.begin()); a->pts.insert (i, q); mode = 5; changed = true; repaint(); return; } if (! e.mods.isPopupMenu()) return; }
        if (e.mods.isPopupMenu() || S->tool == toErase) { mode = 7; erase (p); return; }
        if (S->tool == toCut && c) { int s = (int) std::round (stepAt (p.x)); if (px < 9) s = roundToInt (s / 4.0) * 4; if (s > c->t && s < c->t + c->len) { Clip d = *c; d.id = newId(); d.t = s; d.off = c->off + s - c->t; d.len = c->t + c->len - s; c->len = s - c->t; P.clips.push_back (d); S->commit(); } return; }
        if (c)
        {
            if (e.getNumberOfClicks() > 1) { if (c->kind == "pat") { S->curPat = c->ref; S->touch(); setTab (tRoll); if (S->refresh) S->refresh(); } else if (c->kind == "audio") audioMenu (c->id); return; }
            if (! c->sel) { if (! e.mods.isShiftDown()) for (auto& x : P.clips) x.sel = false; c->sel = true; } mode = p.x > rect (*c).getRight() - 8 ? 2 : 1; if (mode == 1 && e.mods.isAltDown()) { std::vector<Clip> add; for (auto& x : P.clips) if (x.sel) { auto y = x; y.id = newId(); y.sel = false; add.push_back (y); } for (auto& x : add) P.clips.push_back (x); } if (auto* z = find (hitId); z && z->kind == "pat") { S->brush = z->ref; S->brushKind = "pat"; S->curPat = z->ref; S->touch(); } before = P.clips; dT = dR = 0; repaint(); return;
        }
        for (auto& x : P.clips) x.sel = false; if (S->tool == toSelect || e.mods.isCommandDown()) { mode = 3; box = { p, p }; } else { mode = 6; put (p); } repaint();
    }
    void erase (Point<int> p) { if (auto* c = hit (p)) { auto id = c->id; std::erase_if (S->P.clips, [&] (auto& x) { return x.id == id; }); changed = true; repaint(); } }
    void mouseDrag (const MouseEvent& e) override
    {
        auto& P = S->P; auto p = e.getPosition(); if (mode == 4) { int a = (int) grabStep, b = snapped (stepAt (p.x)) + (px >= 9 ? 4 : 16); if (e.mouseWasDraggedSinceMouseDown()) { P.loopA = jmin (a, b - 16); P.loopB = jmax (a, b); P.loopA = jmax (0, P.loopA); repaint(); } return; }
        if (mode == 7) { erase (p); return; } if (mode == 6) { put (p); return; } if (mode == 3) { box = Rectangle<int> (last, p); for (auto& c : P.clips) c.sel = rect (c).intersects (box); repaint(); return; }
        if (mode == 5) if (auto* c = find (hitId)) if (auto* a = P.autom (c->ref)) { auto r = rect (*c).toFloat().withTrimmedTop (14).reduced (0, 4); float lo = point ? a->pts[(size_t) point - 1].first : 0, hi = point + 1 < (int) a->pts.size() ? a->pts[(size_t) point + 1].first : 1; a->pts[(size_t) point] = { jlimit (lo, hi, ((float) p.x - r.getX()) / r.getWidth()), jlimit (0.f, 1.f, (r.getBottom() - (float) p.y) / r.getHeight()) }; changed = true; S->touch(); repaint(); return; }
        const int q = e.mods.isShiftDown() ? 1 : px >= 9 ? 4 : 16; const int ds = roundToInt ((p.x - last.x) / px / q) * q; if (mode == 1) { int dr = trackAt (p.y) - trackAt (last.y), lo = 0, rl = 0, rh = 0; for (auto& c : before) if (c.sel) { lo = jmax (lo, -c.t - ds); rl = jmax (rl, -(c.tr + dr)); rh = jmax (rh, c.tr + dr - kTracks + 1); } for (size_t i = 0; i < before.size(); ++i) if (before[i].sel) { P.clips[i].t = jmax (0, before[i].t + ds + lo); P.clips[i].tr = jlimit (0, kTracks - 1, before[i].tr + dr + rl - rh); } changed |= ds || dr; repaint(); }
        if (mode == 2) { for (size_t i = 0; i < before.size(); ++i) if (before[i].sel) P.clips[i].len = jmax (px >= 9 || e.mods.isShiftDown() ? 1 : 4, before[i].len + (px >= 9 || e.mods.isShiftDown() ? roundToInt ((p.x - last.x) / px) : roundToInt ((p.x - last.x) / px / 4) * 4)); changed |= p.x != last.x; repaint(); }
    }
    void mouseUp (const MouseEvent& e) override { if (mode == 4) { if (! e.mouseWasDraggedSinceMouseDown()) { S->P.loopA = S->P.loopB = 0; S->eng->seek (grabStep); } S->commit(); } else if (changed) S->commit(); mode = 0; repaint(); }
    void trackMenu (int t)
    {
        PopupMenu m, ins; m.addSectionHeader (S->P.tracks[(size_t) t].name); m.addItem (1, "Переименовать"_u); m.addItem (2, "Выключить звук"_u, true, S->P.tracks[(size_t) t].mute); for (int i = 0; i <= kInserts; ++i) ins.addItem (100 + i, String (i) + ". " + S->P.mixer[(size_t) i].name, true, S->P.tracks[(size_t) t].ins == i); m.addSubMenu ("Звуковые клипы идут в"_u, ins);
        m.showMenuAsync ({}, [t] (int r) { auto& k = S->P.tracks[(size_t) t]; if (r == 1) askText ("Имя дорожки"_u, k.name, [t] (String s) { S->P.tracks[(size_t) t].name = s; S->commit(); }); else if (r == 2) { k.mute = ! k.mute; S->commit(); } else if (r >= 100) { k.ins = r - 100; S->commit(); } });
    }
    void audioMenu (const String& id)
    {
        PopupMenu m, bars, semi; m.addSectionHeader ("Звуковой клип"_u); int k = 0; for (int b : { 1, 2, 4, 8, 16 }) bars.addItem (10 + k++, String (b) + (b == 1 ? " такт"_u : b < 5 ? " такта"_u : " тактов"_u)); m.addSubMenu ("Растянуть в темп, высота та же"_u, bars); for (int s = 12; s >= -12; --s) if (s) semi.addItem (50 + s, (s > 0 ? "+" : "") + String (s) + " пт"_u); m.addSubMenu ("Сдвинуть высоту, длина та же"_u, semi); m.addItem (1, "Сделать инструментом"_u);
        m.showMenuAsync ({}, [this, id] (int r)
        {
            auto* c = find (id); if (! c || r == 0) return; auto* s = samples().get (c->ref); if (! s) return; if (r == 1) { auto n = mkChannel ("sample"); n.name = s->name; n.smp = s->id; n.ins = S->freeInsert(); S->addChannel (n); return; }
            static const int bs[] { 1, 2, 4, 8, 16 }; const bool st = r < 20; const int len = st ? bs[r - 10] * 16 : c->len; const double sd = 15 / S->P.bpm, ratio = st ? len * sd / s->seconds() : 1; if (ratio < .1 || ratio > 10) { S->toast ("Слишком сильное растяжение: можно до 10 раз"_u); return; }
            S->toast ("Считаю..."_u); String ref = c->ref; int sh = st ? 0 : r - 50; Thread::launch ([this, id, ref, ratio, sh, len, st, s] { auto b = std::make_shared<AudioBuffer<float>> (stretchAudio (s->buf, s->sr, ratio, sh)); MessageManager::callAsync ([=, this] { auto* z = samples().add (s->name + (st ? " (в темп)"_u : " (" + String (sh) + ")"), std::move (*b), s->sr); if (! S) return; if (auto* q = find (id)) { q->ref = z->id; if (st) { q->len = len; q->off = 0; } S->commit(); S->toast ("Готово"_u); } }); });
        });
    }
    bool key (const KeyPress& k)
    {
        auto& P = S->P; const int c = latinKey (k); const bool cmd = k.getModifiers().isCommandDown(); bool any = false; for (auto& x : P.clips) any |= x.sel;
        if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { std::erase_if (P.clips, [] (auto& x) { return x.sel; }); S->commit(); return true; } if (cmd && c == 'A') { for (auto& x : P.clips) x.sel = true; repaint(); return true; }
        if (cmd && c == 'D' && any) { int a = 1 << 30, b = 0; for (auto& x : P.clips) if (x.sel) { a = jmin (a, x.t); b = jmax (b, x.t + x.len); } std::vector<Clip> add; for (auto& x : P.clips) if (x.sel) { auto y = x; y.id = newId(); y.t += b - a; add.push_back (y); x.sel = false; } for (auto& y : add) P.clips.push_back (y); S->commit(); return true; } return false;
    }
};

//==============================================================================  Пианоролл
struct Roll final : Canvas
{
    static constexpr int NH = 15; int mode = 0; std::vector<Note> before; size_t hitI = 0; Rectangle<int> box; bool changed = false, first = true; int keyDown = -1, sounding = -1; String lastCh;   // 1 двигать, 2 длина, 3 рамка, 4 сила, 7 стираем, 8 клавиши
    Roll() { px = 24; left = 74; bottom = 74; setComponentID ("stage"); setHelpText ("Пианоролл: щелчок ставит ноту, правый край тянет длину, правая кнопка стирает, столбики внизу меняют силу"_u); }
    static std::vector<Note> clip; Channel* ch() const { return S->ch(); } Pattern* pt() const { return S->pat(); }
    double contentW() const override { return (pt() ? pt()->len : 16) * px + 80; } double contentH() const override { return 128 * NH; } double minPx() const override { return 4; }
    int Y (int n) const { return top + (127 - n) * NH - (int) oy; } int noteAt (int y) const { return jlimit (0, 127, 127 - (int) std::floor ((y - top + oy) / NH)); }
    std::vector<Note>& N() { return notesOf (*pt(), *ch()); } std::vector<Note> view() const { auto* p = pt(); auto* c = ch(); if (! p || ! c) return {}; if (p->hasNotes (c->id)) return p->notes[c->id]; std::vector<Note> o; if (p->hasSteps (c->id)) { auto& s = p->steps[c->id]; for (size_t i = 0; i < s.size() && (int) i < p->len; ++i) if (s[i] > 0) { Note n; n.t = (double) i; n.n = c->note; n.v = s[i]; o.push_back (n); } } return o; }
    bool inScale (int n) const { auto& t = findScale (S->P.scale).tones; int d = ((n - S->P.root) % 12 + 12) % 12; return std::find (t.begin(), t.end(), d) != t.end(); }
    int fit (int n) const { if (! S->lockScale || (ch()->type == "drum" && ch()->kind != "808")) return n; if (inScale (n)) return n; return inScale (n - 1) ? n - 1 : inScale (n + 1) ? n + 1 : n; }
    Rectangle<int> rect (const Note& n) const { int x = X (n.t); return { x, Y (n.n), jmax (5, X (n.t + n.l) - x), NH - 1 }; } double snap (double s) const { return S->snap <= 0 ? s : std::floor (s / S->snap + 1e-6) * S->snap; }
    void centre() { auto v = view(); double m = ch() ? ch()->note : 60; if (! v.empty()) { m = 0; for (auto& n : v) m += n.n; m /= (double) v.size(); } oy = (127 - m) * NH - vh() / 2.0; }
    void sync() override { auto k = S->curCh + S->curPat; if (k != lastCh || first) { lastCh = k; if (getHeight() > 100) { first = false; centre(); } } bars(); repaint(); } void resized() override { if (first && getHeight() > 100) { first = false; centre(); } bars(); } void tick() override { moveLine (S->eng->posNow, ! S->eng->song); }
    int hit (Point<int> p) { auto v = view(); for (size_t i = v.size(); i-- > 0;) if (rect (v[i]).expanded (1).contains (p)) return (int) i; return -1; }
    void paint (Graphics& g) override
    {
        g.fillAll (col::dark); auto* p = pt(); auto* c = ch(); if (! p || ! c) { drawText (g, "Выбери инструмент в стойке внизу"_u, getLocalBounds(), 16, col::mut, Justification::centred); return; } const int yb = getHeight() - bottom - 10, end = X (p->len);
        { Graphics::ScopedSaveState ss (g); g.reduceClipRegion (left, top, vw(), yb - top); for (int n = noteAt (yb); n <= noteAt (top); ++n) { int y = Y (n); g.setColour (inScale (n) ? Colour (0xff301a27) : Colour (0xff1c0e15)); g.fillRect (left, y, getWidth(), NH - 1); if (((n - S->P.root) % 12 + 12) % 12 == 0) { g.setColour (col::gold.withAlpha (.1f)); g.fillRect (left, y, getWidth(), NH - 1); } } if (S->snap > 0 && S->snap < 1) for (double s = 0; s < p->len; s += S->snap) { g.setColour (col::line.withAlpha (.2f)); if (px * S->snap > 5) g.fillRect (X (s), top, 1, yb - top); } grid (g, p->len, top, yb);
          for (auto& o : S->P.channels) if (o.id != c->id && o.type != "drum" && p->hasNotes (o.id)) for (auto& n : p->notes[o.id]) { g.setColour (o.color.withAlpha (.16f)); g.fillRoundedRectangle (rect (n).toFloat(), 3); }
          for (auto& n : view()) { auto r = rect (n).toFloat(); g.setColour (c->color.withMultipliedBrightness (.55f + .45f * n.v)); g.fillRoundedRectangle (r, 3); if (n.sel) { g.setColour (Colours::white); g.drawRoundedRectangle (r.reduced (.5f), 3, 2); } if (r.getWidth() > 34) drawText (g, noteName (n.n), r.toNearestInt().reduced (4, 0), 10.5f, col::bg, Justification::centredLeft, 600); }
          g.setColour (Colour (0xa0120810)); g.fillRect (end, top, getWidth(), yb); if (mode == 3) { g.setColour (col::teal.withAlpha (.2f)); g.fillRect (box); g.setColour (col::teal); g.drawRect (box); } }
        g.setColour (col::pan); g.fillRect (0, yb, getWidth(), bottom + 10); drawText (g, "Сила"_u, { 8, yb, left, 24 }, 12, col::mut); { Graphics::ScopedSaveState ss (g); g.reduceClipRegion (left, yb, vw(), bottom); for (auto& n : view()) { float h = n.v * (float) (bottom - 10); g.setColour (n.sel ? Colours::white : c->color); g.fillRoundedRectangle ((float) X (n.t), (float) (yb + bottom - 2) - h, (float) jmax (4.0, jmin (9.0, px * .6)), h, 2); } }
        ruler (g, p->len); { Graphics::ScopedSaveState ss (g); g.reduceClipRegion (0, top, left, yb - top); for (int n = noteAt (yb); n <= noteAt (top); ++n) { static const bool blk[] { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 }; int y = Y (n); g.setColour (n == sounding ? col::gold : blk[n % 12] ? Colour (0xff2a141f) : Colour (0xfff3dfd0)); g.fillRect (0, y, blk[n % 12] ? left - 24 : left - 2, NH - 1); if (n % 12 == 0 || (NH > 13 && ! blk[n % 12])) drawText (g, noteName (n), { left - 48, y, 44, NH - 1 }, 10, Colour (0xff5a2a3f), Justification::centredRight, n % 12 ? 400 : 700); } } g.setColour (col::pan); g.fillRect (0, 0, left, top);
    }
    void sound (int n) { if (n == sounding) return; if (sounding >= 0) S->eng->noteOff (S->curCh, sounding); sounding = n; if (n >= 0) S->eng->noteOn (S->curCh, n, .8f); repaint (0, 0, left, getHeight()); }
    void mouseMove (const MouseEvent& e) override { int i = e.x > left && e.y > top ? hit (e.getPosition()) : -1; auto v = view(); setMouseCursor (i >= 0 && e.x > rect (v[(size_t) i]).getRight() - 7 ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor); }
    void mouseDown (const MouseEvent& e) override
    {
        if (! pt() || ! ch()) return; auto p = e.getPosition(); last = p; changed = false; mode = 0; grabKeyboardFocus(); const int yb = getHeight() - bottom - 10; if (p.y < top) { if (p.x > left) { S->eng->seek (jlimit (0.0, (double) pt()->len - 1, std::floor (stepAt (p.x)))); if (S->eng->song) S->setSong (false); } return; }
        if (p.y >= yb) { if (p.x > left) { mode = 4; N(); vel (p); } return; } if (p.x < left) { mode = 8; sound (noteAt (p.y)); return; } int i = hit (p); if (e.mods.isPopupMenu() || S->tool == toErase) { mode = 7; erase (p); return; } auto& n = N();
        if (S->tool == toCut && i >= 0) { auto& a = n[(size_t) i]; double s = snap (stepAt (p.x)); if (s > a.t && s < a.t + a.l) { Note b = a; b.t = s; b.l = a.t + a.l - s; a.l = s - a.t; n.push_back (b); S->commit(); } return; }
        if (i >= 0) { auto& a = n[(size_t) i]; if (! a.sel) { if (! e.mods.isShiftDown()) for (auto& x : n) x.sel = false; a.sel = true; } hitI = (size_t) i; mode = p.x > rect (a).getRight() - 7 ? 2 : 1; if (mode == 1 && e.mods.isAltDown()) { auto k = n; for (auto x : k) if (x.sel) { x.sel = false; n.push_back (x); } } before = n; sound (a.n); repaint(); return; }
        for (auto& x : n) x.sel = false; if (S->tool == toSelect || e.mods.isCommandDown()) { mode = 3; box = { p, p }; repaint(); return; }
        double t = snap (stepAt (p.x)); if (t >= pt()->len || t < 0) return; int root = fit (noteAt (p.y)); for (int d : chords()[(size_t) S->chord].tones) { Note a; a.t = t; a.l = S->lastLen; a.n = jlimit (0, 127, S->chord ? fit (root + d) : root); a.v = .8f; a.sel = true; n.push_back (a); if (d) S->eng->noteOn (S->curCh, a.n, .7f); } auto extra = chords()[(size_t) S->chord].tones; for (int d : extra) if (d) { int q = fit (root + d); auto id = S->curCh; Timer::callAfterDelay (300, [q, id] { if (S) S->eng->noteOff (id, q); }); } hitI = n.size() - chords()[(size_t) S->chord].tones.size(); before = n; mode = 2; changed = true; sound (root); repaint();
    }
    void erase (Point<int> p) { int i = hit (p); if (i >= 0) { auto& n = N(); n.erase (n.begin() + i); changed = true; repaint(); } }
    void vel (Point<int> p) { const int yb = getHeight() - bottom - 10; float v = jlimit (.02f, 1.f, (float) (yb + bottom - 2 - p.y) / (float) (bottom - 10)); auto& n = N(); double bd = 12; for (auto& x : n) bd = jmin (bd, (double) std::abs (X (x.t) + 4 - p.x)); if (bd < 12) for (auto& x : n) if (std::abs (std::abs (X (x.t) + 4 - p.x) - bd) < 1.5) { x.v = v; changed = true; } repaint(); }
    void mouseDrag (const MouseEvent& e) override
    {
        auto p = e.getPosition(); if (! mode) return; if (mode == 8) { sound (noteAt (p.y)); return; } if (mode == 7) { erase (p); return; } if (mode == 4) { vel (p); return; } auto& n = N(); if (mode == 3) { box = Rectangle<int> (last, p); for (auto& x : n) x.sel = rect (x).intersects (box); repaint(); return; } if (before.size() != n.size()) return;
        const double q = S->snap <= 0 || e.mods.isShiftDown() ? .02 : S->snap, ds = std::round ((p.x - last.x) / px / q) * q; const double L = pt()->len; if (mode == 1) { int dn = noteAt (p.y) - noteAt (last.y); double lo = 0; for (auto& b : before) if (b.sel) lo = jmax (lo, -b.t - ds); for (size_t i = 0; i < n.size(); ++i) if (before[i].sel) { n[i].t = jmin (L - .02, before[i].t + ds + lo); n[i].n = jlimit (0, 127, dn ? fit (before[i].n + dn) : before[i].n); } sound (n[hitI].n); changed |= ds != 0 || dn; }
        else if (mode == 2) { for (size_t i = 0; i < n.size(); ++i) if (before[i].sel) n[i].l = jmax (jmax (.1, S->snap > 0 ? jmin (S->snap, before[i].l) : .1), before[i].l + ds); S->lastLen = n[hitI].l; changed |= ds != 0; } repaint();
    }
    void mouseUp (const MouseEvent&) override { sound (-1); if (changed) { for (auto& x : N()) if (mode == 2) x.sel = false; S->commit(); } mode = 0; repaint(); }
    bool key (const KeyPress& k)
    {
        if (! pt() || ! ch()) return false; auto& n = N(); const int c = latinKey (k); const bool cmd = k.getModifiers().isCommandDown(), sh = k.getModifiers().isShiftDown(); bool any = false; for (auto& x : n) any |= x.sel; auto done = [&] { S->commit(); return true; };
        if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { std::erase_if (n, [] (auto& x) { return x.sel; }); return done(); } if (cmd && c == 'A') { for (auto& x : n) x.sel = true; repaint(); return true; }
        if (cmd && (c == 'C' || c == 'X') && any) { clip.clear(); for (auto& x : n) if (x.sel) clip.push_back (x); if (c == 'X') { std::erase_if (n, [] (auto& x) { return x.sel; }); return done(); } S->toast ("Скопировано нот: "_u + String ((int) clip.size())); return true; }
        if (cmd && c == 'V' && ! clip.empty()) { for (auto& x : n) x.sel = false; for (auto x : clip) if (x.t < pt()->len) { x.sel = true; n.push_back (x); } return done(); }
        if (cmd && c == 'D' && any) { double a = 1e9, b = 0; for (auto& x : n) if (x.sel) { a = jmin (a, x.t); b = jmax (b, x.t + x.l); } double d = std::ceil ((b - a) / 4 - .01) * 4; auto o = n; for (auto& x : n) x.sel = false; for (auto x : o) if (x.sel && x.t + d < pt()->len) { x.t += d; n.push_back (x); } return done(); }
        if (! any) return false; int dn = k.isKeyCode (KeyPress::upKey) ? 1 : k.isKeyCode (KeyPress::downKey) ? -1 : 0; double dt = k.isKeyCode (KeyPress::rightKey) ? 1 : k.isKeyCode (KeyPress::leftKey) ? -1 : 0; if (! dn && dt == 0) return false; for (auto& x : n) if (x.sel) { int z = x.n + (sh ? dn * 12 : dn); if (dn && ! sh) for (int j = 0; j < 3 && S->lockScale && ! inScale (z); ++j) z += dn; x.n = jlimit (0, 127, z); x.t = jlimit (0.0, pt()->len - .05, x.t + dt * jmax (.25, S->snap)); } return done();
    }
};
std::vector<Note> Roll::clip; Song* song = nullptr; Roll* roll = nullptr;
}
std::unique_ptr<View> makeSong() { auto s = std::make_unique<Song>(); song = s.get(); return s; }
std::unique_ptr<View> makeRoll() { auto s = std::make_unique<Roll>(); roll = s.get(); return s; }
bool rollKey (const KeyPress& k) { return roll && roll->key (k); }
bool songKey (const KeyPress& k) { return song && song->key (k); }
