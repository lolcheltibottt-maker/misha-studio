#include "Ui.h"
using namespace juce;
Studio* S = nullptr;

Studio::Studio()
{
    S = this; dataDir = File::getSpecialLocation (File::userApplicationDataDirectory);
   #if JUCE_MAC
    dataDir = dataDir.getChildFile ("Application Support");
   #endif
    dataDir = dataDir.getChildFile ("Kolobeat"); if (auto t = SystemStats::getEnvironmentVariable ("KOLOBEAT_DATA", {}); t.isNotEmpty()) dataDir = File (t); dataDir.createDirectory();
    PropertiesFile::Options o; o.applicationName = "settings"; o.filenameSuffix = ".xml"; prefs = std::make_unique<PropertiesFile> (dataDir.getChildFile ("settings.xml"), o); pluginHub().init (dataDir);
    eng = std::make_unique<Engine>(); eng->onNeedSync = [this] { touch(); if (refresh) refresh(); }; P = newProject(); curPat = P.patterns[0].id; curCh = P.channels[0].id;
}
Studio::~Studio() { dev.removeAudioCallback (eng.get()); dev.closeAudioDevice(); eng.reset(); S = nullptr; }

static std::atomic<bool> rendering { false };
void Studio::touch()
{
    if (rendering) return; if (! P.pat (curPat)) curPat = P.patterns[0].id; if (! P.ch (curCh)) curCh = P.channels.empty() ? String() : P.channels[0].id;
    eng->sync (P, curPat); int k = -1; for (size_t i = 0; i < P.channels.size(); ++i) if (P.channels[i].id == curCh) k = (int) i; eng->midiTarget = k;
}
void Studio::commit()
{
    touch(); auto s = JSON::toString (P.toVar (false), true); if (s != lastSnap) { if (lastSnap.isNotEmpty()) undoS.push_back (lastSnap); if (undoS.size() > 200) undoS.erase (undoS.begin()); redoS.clear(); lastSnap = s; dirty = true; } if (refresh) refresh();
}
void Studio::restore (const String& s) { Project Q; String e; if (Project::fromVar (JSON::parse (s), Q, e)) { P = Q; lastSnap = s; dirty = true; touch(); if (refresh) refresh(); } }
void Studio::undo() { if (undoS.empty()) { toast ("Отменять больше нечего"_u); return; } redoS.push_back (lastSnap); auto s = undoS.back(); undoS.pop_back(); restore (s); }
void Studio::redo() { if (redoS.empty()) { toast ("Возвращать больше нечего"_u); return; } undoS.push_back (lastSnap); auto s = redoS.back(); redoS.pop_back(); restore (s); }
void Studio::setProject (Project N, const File& f)
{
    stop(); Project none; none.mixer = P.mixer; for (auto& m : none.mixer) m.fx.clear(); none.tracks = P.tracks; none.patterns.push_back (mkPattern ("x")); eng->sync (none, {}); eng->forget();
    P = std::move (N); file = f; curPat = P.patterns[0].id; curCh = P.channels.empty() ? String() : P.channels[0].id; brush.clear(); curIns = 1; undoS.clear(); redoS.clear(); eng->posNow = 0; eng->seek (0); touch(); lastSnap = JSON::toString (P.toVar (false), true); dirty = false; if (refresh) refresh();
}
void Studio::toast (const String& t) { toastText = t; toastAt = Time::getMillisecondCounter(); if (onToast) onToast(); }
void Studio::play() { if (rendering) return; double p = eng->posNow; eng->play (p); }
void Studio::stop() { eng->stop(); if (recOn.size()) recOn.clear(); }
void Studio::setSong (bool s) { if (eng->song == s) return; eng->song = s; eng->seek (0); if (refresh) refresh(); }

