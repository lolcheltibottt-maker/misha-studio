// Проверки ядра без окна: KolobeatTests <папка для WAV> <часть: sounds|fx|genres|misc|plugins|all> [плагин.vst3 ...]. Части независимы, их можно запускать одновременно.
#include "Engine.h"
#include <iostream>
using namespace juce;

static int bad = 0;
static void check (bool ok, const String& what) { std::cout << (ok ? "ok   " : "FAIL ") << what.toStdString() << std::endl; if (! ok) ++bad; }
static void saveWav (const File& f, const AudioBuffer<float>& b, double sr) { f.deleteFile(); std::unique_ptr<OutputStream> os (f.createOutputStream()); WavAudioFormat w; if (auto x = w.createWriterFor (os, AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (24))) x->writeFromAudioSampleBuffer (b, 0, b.getNumSamples()); }
struct St { float peak = 0, rms = 0; bool nan = false; };
static St stat (const AudioBuffer<float>& b, int a = 0, int n = -1) { St s; if (n < 0) n = b.getNumSamples() - a; double e = 0; for (int c = 0; c < b.getNumChannels(); ++c) for (int i = a; i < a + n; ++i) { float x = b.getSample (c, i); if (! std::isfinite (x)) s.nan = true; s.peak = jmax (s.peak, std::abs (x)); e += x * x; } s.rms = (float) std::sqrt (e / jmax (1, n * b.getNumChannels())); return s; }
static AudioBuffer<float> rend (Engine& e, const Project& P, bool song, double sr = 44100, int only = -1) { e.beginRender (sr); e.sync (P, P.patterns[0].id, only); AudioBuffer<float> b; e.render (P, P.patterns[0].id, song, only, sr, b, {}); e.endRender(); return b; }
static Project single (Channel c, int note, double len, double bpm = 120) { Project P = newProject(); c.ins = 1; P.channels = { c }; P.bpm = bpm; Note n; n.t = 0; n.l = len; n.n = note; n.v = .85f; P.patterns[0].notes[c.id] = { n }; return P; }
static double pitchOf (const AudioBuffer<float>& b, double sr, double lo, double hi) { int a = (int) (sr * .15), w = 8192; double best = -1, bl = 0; std::vector<double> r; int l0 = (int) (sr / hi), l1 = (int) (sr / lo); for (int l = l0; l <= l1; ++l) { double s = 0, e = 1e-9; for (int i = 0; i < w; ++i) { s += b.getSample (0, a + i) * b.getSample (0, a + i + l); e += b.getSample (0, a + i + l) * b.getSample (0, a + i + l); } r.push_back (s / std::sqrt (e)); } double top = 0; for (auto x : r) top = jmax (top, x); for (size_t i = 1; i + 1 < r.size() && best < 0; ++i) if (r[i] > top * .97 && r[i] >= r[i - 1] && r[i] >= r[i + 1]) { best = r[i]; bl = l0 + (double) i + .5 * (r[i - 1] - r[i + 1]) / (r[i - 1] - 2 * r[i] + r[i + 1]); } return sr / bl; }
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui; File out (argc > 1 ? String::fromUTF8 (argv[1]) : File::getCurrentWorkingDirectory().getFullPathName()); out.createDirectory(); auto eng = std::make_unique<Engine>(); auto& e = *eng;

    const String sec (argc > 2 ? argv[2] : "all"); auto want = [&] (const char* s) { return sec == "all" || sec == s; };
    if (want ("sounds")) {
    // Каждый звук слышен, без NaN и перегруза.
    for (auto& d : drumDefs()) { auto P = single (mkDrum (d.id), 60, 1); auto b = rend (e, P, false); auto s = stat (b); check (! s.nan && s.peak > .05f && s.peak < 1, "drum " + String (d.id) + " peak " + String (s.peak, 2)); }
    for (auto& p : presets()) { auto c = mkPreset (U (p.name)); auto P = single (c, c.note, 4); auto b = rend (e, P, false); auto s = stat (b); check (! s.nan && s.peak > .05f && s.peak < 1, "preset " + U (p.name) + " peak " + String (s.peak, 2) + " rms " + String (stat (b, 0, 44100).rms, 3)); }
    for (auto* n : { "Гитара", "Свист", "8-бит", "Электропиано" }) for (double sr : { 44100.0, 48000.0 }) { auto P = single (mkPreset (U (n)), 57, 8); P.channels[0].set ("lfoP", 0); P.channels[0].set ("glide", 0); auto f = pitchOf (rend (e, P, false, sr), sr, 150, 400); check (std::abs (f - 220) < 1.2, "tuning " + U (n) + " " + String (f, 2) + " Hz @" + String (sr)); }

    }
    if (want ("fx")) {
    // Каждый эффект меняет звук и остаётся в пределах.
    for (auto& t : fxTypes()) if (String (t.id) != "plugin") { auto P = single (mkPreset ("Лид-пила"_u), 60, 8); auto b0 = rend (e, P, false); P.mixer[1].fx.push_back (mkFx (t.id, String (t.id) == "eq" ? "low=6 high=-9" : "")); auto b1 = rend (e, P, false); double d = 0; for (int i = 0; i < 44100; ++i) d += std::abs (b1.getSample (0, i) - b0.getSample (0, i)); auto s = stat (b1); check (! s.nan && s.peak < 1 && d > 1, "fx " + String (t.id) + " rms " + String (stat (b0, 0, 44100).rms, 3) + " -> " + String (stat (b1, 0, 44100).rms, 3)); }

    // Точность времени: удар ровно в свою долю, с задержкой плагинов и без неё.
    { Project P = newProject(); auto c = mkDrum ("rim", 1); P.channels = { c }; P.bpm = 120; auto& s = P.patterns[0].steps[c.id]; s.assign (16, 0.f); s[4] = s[12] = 1; auto onset = [] (const AudioBuffer<float>& b, int from) { for (int i = from; i < b.getNumSamples(); ++i) if (std::abs (b.getSample (0, i)) > .02f) return i; return -1; };
      auto b = rend (e, P, false); int a1 = onset (b, 0), a2 = onset (b, 40000); check (std::abs (a1 - 22050) < 60 && a2 - a1 == 44100, "timing " + String (a1) + " " + String (a2)); P.mixer[1].fx.push_back (mkFx ("limit")); int a3 = onset (rend (e, P, false), 0); check (std::abs (a3 - a1) < 8, "latency compensation " + String (a3)); }

    }
    // Жанры: полный трек.
    if (want ("genres"))
    for (auto& g : genres()) { auto P = generateBeat (g.id, 42); auto t0 = Time::getMillisecondCounterHiRes(); auto b = rend (e, P, true); double ms = Time::getMillisecondCounterHiRes() - t0, sec = b.getNumSamples() / 44100.0; auto s = stat (b); check (! s.nan && s.peak > .4f && s.peak < 1, "genre " + String (g.id) + " peak " + String (s.peak, 2) + " rms " + String (s.rms, 3) + " " + String (sec, 0) + " s in " + String (ms / 1000, 2) + " s"); saveWav (out.getChildFile (String (g.id) + ".wav"), b, 44100);
        String err; Project Q; auto txt = JSON::toString (P.toVar (true)); check (Project::fromVar (JSON::parse (txt), Q, err) && JSON::toString (Q.toVar (true)).length() == txt.length(), "roundtrip " + String (g.id)); for (auto* part : { "beat", "bass", "chords", "lead" }) check (Q.pat (rerollPart (Q, part, 7)) != nullptr, String ("reroll ") + part);
        MemoryBlock m = projectToMidi (P); MemoryInputStream mi (m, false); std::vector<Note> ns; bool mk = midiToNotes (mi, ns); check (mk && ns.size() > 20, "midi " + String ((int) ns.size())); }

    if (want ("misc")) {
    // Испорченные файлы.
    for (auto* t : { "", "{}", "[]", "{\"channels\":5,\"patterns\":[]}", "{\"channels\":[{\"type\":\"x\",\"ins\":99,\"p\":{\"cut\":1e99}}],\"patterns\":[{\"len\":-5}],\"clips\":[{\"kind\":\"pat\",\"tr\":999,\"t\":-4}],\"mixer\":[1,2],\"loop\":[9]}" }) { Project Q; String err; bool ok = Project::fromVar (JSON::parse (String (t)), Q, err); if (ok) { auto b = rend (e, Q, true); check (! stat (b).nan, "evil file played"); } else check (err.isNotEmpty(), "evil file refused"); }

    // Сэмпл: сохранение, растягивание, звуковой клип.
    { AudioBuffer<float> b (1, 44100); for (int i = 0; i < 44100; ++i) b.setSample (0, i, .5f * std::sin (MathConstants<float>::twoPi * 330 * (float) i / 44100)); auto* s = samples().add ("t", std::move (b), 44100); auto txt = samples().toBase64 (*s); auto* q = samples().fromBase64 ("other", "t", txt); check (q && q->buf.getNumSamples() == 44100, "sample base64");
      auto st = stretchAudio (s->buf, 44100, 1.5, 0); AudioBuffer<float> w (2, st.getNumSamples()); w.copyFrom (0, 0, st, 0, 0, st.getNumSamples()); check (std::abs (st.getNumSamples() - 66150) < 3 && std::abs (pitchOf (w, 44100, 200, 500) - 330) < 2, "stretch keeps pitch " + String (pitchOf (w, 44100, 200, 500), 1));
      auto up = stretchAudio (s->buf, 44100, 1, 12); w.setSize (2, up.getNumSamples()); w.copyFrom (0, 0, up, 0, 0, up.getNumSamples()); check (std::abs (up.getNumSamples() - 44100) < 5 && std::abs (pitchOf (w, 44100, 500, 900) - 660) < 4, "pitch shift " + String (pitchOf (w, 44100, 500, 900), 1));
      Project P = newProject(); Clip c; c.id = "c"; c.kind = "audio"; c.ref = s->id; c.t = 16; c.len = 4; P.clips = { c }; auto r = rend (e, P, true); check (stat (r, 0, 80000).peak < .001f && stat (r, 90000, 10000).peak > .2f && stat (r, 112000, 5000).peak < .001f, "audio clip placement"); }

    // Автоматизация громкости канала.
    { auto P = single (mkPreset ("Орган"_u), 60, 16); AutoClip a; a.id = "a"; a.target = "vol:1"; a.pts = { { 0.f, 1.f }, { 1.f, 0.f } }; P.autos = { a }; Clip c; c.id = "1"; c.ref = P.patterns[0].id; Clip d; d.id = "2"; d.tr = 1; d.kind = "auto"; d.ref = "a"; P.clips = { c, d }; auto b = rend (e, P, true); check (stat (b, 4000, 8000).rms > 8 * stat (b, 78000, 8000).rms, "automation"); }

    // Живая игра кусками разного размера.
    { auto P = generateBeat ("house", 3); e.song = true; e.sync (P, P.patterns[0].id); e.play (0); AudioBuffer<float> b (2, 2000); Random r (1); St all; for (int i = 0; i < 1500; ++i) { int n = 1 + r.nextInt (1500); if (i % 50 == 7) { e.noteOn (P.channels[0].id, 60, .8f); P.bpm = 90 + r.nextInt (80); e.sync (P, P.patterns[0].id); } if (i % 200 == 9) e.seek (r.nextInt (300)); e.process (b.getArrayOfWritePointers(), 2, n); auto s = stat (b, 0, n); all.nan |= s.nan; all.peak = jmax (all.peak, s.peak); } e.stop(); for (int i = 0; i < 400; ++i) e.process (b.getArrayOfWritePointers(), 2, 1000); check (! all.nan && all.peak > .3f && all.peak <= 1 && stat (b, 0, 1000).peak < .001f, "live peak " + String (all.peak, 2)); }

    }
    // Плагины.
    for (int i = 3; i < argc; ++i)
    {
        String path = String::fromUTF8 (argv[i]); auto& hub = pluginHub(); OwnedArray<PluginDescription> found; for (auto* f : hub.fm.getFormats()) if (f->fileMightContainThisPluginType (path)) f->findAllTypesForFile (found, path); check (! found.isEmpty(), "plugin scan " + File (path).getFileName());
        for (auto* d : found)
        {
            const bool inst = d->isInstrument; Project P; if (inst) { P = single (mkChannel ("plugin"), 60, 8); P.channels[0].plug.xml = hub.xmlFor (*d); } else { P = single (mkPreset ("Лид-пила"_u), 60, 8); auto f = mkFx ("plugin"); f.plug.xml = hub.xmlFor (*d); P.mixer[1].fx.push_back (f); }
            auto id = inst ? P.channels[0].id : P.mixer[1].fx[0].id; e.sync (P, P.patterns[0].id); for (int k = 0; k < 300 && ! (e.plugin (id)->live || e.plugin (id)->error.isNotEmpty()); ++k) pump (50); auto* n = e.plugin (id); check (n && n->live, "plugin loads " + d->name + " " + n->error); if (! n->live) continue;
            auto b = rend (e, P, false); auto s = stat (b); check (! s.nan && s.peak > .01f, "plugin sound " + d->name + " peak " + String (s.peak, 2) + " latency " + String (n->latency()) + " params " + String (n->inst->getParameters().size()));
            // Состояние: меняем ручку, сохраняем, загружаем в чистый движок.
            auto& ps = n->inst->getParameters(); if (ps.size() > 0) { ps[0]->setValueNotifyingHost (.37f); pump (100); rend (e, P, false); e.storeStates (P); float want = ps[0]->getValue(); auto e2 = std::make_unique<Engine>(); Project Q; String er; Project::fromVar (JSON::parse (JSON::toString (P.toVar (true))), Q, er); e2->sync (Q, Q.patterns[0].id); for (int k = 0; k < 300 && ! e2->plugin (id)->live; ++k) pump (50); auto got = e2->plugin (id)->live ? e2->plugin (id)->inst->getParameters()[0]->getValue() : -1; check (std::abs (got - want) < .01f, "plugin state " + String (want, 3) + " -> " + String (got, 3)); e2.reset(); }
            n->openEditor(); pump (400); check (n->editorOpen(), "plugin window"); n->closeEditor(); pump (100);
        }
    }
    eng.reset(); std::cout << (bad ? "FAILED: " + std::to_string (bad) : std::string ("ALL OK")) << std::endl; return bad ? 1 : 0;
}
