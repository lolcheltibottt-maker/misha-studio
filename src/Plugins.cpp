#include "Plugins.h"
using namespace juce;
#if JUCE_WINDOWS
extern "C" __declspec (dllimport) unsigned int __stdcall SetErrorMode (unsigned int);
#endif

PluginHub& pluginHub() { static PluginHub h; return h; }
PluginHub::PluginHub() { addDefaultFormatsToManager (fm); }
PluginHub::~PluginHub() { cancel = true; if (worker) worker->stopThread (25000); }
void PluginHub::init (const File& dir)
{
    dataDir = dir; dataDir.createDirectory();
    if (auto x = parseXML (dataDir.getChildFile ("plugins.xml"))) list.recreateFromXml (*x);
    extraPaths = FileSearchPath (dataDir.getChildFile ("plugin-folders.txt").loadFileAsString().trim());
}
void PluginHub::save() { if (auto x = list.createXml()) x->writeTo (dataDir.getChildFile ("plugins.xml")); }
void PluginHub::setExtraPaths (const FileSearchPath& p) { extraPaths = p; dataDir.getChildFile ("plugin-folders.txt").replaceWithText (p.toString()); }
String PluginHub::xmlFor (const PluginDescription& d) const { return d.createXml()->toString (XmlElement::TextFormat().singleLine().withoutHeader()); }
bool PluginHub::describe (const String& xml, PluginDescription& d) { auto x = parseXML (xml); return x && d.loadFromXml (*x); }

int PluginHub::childScan (const StringArray& a)
{
    const int i = a.indexOf ("--scan-plugin"); if (i < 0 || a.size() < i + 4) return 2;
   #if JUCE_WINDOWS
    SetErrorMode (0x8003);   // без системных окон об ошибке: сломанный плагин просто завершает этот процесс
   #endif
    AudioPluginFormatManager m; addDefaultFormatsToManager (m); XmlElement root ("found");
    for (auto* f : m.getFormats()) if (f->getName() == a[i + 1]) { OwnedArray<PluginDescription> r; f->findAllTypesForFile (r, a[i + 2]); for (auto* d : r) root.addChildElement (d->createXml().release()); }
    return root.writeTo (File (a[i + 3])) ? 0 : 3;
}
void PluginHub::scan (bool everything)
{
    if (scanning.exchange (true)) return; cancel = false; done = 0; total = 0; failed = 0;
    if (everything) for (auto& b : StringArray (list.getBlacklistedFiles())) list.removeFromBlacklist (b);
    struct Job { String format, file; }; auto jobs = std::make_shared<std::vector<Job>>();
    for (auto* f : fm.getFormats()) { auto path = f->getDefaultLocationsToSearch(); path.addPath (extraPaths); path.removeRedundantPaths(); for (auto& id : f->searchPathsForPlugins (path, true, false)) if (! list.isListingUpToDate (id, *f) && ! list.getBlacklistedFiles().contains (id)) jobs->push_back ({ f->getName(), id }); }
    for (auto& d : list.getTypes()) if (! fm.doesPluginStillExist (d)) list.removeType (d);
    total = (int) jobs->size();
    struct Worker : Thread
    {
        PluginHub& h; std::shared_ptr<std::vector<Job>> jobs; std::atomic<size_t> next { 0 };
        Worker (PluginHub& hub, std::shared_ptr<std::vector<Job>> j) : Thread ("scan"), h (hub), jobs (std::move (j)) {}
        void one (const Job& j)
        {
            auto out = File::createTempFile (".xml"); ChildProcess p; bool ok = false;
            if (p.start (StringArray { File::getSpecialLocation (File::currentExecutableFile).getFullPathName(), "--scan-plugin", j.format, j.file, out.getFullPathName() }, 0))
            {
                auto t0 = Time::getMillisecondCounter(); while (p.isRunning() && Time::getMillisecondCounter() - t0 < 60000 && ! h.cancel) Thread::sleep (20);
                if (p.isRunning()) p.kill(); else ok = p.getExitCode() == 0;
            }
            std::vector<PluginDescription> found; if (ok) if (auto x = parseXML (out)) for (auto* e : x->getChildIterator()) { PluginDescription d; if (d.loadFromXml (*e)) found.push_back (d); } out.deleteFile();
            if (h.cancel) return; const bool bad = found.empty(); if (bad) ++h.failed; ++h.done;
            MessageManager::callAsync ([found, bad, f = j.file] { auto& hub = pluginHub(); for (auto& d : found) hub.list.addType (d); if (bad) hub.list.addToBlacklist (f); });
        }
        void run() override
        {
            { ThreadPool pool (ThreadPoolOptions{}.withThreadName ("scan").withNumberOfThreads (4)); for (int k = 0; k < 4; ++k) pool.addJob ([this] { for (;;) { auto i = next++; if (i >= jobs->size() || h.cancel || threadShouldExit()) return; one ((*jobs)[i]); } }); while (pool.getNumJobs() > 0) Thread::sleep (30); }
            MessageManager::callAsync ([] { auto& hub = pluginHub(); hub.save(); hub.scanning = false; if (hub.onChange) hub.onChange(); });
        }
    };
    if (worker) worker->stopThread (1000); worker = std::make_unique<Worker> (*this, jobs); worker->startThread();
}