String Studio::serialize()
{
    eng->storeStates (P); auto v = P.toVar (true); auto* o = new DynamicObject(); std::set<String> used; for (auto& c : P.channels) used.insert (c.smp); for (auto& c : P.clips) if (c.kind == "audio") used.insert (c.ref);
    for (auto& i : samples().items) if (used.count (i.first)) { auto* q = new DynamicObject(); q->setProperty ("name", i.second->name); q->setProperty ("wav", samples().toBase64 (*i.second)); o->setProperty (Identifier ("_" + i.first), var (q)); }
    v.getDynamicObject()->setProperty ("samples", var (o)); return JSON::toString (v, true);
}
bool Studio::openText (const String& t, const File& f)
{
    var v; if (JSON::parse (t, v).failed()) { toast ("Файл не открылся: это не проект Misha Studio"_u); return false; } Project N; String e; if (! Project::fromVar (v, N, e)) { toast ("Файл не открылся: "_u + e); return false; }
    if (auto* o = v["samples"].getDynamicObject()) for (auto& i : o->getProperties()) { auto id = i.name.toString(); if (id.startsWith ("_")) id = id.substring (1); if (! samples().fromBase64 (id, i.value["name"].toString(), i.value["wav"].toString())) toast ("Не удалось прочитать один из сэмплов"_u); }
    setProject (N, f); return true;
}
void Studio::autosave (bool withPlugins) { ignoreUnused (withPlugins); if (rendering) return; dataDir.getChildFile ("last.kolobeat").replaceWithText (serialize()); prefs->setValue ("lastFile", file.getFullPathName()); prefs->saveIfNeeded(); }
static std::unique_ptr<FileChooser> chooser;
static void chooseSave (const String& title, const String& name, const String& pat, std::function<void (File)> fn)
{
    auto dir = File (S->prefs->getValue ("dir", File::getSpecialLocation (File::userMusicDirectory).getFullPathName())); chooser = std::make_unique<FileChooser> (title, dir.getChildFile (File::createLegalFileName (name)), pat);
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [fn] (const FileChooser& c) { auto f = c.getResult(); if (f == File()) return; S->prefs->setValue ("dir", f.getParentDirectory().getFullPathName()); fn (f); });
}
static void chooseOpen (const String& title, const String& pat, std::function<void (File)> fn)
{
    chooser = std::make_unique<FileChooser> (title, File (S->prefs->getValue ("dir", File::getSpecialLocation (File::userMusicDirectory).getFullPathName())), pat);
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [fn] (const FileChooser& c) { auto f = c.getResult(); if (f == File()) return; S->prefs->setValue ("dir", f.getParentDirectory().getFullPathName()); fn (f); });
}
void Studio::saveAs (bool ask)
{
    auto w = [this] (File f) { f = f.withFileExtension ("kolobeat"); if (f.replaceWithText (serialize())) { file = f; dirty = false; if (P.name == "Новый трек"_u) P.name = f.getFileNameWithoutExtension(); toast ("Сохранено: "_u + f.getFileName()); if (refresh) refresh(); } else toast ("Не удалось записать файл. Проверь место на диске и права на папку"_u); };
    if (! ask && file != File()) w (file); else chooseSave ("Сохранить трек"_u, P.name + ".kolobeat", "*.kolobeat", w);
}
void Studio::open() { auto go = [this] { chooseOpen ("Открыть трек"_u, "*.kolobeat;*.json", [this] (File f) { openFile (f); }); }; if (dirty) confirm ("Открыть другой трек?"_u, "Изменения в текущем треке не сохранены в файл."_u, "Открыть"_u, go); else go(); }
void Studio::openFile (const File& f) { if (openText (f.loadFileAsString(), f)) { setSong (! P.clips.empty()); toast ("Открыт трек «"_u + P.name + "»"_u); } }

void Studio::selectChannel (const String& id) { curCh = id; inspIns = false; if (auto* c = ch()) curIns = c->ins; touch(); if (refresh) refresh(); }
int Studio::freeInsert() const { for (int i = 1; i <= kInserts; ++i) { bool u = false; for (auto& c : P.channels) u |= c.ins == i; if (! u && P.mixer[(size_t) i].fx.empty()) return i; } return 1; }
Channel& Studio::addChannel (Channel c) { if (P.channels.size() >= 120) { toast ("Слишком много инструментов в одном треке"_u); return P.channels.back(); } P.mixer[(size_t) c.ins].name = c.name; P.channels.push_back (c); curCh = c.id; curIns = c.ins; inspIns = false; commit(); return P.channels.back(); }
void Studio::addPluginChannel (const PluginDescription& d) { auto c = mkChannel ("plugin"); c.name = d.name; c.plug.xml = pluginHub().xmlFor (d); c.ins = freeInsert(); c.color = paletteColour ((int) P.channels.size()); addChannel (c); toast ("Загружаю "_u + d.name); openPlugin (c.id); }
void Studio::addPluginFx (int ins, const PluginDescription& d) { auto f = mkFx ("plugin"); f.plug.xml = pluginHub().xmlFor (d); P.mixer[(size_t) ins].fx.push_back (f); curIns = ins; inspIns = true; commit(); openPlugin (f.id); }
void Studio::openPlugin (const String& id)
{
    auto* n = eng->plugin (id); if (! n) return; if (n->live) { n->openEditor(); ++pluginsOpened; return; } if (n->error.isNotEmpty()) { toast ("Плагин не загрузился: "_u + n->error); return; }
    static int tries = 0; if (++tries > 100) { tries = 0; return; } Timer::callAfterDelay (150, [id] { if (! S) return; auto* q = S->eng->plugin (id); if (! q) { tries = 0; return; } if (q->live || q->error.isNotEmpty()) tries = 0; S->openPlugin (id); });
}
String Studio::targetName (const String& t)
{
    auto a = StringArray::fromTokens (t, ":", ""); int k = StringArray { "vol", "pan", "cut", "hp" }.indexOf (a[0]); if (k >= 0) { static const char* n[] { "Громкость", "Панорама", "Срез верха", "Срез низа" }; return U (n[k]) + ": " + P.mixer[(size_t) jlimit (0, kInserts, a[1].getIntValue())].name; }
    int i = a[2].getIntValue(); String own, par; if (auto* n = eng->plugin (a[1])) { own = n->desc.name; if (n->live && i < n->inst->getParameters().size()) par = n->inst->getParameters()[i]->getName (40); }
    else if (auto* c = P.ch (a[1])) { own = c->name; auto& d = *findInst (c->type); if (i < (int) d.params.size()) par = U (d.params[(size_t) i].name); } else if (auto* f = P.fx (a[1])) { auto& d = *findFx (f->type); own = U (d.name); if (i < (int) d.params.size()) par = U (d.params[(size_t) i].name); } return own + ": " + par;
}
void Studio::automate (const String& target, const String& name, float v)
{
    AutoClip a; a.id = newId(); a.name = name.isEmpty() ? targetName (target) : name; a.target = target; a.pts = { { 0.f, v }, { 1.f, v } }; P.autos.push_back (a); int len = jmax (64, P.songLen()); if (P.loopB > P.loopA) len = P.loopB - P.loopA;
    int tr = kTracks - 1; for (int t = 0; t < kTracks; ++t) { bool u = false; for (auto& c : P.clips) u |= c.tr == t; if (! u) { tr = t; break; } } Clip c; c.id = newId(); c.kind = "auto"; c.ref = a.id; c.tr = tr; c.t = P.loopB > P.loopA ? P.loopA : 0; c.len = len; P.clips.push_back (c); P.tracks[(size_t) tr].name = a.name.substring (0, 24);
    commit(); setTab (tSong); setSong (true); toast ("Готово: рисуй кривую «"_u + a.name + "» в плейлисте. Двойной щелчок ставит точку"_u);
}

