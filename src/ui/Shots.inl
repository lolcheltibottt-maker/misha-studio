// Сквозная проверка интерфейса: проходит по экранам, снимает их и сверяет, что действия меняют проект.
void KolobeatApp::shots (File d)
{
    d.createDirectory(); struct Run : Timer
    {
        File d; int i = 0; std::vector<std::pair<String, std::function<void()>>> st; FileOutputStream log;
        explicit Run (const File& f) : d (f), log (f.getChildFile ("ui.txt")) { log.setPosition (0); log.truncate(); }
        void ok (bool v, const String& w) { log << (v ? "ok   " : "FAIL ") << w << newLine; log.flush(); }
        void timerCallback() override
        {
            if (i > 0 && st[(size_t) i - 1].first.isNotEmpty()) { auto im = mainC->createComponentSnapshot (mainC->getLocalBounds(), true, 1.f); auto f = d.getChildFile (st[(size_t) i - 1].first + ".png"); f.deleteFile(); FileOutputStream o (f); PNGImageFormat().writeImageToStream (im, o); }
            if (i >= (int) st.size()) { stopTimer(); ok (true, "finished"); JUCEApplication::getInstance()->quit(); return; } st[(size_t) i++].second();
        }
        MouseEvent ev (Component* c, Point<int> p, Point<int> from, bool drag, bool right = false, int clicks = 1) { return { Desktop::getInstance().getMainMouseSource(), p.toFloat(), ModifierKeys (right ? ModifierKeys::rightButtonModifier : ModifierKeys::leftButtonModifier), 1, 0, 0, 0, 0, c, c, Time::getCurrentTime(), from.toFloat(), Time::getCurrentTime(), clicks, drag }; }
        void click (Component* c, Point<int> p, bool right = false) { c->mouseDown (ev (c, p, p, false, right)); c->mouseUp (ev (c, p, p, false, right)); } void dragTo (Component* c, Point<int> a, Point<int> b) { c->mouseDown (ev (c, a, a, false)); c->mouseDrag (ev (c, b, a, true)); c->mouseUp (ev (c, b, a, true)); }
        void press (int code, int mods = 0, juce_wchar ch = 0) { mainC->keyPressed (KeyPress (code, ModifierKeys (mods), ch), mainC); }
    };
    static std::unique_ptr<Run> r; r = std::make_unique<Run> (d); auto* R = r.get(); auto& s = R->st; const int cmd = ModifierKeys::commandModifier; mainC->setSize (1440, 900);
    s.push_back ({ "song", [] { setTab (tSong); } });
    s.push_back ({ "", [R] { auto n = S->P.clips.size(); auto* c = findUi ("stage"); R->click (c, { 700, 26 + 46 * 6 + 20 }); R->ok (S->P.clips.size() == n + 1, "clip added"); S->undo(); R->ok (S->P.clips.size() == n, "undo clip"); S->redo(); R->ok (S->P.clips.size() == n + 1, "redo clip"); auto b = S->P.clips.back(); R->dragTo (c, { 705, 26 + 46 * 6 + 20 }, { 705 + 160, 26 + 46 * 6 + 20 }); R->ok (S->P.clips.back().t == b.t + 32, "clip moved"); R->click (c, { 705 + 160, 26 + 46 * 6 + 20 }, true); R->ok (S->P.clips.size() == n, "clip erased"); } });
    s.push_back ({ "roll", [] { for (auto& c : S->P.channels) if (c.name == "Мелодия"_u || c.ins == 7) S->curCh = c.id; for (auto& p : S->P.patterns) if (p.name == "Мелодия"_u) S->curPat = p.id; S->touch(); setTab (tRoll); } });
    s.push_back ({ "", [R] { auto* c = findUi ("stage"); auto cnt = [] { return S->pat()->notes[S->curCh].size(); }; auto n = cnt(); R->click (c, { 74 + 24 * 30 + 5, 60 }); R->ok (cnt() == n + 1, "note added"); S->pat()->notes[S->curCh].back().sel = true; R->press ('D', cmd); R->ok (cnt() == n + 2, "duplicate"); R->press ('Z', cmd); S->chord = 2; R->click (c, { 74 + 24 * 14 + 5, 80 }); R->ok (cnt() == n + 4, "chord " + String ((int) n) + " + 1 + 3 = " + String ((int) cnt())); S->chord = 0; auto u = S->pat()->notes[S->curCh]; R->press (L'я', cmd, L'я'); R->ok (cnt() < u.size(), "undo on Russian layout"); R->press ('Z', cmd); R->ok (cnt() == n, "undo notes"); } });
    s.push_back ({ "mixer", [] { S->curIns = 7; S->inspIns = true; setTab (tMix); } });
    s.push_back ({ "", [R] { auto* c = findUi ("stage"); float v = S->P.mixer[2].vol; R->dragTo (c, { 6 + 74 + 10 + 74 + 48, 200 }, { 6 + 74 + 10 + 74 + 48, 260 }); R->ok (S->P.mixer[2].vol < v, "fader"); R->press (' '); R->press (KeyPress::spaceKey); } });
    s.push_back ({ "beat", [R] { S->setProject (newProject()); S->setSong (false); auto* b = findUi ("rackBody"); for (int i : { 0, 4, 8, 12 }) R->click (b, { 262 + (int) (jlimit (10.f, 46.f, (float) (b->getWidth() - 270) / 16.f) * ((float) i + .5f)), 18 }); auto& p = *S->pat(); auto& k = p.steps[S->P.channels[0].id]; R->ok (k.size() == 16 && k[0] > 0 && k[4] > 0 && k[8] > 0 && k[12] > 0 && k[1] <= 0, "steps painted"); setTab (tSong); } });
    s.push_back ({ "", [R] { S->automate ("ch:" + S->P.channels[3].id + ":8", {}, .5f); R->ok (S->P.autos.size() == 1 && S->targetName (S->P.autos[0].target).endsWith ("Срез"_u), "automation " + S->targetName (S->P.autos[0].target)); } });
    s.push_back ({ "automation", [] {} });
    s.push_back ({ "synth", [] { S->selectChannel (S->P.channels[3].id); } });
    for (auto* id : { "start", "beat", "melody", "song", "sound", "mix", "plugins" }) s.push_back ({ String ("lesson-") + id, [id] { startLesson (id); } });
    s.push_back ({ "", [R] { for (auto* id : { "start", "beat", "melody", "song", "sound", "mix", "plugins" }) R->ok (walkLesson (id), String ("lesson ") + id); } });
    s.push_back ({ "learn", [] { showLearn(); } }); s.push_back ({ "keys", [] { showLearn (2); } }); s.push_back ({ "game", [] { showGame(); } }); s.push_back ({ "zames", [] { showZames(); } }); s.push_back ({ "welcome", [] { showWelcome(); } }); s.push_back ({ "plugins", [] { showPlugins(); } }); s.push_back ({ "audio", [] { showAudio(); } });
    s.push_back ({ "small", [] { closeSheet(); mainC->setSize (980, 640); S->setProject (generateBeat ("house", 5)); S->setSong (true); setTab (tSong); } });
    s.push_back ({ "", [R] { static Rectangle<int> b; auto* w = mainC->getTopLevelComponent(); b = w->getBounds(); R->press (KeyPress::F11Key); auto a = Desktop::getInstance().getDisplays().getDisplayForRect (b)->totalArea; R->ok (mainC->isFull() && w->getBounds() == a && mainC->getLocalBounds() == w->getLocalBounds(), "fullscreen on " + mainC->getLocalBounds().toString()); R->press (KeyPress::escapeKey); R->ok (! mainC->isFull() && w->getBounds() == b, "fullscreen off"); R->press (KeyPress::F11Key); } });
    s.push_back ({ "fullscreen", [] {} }); s.push_back ({ "", [R] { R->press (KeyPress::F11Key); R->ok (! mainC->isFull(), "fullscreen off by F11"); } });
    const auto part = SystemStats::getEnvironmentVariable ("KOLOBEAT_PART", {}); if (part.isNotEmpty() && part != "ui") s.clear();
    if (part.isEmpty() || part == "export") for (int k = 0; k < 5; ++k)
    {
        static const char* const ex[] { "wav", "wav", "flac", "wav", "ogg" }; auto f = d.getChildFile ("export" + String (k) + "." + ex[k]); s.push_back ({ "", [k, f] { S->exported = false; if (k == 0) S->setProject (generateBeat ("trap", 5)); S->exportTo (k, f); } }); s.push_back ({ k == 3 ? "export" : "", [R] { static int t = 0; if (! S->exported && ++t < 45) --R->i; else { t = 0; if (! S->exported) R->ok (false, "export reported success"); } } });
        s.push_back ({ "", [R, k, f] { if (k == 3) { auto dir = f.getParentDirectory().getChildFile (f.getFileNameWithoutExtension() + " дорожки"_u); auto fs = dir.findChildFiles (File::findFiles, false, "*.wav"); R->ok (fs.size() >= 6, "export stems " + String (fs.size())); dir.deleteRecursively(); return; } std::unique_ptr<AudioFormatReader> r (audioFormats().createReaderFor (f)); double sec = r ? (double) r->lengthInSamples / r->sampleRate : 0; float pk = 0; if (r) { AudioBuffer<float> b (2, (int) r->lengthInSamples); r->read (&b, 0, b.getNumSamples(), 0, true, true); pk = b.getMagnitude (0, b.getNumSamples()); } R->ok (sec > 20 && pk > .5f && pk <= 1.f, "export " + f.getFileName() + " " + String (sec, 1) + " s, peak " + String (pk, 2)); r.reset(); f.deleteFile(); } });
    }
    if (auto pd = SystemStats::getEnvironmentVariable ("KOLOBEAT_TEST_PLUGINS", {}); pd.isNotEmpty() && (part.isEmpty() || part == "plugins"))
    {
        s.push_back ({ "", [] { closeSheet(); S->setProject (generateBeat ("house", 5)); S->setSong (true); setTab (tSong); } });
        auto wait = [R] (std::function<bool()> f) { return [R, f] { static int t = 0; if (! f() && ++t < 100) --R->i; else t = 0; }; };
        s.push_back ({ "", [pd] { mainC->setSize (1440, 900); auto& h = pluginHub(); h.setExtraPaths (FileSearchPath (pd)); h.scan (false); } }); s.push_back ({ "", wait ([] { return ! pluginHub().scanning; }) });
        s.push_back ({ "plugins-found", [R] { auto& h = pluginHub(); R->ok (! h.scanning && h.done == h.total, "scan finished " + String (h.done) + " of " + String (h.total)); R->ok (h.list.getNumTypes() == 2, "plugins found " + String (h.list.getNumTypes())); R->ok (h.list.getBlacklistedFiles().joinIntoString (" ").contains ("crash.vst3"), "crashing plugin isolated " + h.list.getBlacklistedFiles().joinIntoString (", ")); showPlugins(); } });
        s.push_back ({ "", [] { closeSheet(); for (auto& t : pluginHub().list.getTypes()) if (t.isInstrument) S->addPluginChannel (t); for (auto& t : pluginHub().list.getTypes()) if (! t.isInstrument) S->addPluginFx (S->curIns, t); } });
        s.push_back ({ "", wait ([] { bool ok = true; for (auto& c : S->P.channels) if (c.type == "plugin") ok &= S->eng->plugin (c.id)->editorOpen(); for (auto& m : S->P.mixer) for (auto& f : m.fx) if (f.type == "plugin") ok &= S->eng->plugin (f.id)->editorOpen(); return ok; }) });
        s.push_back ({ "plugin-fx", [R] { auto* n = S->eng->plugin (S->P.channels.back().id); R->ok (n && n->live && n->editorOpen(), "plugin instrument with window"); } }); s.push_back ({ "plugin-inst", [] { S->selectChannel (S->P.channels.back().id); } });
        s.push_back ({ "", [R] { auto id = S->P.channels.back().id; S->automate ("ch:" + id + ":3", {}, .4f); R->ok (S->targetName (S->P.autos.back().target).length() > 6, "plugin automation: " + S->targetName (S->P.autos.back().target)); auto t = S->serialize(); R->ok (S->openText (t, {}), "project with plugins reopened"); } });
        s.push_back ({ "", wait ([] { auto* n = S->eng->plugin (S->P.channels.back().id); return n && n->live; }) });
        s.push_back ({ "", [R] { auto id = S->P.channels.back().id; auto* n = S->eng->plugin (id); R->ok (n && n->live, "plugin back after reopen"); auto k = S->P.channels.size(); S->P.channels.pop_back(); S->commit(); R->ok (S->eng->plugin (id) == nullptr, "plugin removed"); S->undo(); R->ok (S->P.channels.size() == k && S->eng->plugin (id) != nullptr, "undo brings plugin back"); } });
    }
    s.push_back ({ "", [R] { auto t = S->serialize(); R->ok (S->openText (t, {}) && S->serialize().length() == t.length(), "save and open"); R->ok (! S->openText ("{oops", {}), "broken file refused"); } });
    r->startTimer (420);
}