//==============================================================================
namespace
{
struct EditorWindow final : DocumentWindow
{
    std::function<void()> onClose; AudioProcessorEditor* ed;
    EditorWindow (const String& t, AudioProcessorEditor* e) : DocumentWindow (t, Colour (0xff341c29), DocumentWindow::closeButton | DocumentWindow::minimiseButton), ed (e)
    {
        setUsingNativeTitleBar (true); setContentOwned (e, true); setResizable (e->isResizable(), false); centreWithSize (jmax (180, getWidth()), jmax (80, getHeight())); darkTitle (*this); setVisible (true); toFront (true);
    }
    void closeButtonPressed() override { if (onClose) onClose(); }
};
}
PluginNode::PluginNode (const String& id, bool i) : Node (i ? *findInst ("plugin") : *findFx ("plugin")), nodeId (id), instrument (i) {}
PluginNode::~PluginNode() { live = false; window.reset(); if (inst) { inst->removeListener (this); inst->releaseResources(); } masterReference.clear(); }
void PluginNode::load (const PlugRef& r, double s, int b)
{
    sr = s; bs = b; pendingState = r.state; if (! PluginHub::describe (r.xml, desc)) { error = "Описание плагина испорчено"_u; return; }
    WeakReference<PluginNode> self (this);
    // Плагин мог переехать: ищем такой же в списке установленных.
    auto d = desc; if (! pluginHub().fm.doesPluginStillExist (d)) for (auto& k : pluginHub().list.getTypes()) if (k.name == d.name && k.uniqueId == d.uniqueId && k.isInstrument == d.isInstrument) d = k;
    pluginHub().fm.createPluginInstanceAsync (d, s, b, [self] (std::unique_ptr<AudioPluginInstance> p, const String& err)
    {
        auto* n = self.get(); if (! n) return;
        if (! p) n->error = err.isEmpty() ? "Плагин не загрузился"_u : err;
        else
        {
            n->inst = std::move (p); n->configure(); if (n->pendingState.isNotEmpty()) { MemoryOutputStream o; if (Base64::convertFromBase64 (o, n->pendingState)) n->inst->setStateInformation (o.getData(), (int) o.getDataSize()); }
            n->inst->addListener (n); n->live = true;
        }
        if (n->onChanged) n->onChanged();
    });
}
void PluginNode::configure()
{
    inst->disableNonMainBuses(); auto l = inst->getBusesLayout(); if (! l.outputBuses.isEmpty()) l.outputBuses.getReference (0) = AudioChannelSet::stereo(); if (! l.inputBuses.isEmpty()) l.inputBuses.getReference (0) = AudioChannelSet::stereo();
    if (inst->checkBusesLayoutSupported (l)) inst->setBusesLayout (l);
    inst->setRateAndBufferSizeDetails (sr, bs); inst->prepareToPlay (sr, bs); buf.setSize (jmax (2, inst->getTotalNumInputChannels(), inst->getTotalNumOutputChannels()), bs); midi.ensureSize (4096); touched.reserve (64);
}
void PluginNode::prepare (double s, int b) { Node::prepare (s, b); if (! inst) return; live = false; inst->releaseResources(); inst->setRateAndBufferSizeDetails (s, b); inst->prepareToPlay (s, b); buf.setSize (buf.getNumChannels(), b); live = true; }
void PluginNode::reset() { if (live) inst->reset(); }
int PluginNode::latency() const { return live ? jlimit (0, 192000, inst->getLatencySamples()) : 0; }
void PluginNode::setOffline (bool o) { if (inst) inst->setNonRealtime (o); }
String PluginNode::state() const { if (! inst) return pendingState; MemoryBlock m; inst->getStateInformation (m); return Base64::toBase64 (m.getData(), m.getSize()); }
bool PluginNode::process (AudioBuffer<float>& b, int n, const std::vector<Ev>* evs, const PlayCtx& cx)
{
    if (! live || n > buf.getNumSamples()) { if (instrument) b.clear (0, n); return false; }
    midi.clear(); if (evs) for (auto& e : *evs) { int o = jlimit (0, n - 1, e.off); if (e.type == evOn) midi.addEvent (MidiMessage::noteOn (1, e.note, e.vel), o); else if (e.type == evOff) midi.addEvent (MidiMessage::noteOff (1, e.note), o); else if (e.type == evRaw) midi.addEvent (e.raw, (e.raw[0] & 0xe0) == 0xc0 ? 2 : 3, o); else { midi.addEvent (MidiMessage::allNotesOff (1), o); if (e.type == evKill) midi.addEvent (MidiMessage::allSoundOff (1), o); } }
    AudioBuffer<float> v (buf.getArrayOfWritePointers(), buf.getNumChannels(), n); v.clear(); const int in = inst->getMainBusNumInputChannels();
    if (! instrument) { if (in == 1) { v.addFrom (0, 0, b, 0, 0, n, .5f); v.addFrom (0, 0, b, 1, 0, n, .5f); } else for (int c = 0; c < jmin (2, in); ++c) v.copyFrom (c, 0, b, c, 0, n); }
    { const ScopedLock sl (inst->getCallbackLock()); inst->setPlayHead (cx.head); if (! inst->isSuspended()) inst->processBlock (v, midi); }
    const int out = inst->getMainBusNumOutputChannels(); if (out < 1) return false;
    for (int c = 0; c < 2; ++c) { auto* s = v.getReadPointer (jmin (c, out - 1)); auto* d = b.getWritePointer (c); for (int i = 0; i < n; ++i) d[i] = std::abs (s[i]) < 32.f ? s[i] : 0.f; }   // NaN и взрывы не пропускаем
    return true;
}
void PluginNode::automate (int i, float v)
{
    if (! live) return; auto& ps = inst->getParameters(); if (i < 0 || i >= ps.size()) return; bool seen = false; for (auto& t : touched) seen |= t.first == i; if (! seen && touched.size() < 64) touched.push_back ({ i, ps[i]->getValue() });
    fromHost = true; ps[i]->setValue (v); fromHost = false;
}
void PluginNode::clearAuto() { if (live) for (auto& t : touched) { fromHost = true; inst->getParameters()[t.first]->setValue (t.second); fromHost = false; } touched.clear(); }
void PluginNode::audioProcessorParameterChanged (AudioProcessor*, int i, float) { if (! fromHost) lastParam = i; }
void PluginNode::audioProcessorChanged (AudioProcessor*, const ChangeDetails& d) { if (d.latencyChanged) { WeakReference<PluginNode> self (this); MessageManager::callAsync ([self] { if (self && self->onChanged) self->onChanged(); }); } }
void PluginNode::openEditor()
{
    if (window) { window->toFront (true); return; } if (! inst) return; AudioProcessorEditor* e = inst->hasEditor() ? inst->createEditorAndMakeActive() : nullptr; if (! e) e = new GenericAudioProcessorEditor (*inst);
    auto w = std::make_unique<EditorWindow> (desc.name, e); WeakReference<PluginNode> self (this); w->onClose = [self] { MessageManager::callAsync ([self] { if (self) self->closeEditor(); }); }; window = std::move (w);
}
void PluginNode::closeEditor() { window.reset(); }

#if JUCE_WINDOWS
 #pragma comment (lib, "dwmapi.lib")
struct HWND__; extern "C" __declspec (dllimport) long __stdcall DwmSetWindowAttribute (HWND__*, unsigned long, const void*, unsigned long);
void darkTitle (juce::Component& c)
{
    auto* p = c.getPeer(); if (! p) return; auto* h = (HWND__*) p->getNativeHandle();
    const int on = 1; const unsigned int back = 0x291c34, text = 0xe0eeff;   // цвета в порядке BGR
    DwmSetWindowAttribute (h, 20, &on, 4); DwmSetWindowAttribute (h, 35, &back, 4); DwmSetWindowAttribute (h, 34, &back, 4); DwmSetWindowAttribute (h, 36, &text, 4);
}
#else
void darkTitle (juce::Component&) {}
#endif