//==============================================================================  Запись
std::vector<Note>& notesOf (Pattern& p, const Channel& c) { auto& n = p.notes[c.id]; if (n.empty() && p.hasSteps (c.id)) { auto& s = p.steps[c.id]; for (size_t i = 0; i < s.size(); ++i) if (s[i] > 0) { Note x; x.t = (double) i; x.l = 1; x.n = c.note; x.v = s[i]; n.push_back (x); } p.steps.erase (c.id); } return n; }
void Studio::takeNotes()
{
    bool any = false; for (auto& e : eng->takeRecorded())
    {
        auto key = e.ch + ":" + String (e.note); if (e.on) { recOn[key] = { e.pos, e.vel }; continue; } auto i = recOn.find (key); if (i == recOn.end()) continue; auto* c = P.ch (e.ch); auto* p = pat(); if (! c || ! p || eng->song) { recOn.erase (i); continue; }
        double q = snap > .2 ? snap : .5, t = std::round (i->second.first / q) * q, l = e.pos - i->second.first; if (l < 0) l += p->len; if (t >= p->len) t = 0; Note n; n.t = t; n.l = jmax (.25, l); n.n = e.note; n.v = jmax (.1f, i->second.second); notesOf (*p, *c).push_back (n); recOn.erase (i); any = true;
    }
    if (any) commit();
}
void Studio::recordMic (bool on)
{
    if (on == micOn) return;
    if (! on)
    {
        micOn = false; double from = eng->stopAudioRecord(); stop(); String e; auto* s = samples().load (micFile, e); micFile.deleteFile(); if (! s || from < 0) { toast ("Микрофон молчал: записи нет"_u); return; }
        const double sd = 15 / P.bpm, lat = (eng->inputLatency + eng->outputLatency) / eng->sampleRate(), at = from - lat / sd; int t0 = jmax (0, (int) std::floor (at)); int shift = roundToInt ((at - t0) * sd * s->sr); const int len = s->buf.getNumSamples(); if (len + shift < 200) return;
        AudioBuffer<float> b (2, len + shift); b.clear(); for (int c = 0; c < 2; ++c) b.copyFrom (c, jmax (0, shift), s->buf, jmin (c, s->buf.getNumChannels() - 1), jmax (0, -shift), len - jmax (0, -shift)); auto* z = samples().add ("Запись "_u + Time::getCurrentTime().toString (false, true, false), std::move (b), s->sr);
        int tr = kTracks - 1; for (int t = 0; t < kTracks; ++t) { bool u = false; for (auto& c : P.clips) u |= c.tr == t; if (! u) { tr = t; break; } } Clip c; c.id = newId(); c.kind = "audio"; c.ref = z->id; c.tr = tr; c.t = t0; c.len = jmax (1, (int) std::ceil (z->seconds() / sd)); P.clips.push_back (c); P.tracks[(size_t) tr].name = "Голос"_u; commit(); setTab (tSong); toast ("Запись легла на дорожку "_u + String (tr + 1)); return;
    }
    RuntimePermissions::request (RuntimePermissions::recordAudio, [this] (bool ok)
    {
        if (! ok) { toast ("Нет доступа к микрофону. Разреши его в настройках системы"_u); return; }
        auto s = dev.getAudioDeviceSetup(); auto* cur = dev.getCurrentAudioDevice(); if (! cur || cur->getActiveInputChannels().isZero()) { if (s.inputDeviceName.isEmpty()) if (auto* t = dev.getCurrentDeviceTypeObject()) s.inputDeviceName = t->getDeviceNames (true)[jmax (0, t->getDefaultDeviceIndex (true))]; s.useDefaultInputChannels = false; s.inputChannels.setRange (0, 2, true); auto err = dev.setAudioDeviceSetup (s, true); cur = dev.getCurrentAudioDevice(); if (err.isNotEmpty() || ! cur || cur->getActiveInputChannels().isZero()) { toast ("Микрофон не открылся. Выбери его в «Файл → Настройки звука»"_u); return; } }
        micFile = dataDir.getChildFile ("mic.wav"); micFile.deleteFile(); eng->song = true; if (! playing()) eng->play (eng->posNow); micOn = eng->startAudioRecord (micFile); toast (micOn ? "Пишу с микрофона. Нажми стоп, когда закончишь. Лучше в наушниках"_u : "Не удалось начать запись"_u);
    });
}

//==============================================================================  Импорт и экспорт
void Studio::dropFile (const File& f, int track, int step)
{
    auto x = f.getFileExtension().toLowerCase(); if (x == ".kolobeat" || x == ".json") { openFile (f); return; }
    if (x == ".mid" || x == ".midi") { FileInputStream in (f); std::vector<Note> n; if (! in.openedOk() || ! midiToNotes (in, n) || n.empty()) { toast ("В этом MIDI нет нот"_u); return; } double e = 0; for (auto& q : n) e = jmax (e, q.t + q.l); auto p = mkPattern (f.getFileNameWithoutExtension(), jlimit (16, kMaxPatLen, ((int) std::ceil (e) + 15) / 16 * 16), (int) P.patterns.size()); auto* c = ch(); if (! c) return; for (auto& q : n) if (q.t < p.len) p.notes[c->id].push_back (q); P.patterns.push_back (p); curPat = p.id; commit(); setTab (tRoll); toast ("MIDI загружен в паттерн «"_u + p.name + "»"_u); return; }
    String e; auto* s = samples().load (f, e); if (! s) { toast (e); return; }
    if (track >= 0) { Clip c; c.id = newId(); c.kind = "audio"; c.ref = s->id; c.tr = track; c.t = jmax (0, step); c.len = jmax (1, (int) std::ceil (s->seconds() / (15 / P.bpm))); P.clips.push_back (c); commit(); }
    else { auto c = mkChannel ("sample"); c.name = s->name; c.smp = s->id; c.ins = freeInsert(); c.color = paletteColour ((int) P.channels.size()); addChannel (c); eng->noteOn (c.id, 60, .8f); }
}
void Studio::importAudio() { chooseOpen ("Загрузить звук или MIDI"_u, "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3;*.m4a;*.mid;*.midi", [this] (File f) { dropFile (f, -1, 0); }); }
void Studio::exportMidi() { if (P.clips.empty()) { toast ("Плейлист пуст: сначала собери трек из паттернов"_u); return; } chooseSave ("Экспорт MIDI"_u, P.name + ".mid", "*.mid", [this] (File f) { auto m = projectToMidi (P); toast (f.replaceWithData (m.getData(), m.getSize()) ? "MIDI сохранён"_u : "Не удалось записать файл"_u); }); }
namespace
{
struct ExportBox : Component, Thread
{
    struct Job { int only; File f; }; std::vector<Job> jobs; size_t at = 0; int kind; double sr; bool song; std::atomic<float> prog { 0 }; double bar = 0; ProgressBar pb { bar }; Btn stopB { "Отмена"_u, "Прервать экспорт"_u }; AudioBuffer<float> buf; bool fail = false;
    ExportBox (std::vector<Job> j, int k) : Thread ("export"), jobs (std::move (j)), kind (k) { sr = 44100; song = ! S->P.clips.empty(); addAndMakeVisible (pb); addAndMakeVisible (stopB); pb.setColour (ProgressBar::foregroundColourId, col::gold); pb.setColour (ProgressBar::backgroundColourId, col::dark); stopB.onClick = [this] { signalThreadShouldExit(); }; Component::SafePointer<ExportBox> me (this); MessageManager::callAsync ([me] { if (me) me->next(); }); }
    ~ExportBox() override { stopThread (20000); }
    void resized() override { auto r = getLocalBounds(); pb.setBounds (r.removeFromTop (34)); r.removeFromTop (14); stopB.setBounds (r.removeFromTop (38).removeFromLeft (130)); }
    void next()
    {
        if (at == 0) { S->stop(); rendering = true; S->eng->beginRender (sr); } if (at >= jobs.size() || fail) { finish(); return; } if (threadShouldExit()) { finish (true); return; }
        S->eng->sync (S->P, S->curPat, jobs[at].only); startThread();
    }
    void run() override { bool ok = S->eng->render (S->P, S->curPat, song, jobs[at].only, sr, buf, [this] (float p) { prog = p; bar = ((double) at + p) / (double) jobs.size(); return ! threadShouldExit(); }); if (ok) fail = ! write (jobs[at].f); bool stopIt = ! ok; Component::SafePointer<ExportBox> me (this); MessageManager::callAsync ([me, stopIt] { if (! me) return; me->waitForThreadToExit (5000); if (stopIt) { me->finish (true); return; } ++me->at; me->next(); }); }
    bool write (const File& f)
    {
        if (jobs.size() > 1 && buf.getMagnitude (0, buf.getNumSamples()) < .0005f) return true; f.deleteFile(); std::unique_ptr<OutputStream> os (f.createOutputStream()); if (! os) return false; std::unique_ptr<AudioFormat> af; if (kind == 2) af = std::make_unique<FlacAudioFormat>(); else if (kind == 4) af = std::make_unique<OggVorbisAudioFormat>(); else af = std::make_unique<WavAudioFormat>();
        auto w = af->createWriterFor (os, AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (2).withBitsPerSample (kind == 0 || kind == 4 ? 16 : 24).withQualityOptionIndex (kind == 4 ? 8 : 0)); if (! w || ! w->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples())) return false; w.reset(); // flush() у FLAC и OGG всегда отвечает «нет», поэтому проверяем сам файл
        std::unique_ptr<AudioFormatReader> r (audioFormats().createReaderFor (f)); return r && (kind == 4 ? r->lengthInSamples > 0 : r->lengthInSamples == buf.getNumSamples());
    }
    void finish (bool cancelled = false)
    {
        S->eng->endRender(); rendering = false; S->touch(); auto f = jobs[0].f; bool many = jobs.size() > 1, bad = fail; if (! bad && ! cancelled) S->exported = true; MessageManager::callAsync ([=] { closeSheet(); S->toast (cancelled ? "Экспорт отменён"_u : bad ? "Не удалось записать файл. Проверь место на диске и права на папку"_u : many ? "Дорожки сохранены в папку "_u + f.getParentDirectory().getFileName() : "Испеклось: "_u + f.getFileName()); if (! cancelled && ! bad) if (! SystemStats::getEnvironmentVariable ("KOLOBEAT_DATA", {}).isNotEmpty()) f.revealToUser(); });
    }
};
}
void Studio::exportAudio (int kind)
{
    static const char* ext[] { "wav", "wav", "flac", "wav", "ogg" }; const String x (ext[kind]);
    chooseSave (kind == 3 ? "Экспорт дорожек: выбери общее имя"_u : "Экспорт трека"_u, P.name + "." + x, "*." + x, [this, kind] (File f) { exportTo (kind, f); });
}
void Studio::exportTo (int kind, File f)
{
    static const char* ext[] { "wav", "wav", "flac", "wav", "ogg" }; const String x (ext[kind]);
    {
        std::vector<ExportBox::Job> j; f = f.withFileExtension (x); if (kind != 3) j.push_back ({ -1, f });
        else { auto dir = f.getParentDirectory().getChildFile (f.getFileNameWithoutExtension() + " дорожки"_u); dir.createDirectory(); std::set<int> used; for (auto& c : P.channels) used.insert (c.ins); for (auto& c : P.clips) if (c.kind == "audio") used.insert (P.tracks[(size_t) c.tr].ins); for (int i : used) if (i) j.push_back ({ i, dir.getChildFile (File::createLegalFileName (String (i).paddedLeft ('0', 2) + " " + P.mixer[(size_t) i].name + ".wav")) }); if (j.empty()) return; }
        showSheet (std::make_unique<Sheet> ("Выпекаю"_u, "Считаю трек без пауз и щелчков, вместе со всеми плагинами."_u, std::make_unique<ExportBox> (std::move (j), kind), 460, 250));
    }
}

//==============================================================================  Внешний вид
static Typeface::Ptr golos() { static auto t = Typeface::createSystemTypefaceFor (BinaryData::golos_ttf, BinaryData::golos_ttfSize); return t; }
static Typeface::Ptr unb() { static auto t = Typeface::createSystemTypefaceFor (BinaryData::unbounded_ttf, BinaryData::unbounded_ttfSize); return t; }
static Typeface::Ptr weight (Typeface::Ptr base, int w) { static std::map<std::pair<Typeface*, int>, Typeface::Ptr> m; auto& t = m[{ base.get(), w }]; if (! t) { const FontVariableSetting v[] { { "wght", (float) w } }; t = base->cloneWithVariableSettings (v); if (! t) t = base; } return t; }
Font uiFont (float s, int w) { return Font (FontOptions (weight (golos(), w)).withHeight (s * 1.2f)); }
Font headFont (float s) { return Font (FontOptions (weight (unb(), 700)).withHeight (s * 1.24f)); }
String lower (const String& s) { String o; for (auto p = s.getCharPointer(); ! p.isEmpty(); ++p) { auto c = *p; if (c >= 0x410 && c <= 0x42f) c += 0x20; else if (c == 0x401) c = 0x451; else c = CharacterFunctions::toLowerCase (c); o << c; } return o; }
void drawText (Graphics& g, const String& t, Rectangle<int> r, float size, Colour c, Justification j, int w) { g.setColour (c); g.setFont (uiFont (size, w)); g.drawText (t, r, j, true); }
Drawable* logo() { static std::unique_ptr<DrawableImage> d; if (! d) { auto im = ImageFileFormat::loadFrom (BinaryData::icon_png, BinaryData::icon_pngSize); d = std::make_unique<DrawableImage>(); d->setImage (im.getClippedImage (im.getBounds().reduced (im.getWidth() * 100 / 1024)).rescaled (206, 206, Graphics::highResamplingQuality)); } return d.get(); }
Path iconPath (const String& n)
{
    static const std::map<String, const char*> m { { "play", "M6 4l14 8-14 8z" }, { "pause", "M6 4h4v16h-4zM14 4h4v16h-4z" }, { "stop", "M6 6h12v12h-12z" }, { "rec", "M12 5a7 7 0 1 0 .01 0z" }, { "undo", "M9 14L4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3" }, { "redo", "M15 14l5-5-5-5M20 9h-10a6 6 0 0 0 0 12h3" }, { "x", "M6 6l12 12M18 6L6 18" }, { "plus", "M12 5v14M5 12h14" }, { "up", "M6 15l6-6 6 6" }, { "mic", "M12 3a3 3 0 0 0-3 3v5a3 3 0 0 0 6 0V6a3 3 0 0 0-3-3zM5 11a7 7 0 0 0 14 0M12 18v3" }, { "met", "M8 3h8l3 18H5zM12 15l5-10" }, { "plug", "M9 3v5M15 3v5M6 8h12v4a6 6 0 0 1-12 0zM12 18v4" }, { "open", "M14 4h6v6M20 4l-9 9M18 14v6H4V6h6" }, { "pen", "M4 20l1-5L16 4l4 4L9 19z" }, { "sel", "M4 4h4M12 4h4M20 4v4M20 12v4M20 20h-4M12 20h-4M4 20v-4M4 12v-4" }, { "era", "M8 20h12M5 15l9-10 6 5-9 10H8z" }, { "cut", "M6 4l12 14M18 4L6 18M6 18a2 2 0 1 0 .01 0M18 18a2 2 0 1 0 .01 0" }, { "learn", "M3 9l9-5 9 5-9 5zM7 12v5c3 2 7 2 10 0v-5" }, { "zames", "M4 11h16a8 8 0 0 1-16 0zM9 7c0-2 2-2 2-4M14 7c0-2 2-2 2-4" } };
    auto i = m.find (n); return i == m.end() ? Path() : Drawable::parseSVGPath (i->second);
}
int latinKey (const KeyPress& k)
{
    int c = k.getKeyCode(); if (c < 128) return CharacterFunctions::toUpperCase ((juce_wchar) c); static const String ru ("йцукенгшщзхъфывапролджэячсмитьбю"_u), en ("QWERTYUIOP[]ASDFGHJKL;'ZXCVBNM,."); int i = ru.indexOfChar (lower (String::charToString ((juce_wchar) c))[0]); return i >= 0 ? (int) en[i] : c;
}
Look::Look()
{
    using namespace col; setColour (ResizableWindow::backgroundColourId, bg); setColour (DocumentWindow::textColourId, ink); setColour (PopupMenu::backgroundColourId, pan2); setColour (PopupMenu::textColourId, ink); setColour (PopupMenu::headerTextColourId, mut); setColour (PopupMenu::highlightedBackgroundColourId, gold); setColour (PopupMenu::highlightedTextColourId, bg);
    setColour (TextEditor::backgroundColourId, dark); setColour (TextEditor::textColourId, ink); setColour (TextEditor::outlineColourId, line); setColour (TextEditor::focusedOutlineColourId, teal); setColour (TextEditor::highlightColourId, gold.withAlpha (.4f)); setColour (CaretComponent::caretColourId, gold); setColour (AlertWindow::backgroundColourId, pan); setColour (AlertWindow::textColourId, ink); setColour (AlertWindow::outlineColourId, line);
    setColour (TextButton::buttonColourId, pan2); setColour (TextButton::textColourOffId, ink); setColour (TextButton::textColourOnId, bg); setColour (TextButton::buttonOnColourId, gold); setColour (ComboBox::backgroundColourId, dark); setColour (ComboBox::textColourId, ink); setColour (ComboBox::outlineColourId, line); setColour (ComboBox::arrowColourId, mut); setColour (Label::textColourId, ink); setColour (ListBox::backgroundColourId, dark); setColour (ListBox::textColourId, ink); setColour (ToggleButton::textColourId, ink); setColour (ToggleButton::tickColourId, gold); setColour (ToggleButton::tickDisabledColourId, mut); setColour (Slider::thumbColourId, gold); setColour (Slider::trackColourId, rasp); setColour (Slider::backgroundColourId, dark); setColour (Slider::textBoxTextColourId, ink); setColour (Slider::textBoxOutlineColourId, line);
}
Typeface::Ptr Look::getTypefaceForFont (const Font& f) { return f.getTypefaceName() == Font::getDefaultSansSerifFontName() ? golos() : LookAndFeel_V4::getTypefaceForFont (f); }
void Look::drawPopupMenuBackground (Graphics& g, int w, int h) { g.fillAll (col::pan2); g.setColour (col::line); g.drawRect (0, 0, w, h); }
void Look::drawScrollbar (Graphics& g, ScrollBar&, int x, int y, int w, int h, bool v, int p, int s, bool over, bool down) { if (s <= 0) return; auto r = v ? Rectangle<int> (x, p, w, s) : Rectangle<int> (p, y, s, h); g.setColour (over || down ? col::gold : Colour (0xff7a4d61)); g.fillRoundedRectangle (r.toFloat().reduced (2), 3); }
void Look::drawButtonBackground (Graphics& g, Button& b, const Colour& c, bool over, bool) { g.setColour (over ? c.brighter (.15f) : c); g.fillRoundedRectangle (b.getLocalBounds().toFloat(), 9); }

void Btn::paintButton (Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat(); const bool on = getToggleState(); Colour b = kind == hot ? col::gold : kind == learn ? col::teal : kind == round ? col::rasp : col::pan2, t = kind == hot ? col::bg : kind == learn ? Colour (0xff0d2a28) : kind == round ? Colour (0xff2b0e18) : col::ink; if (on) { b = onCol; t = col::bg; }
    if (over) b = b.brighter (.16f); if (down) b = b.darker (.12f); if (! isEnabled()) { b = b.withAlpha (.4f); t = t.withAlpha (.45f); } g.setColour (b); if (kind == round) g.fillEllipse (r.reduced (1)); else if (kind != flat || over || on) g.fillRoundedRectangle (r, 9);
    if (icon.isNotEmpty()) { auto p = iconPath (icon); const float q = kind == round ? 20.f : 17.f; auto box = getButtonText().isEmpty() ? r.withSizeKeepingCentre (q, q) : Rectangle<float> (10, r.getCentreY() - q / 2, q, q); p.applyTransform (AffineTransform::scale (q / 24).translated (box.getX(), box.getY())); g.setColour (t); if (icon == "play" || icon == "stop" || icon == "pause" || icon == "rec") g.fillPath (p); else g.strokePath (p, PathStrokeType (1.9f, PathStrokeType::curved, PathStrokeType::rounded)); r.removeFromLeft (24); }
    if (getButtonText().isNotEmpty()) { auto q = r.toNearestInt().reduced (arrow ? 9 : 4, 0); if (arrow) { auto a = q.removeFromRight (12).toFloat(); Path p; p.addTriangle (a.getX() + 2, a.getCentreY() - 2, a.getX() + 11, a.getCentreY() - 2, a.getX() + 6.5f, a.getCentreY() + 4); g.setColour (t.withMultipliedAlpha (.8f)); g.fillPath (p); } g.setColour (t); g.setFont (uiFont (fs, kind == hot || kind == learn || on ? 700 : 500)); g.drawText (getButtonText(), q, arrow || icon.isNotEmpty() ? Justification::centredLeft : Justification::centred, true); }
    if (hasKeyboardFocus (false)) { g.setColour (col::teal); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (1), 8, 2); }
}

Knob::Knob (const ParamDef& d, std::function<float()> g, std::function<void (float)> s, const String& a) : def (d), get (std::move (g)), set (std::move (s)), target (a) { setHelpText (U (d.name) + ". "_u + U (d.help) + (a.isEmpty() ? String() : ". Правая кнопка: автоматизация"_u)); }
void Knob::paint (Graphics& g)
{
    auto r = getLocalBounds(); const float v = get(), n = def.toNorm (v); const bool hov = isMouseOverOrDragging(); if (! small) { drawText (g, hov ? def.text (v) : U (def.name), r.removeFromBottom (18), 12, hov ? col::gold : col::mut, Justification::centred, hov ? 600 : 400); }
    const float d = (float) jmin (r.getWidth(), r.getHeight()) - (small ? 4 : 8); auto c = r.toFloat().withSizeKeepingCentre (d, d); const float a0 = -2.4f, a1 = 2.4f, a = a0 + n * (a1 - a0), rad = d / 2 - 2; auto ce = c.getCentre();
    g.setColour (hov ? col::pan2.brighter (.2f) : col::pan2); g.fillEllipse (c.reduced (4)); Path bgp, arc; bgp.addCentredArc (ce.x, ce.y, rad, rad, 0, a0, a1, true); g.setColour (col::dark); PathStrokeType st (small ? 3.f : 4.f, PathStrokeType::curved, PathStrokeType::rounded); g.strokePath (bgp, st); const float z = def.lo < 0 && def.hi > 0 ? a0 + def.toNorm (0) * (a1 - a0) : a0; arc.addCentredArc (ce.x, ce.y, rad, rad, 0, jmin (z, a), jmax (z, a) + .01f, true); g.setColour (def.unit[0] == '|' ? col::teal : col::gold); g.strokePath (arc, st);
    if (def.unit[0] == '|' && ! small) drawText (g, def.text (v), c.toNearestInt(), 11, col::ink, Justification::centred, 600); else { auto p = ce.getPointOnCircumference (rad - 9, a), q = ce.getPointOnCircumference (rad - 4, a); g.setColour (col::ink); g.drawLine ({ p, q }, 2.4f); }
}
void Knob::put (float v) { v = jlimit (def.lo, def.hi, v); if (def.unit[0] == '|' || std::strcmp (def.key, "uni") == 0 || std::strcmp (def.key, "semi") == 0) v = std::round (v); if (v != get()) { set (v); moved = true; } repaint(); }
void Knob::mouseDown (const MouseEvent& e) { moved = false; if (e.mods.isPopupMenu()) { menu(); return; } from = def.toNorm (get()); repaint(); }
void Knob::mouseDrag (const MouseEvent& e) { if (e.mods.isPopupMenu()) return; float d = (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / (e.mods.isShiftDown() ? 900.f : def.unit[0] == '|' ? 90.f : 180.f); put (def.fromNorm (from + d)); }
void Knob::mouseUp (const MouseEvent& e) { if (e.mods.isPopupMenu()) return; if (! moved && ! e.mouseWasDraggedSinceMouseDown() && def.unit[0] == '|') { float v = get() + 1; put (v > def.hi ? def.lo : v); } if (moved) S->commit(); moved = false; repaint(); }
void Knob::mouseDoubleClick (const MouseEvent&) { if (def.unit[0] == '|') return; put (def.def); if (moved) S->commit(); moved = false; }
void Knob::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) { if (! hasKeyboardFocus (true) && ! e.mods.isCommandDown()) { Component::mouseWheelMove (e, w); return; } put (def.fromNorm (def.toNorm (get()) + w.deltaY * .2f)); if (moved) S->commit(); moved = false; }
void Knob::menu()
{
    PopupMenu m; m.addSectionHeader (U (def.name) + ": " + def.text (get())); m.addItem (1, "Вернуть обычное значение"_u); m.addItem (2, "Ввести число"_u, def.unit[0] != '|'); if (target.isNotEmpty()) m.addItem (3, "Автоматизировать в плейлисте"_u);
    SafePointer<Knob> me (this); m.showMenuAsync (PopupMenu::Options().withTargetComponent (this), [me] (int r) { if (! me) return; if (r == 1) { me->put (me->def.def); S->commit(); } if (r == 2) askText (U (me->def.name), String (me->get(), 3), [me] (String t) { if (me) { me->put (t.replaceCharacter (',', '.').getFloatValue()); S->commit(); } }); if (r == 3) S->automate (me->target, {}, me->def.toNorm (me->get())); });
}
void pickMenu (Component* at, const StringArray& items, int ticked, std::function<void (int)> done, const StringArray& heads)
{
    PopupMenu m; for (int i = 0; i < items.size(); ++i) { if (heads[i].isNotEmpty() && (i == 0 || heads[i] != heads[i - 1])) m.addSectionHeader (heads[i]); if (items[i] == "-") m.addSeparator(); else m.addItem (i + 1, items[i], true, i == ticked); } m.showMenuAsync (PopupMenu::Options().withTargetComponent (at).withMinimumWidth (180), [done] (int r) { if (r > 0) done (r - 1); });
}
void askText (const String& title, const String& v, std::function<void (String)> ok)
{
    auto* w = new AlertWindow (title, {}, MessageBoxIconType::NoIcon, mainView()); w->addTextEditor ("t", v); w->addButton ("Готово"_u, 1, KeyPress (KeyPress::returnKey)); w->addButton ("Отмена"_u, 0, KeyPress (KeyPress::escapeKey)); w->enterModalState (true, ModalCallbackFunction::create ([w, ok] (int r) { auto t = w->getTextEditorContents ("t"); if (r == 1 && t.trim().isNotEmpty()) ok (t.trim().substring (0, 60)); }), true);
}
void confirm (const String& title, const String& text, const String& yes, std::function<void()> ok)
{
    auto* w = new AlertWindow (title, text, MessageBoxIconType::NoIcon, mainView()); w->addButton (yes, 1, KeyPress (KeyPress::returnKey)); w->addButton ("Отмена"_u, 0, KeyPress (KeyPress::escapeKey)); w->enterModalState (true, ModalCallbackFunction::create ([ok] (int r) { if (r == 1) ok(); }), true);
}

static std::unique_ptr<Sheet> sheet;
Sheet::Sheet (const String& t, const String& s, std::unique_ptr<Component> b, int ww, int hh) : title (t), sub (s), w (ww), h (hh), body (std::move (b)) { addAndMakeVisible (*body); addAndMakeVisible (x); x.onClick = [] { closeSheet(); }; if (dynamic_cast<ExportBox*> (body.get())) x.setVisible (false); }
Rectangle<int> Sheet::card() const { return getLocalBounds().withSizeKeepingCentre (jmin (w, getWidth() - 24), jmin (h, getHeight() - 24)); }
void Sheet::paint (Graphics& g) { g.fillAll (Colour (0xb4120810)); auto r = card(); g.setColour (col::pan); g.fillRoundedRectangle (r.toFloat(), 18); r.reduce (24, 20); auto hd = r.removeFromTop (64); if (auto* l = logo()) l->drawWithin (g, hd.removeFromLeft (64).toFloat(), RectanglePlacement::centred, 1); hd.removeFromLeft (14); hd.removeFromRight (36); g.setColour (col::ink); g.setFont (headFont (20)); g.drawText (title, hd.removeFromTop (28), Justification::centredLeft, true); g.setColour (col::mut); g.setFont (uiFont (14)); g.drawFittedText (sub, hd, Justification::topLeft, 2, 1.f); }
void Sheet::resized() { auto r = card().reduced (24, 20); x.setBounds (card().getRight() - 52, card().getY() + 14, 36, 36); r.removeFromTop (78); body->setBounds (r); }
void Sheet::mouseDown (const MouseEvent& e) { if (! card().contains (e.getPosition()) && x.isVisible()) closeSheet(); }
void showSheet (std::unique_ptr<Sheet> s) { closeSheet(); sheet = std::move (s); mainView()->addAndMakeVisible (*sheet); sheet->setBounds (mainView()->getLocalBounds()); sheet->toFront (true); }
void closeSheet() { if (! sheet) return; auto s = std::move (sheet); if (s->onClose) s->onClose(); if (auto* p = s->getParentComponent()) p->removeChildComponent (s.get()); auto* raw = s.release(); MessageManager::callAsync ([raw] { delete raw; }); }
Sheet* currentSheet() { return sheet.get(); }
