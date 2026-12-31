// Kolobeat: сторонние плагины VST3 / AU. Поиск идёт в отдельном процессе: сломанный плагин не роняет программу.
#pragma once
#include "Dsp.h"

struct PluginHub
{
    juce::AudioPluginFormatManager fm; juce::KnownPluginList list; juce::File dataDir;
    std::function<void()> onChange;                      // список изменился
    std::atomic<bool> scanning { false }, cancel { false }; std::atomic<int> done { 0 }, total { 0 }, failed { 0 };
    PluginHub(); ~PluginHub();
    void init (const juce::File& dir);
    void save();
    void scan (bool everything);                          // everything: перепроверить и сбойные
    juce::FileSearchPath extraPaths; void setExtraPaths (const juce::FileSearchPath&);
    static int childScan (const juce::StringArray& args); // запуск с --scan-plugin
    juce::String xmlFor (const juce::PluginDescription&) const;
    static bool describe (const juce::String& xml, juce::PluginDescription&);
private:
    std::unique_ptr<juce::Thread> worker;
};
PluginHub& pluginHub();

struct PluginNode final : Node, private juce::AudioProcessorListener
{
    juce::String nodeId, error; juce::PluginDescription desc; bool instrument;
    std::unique_ptr<juce::AudioPluginInstance> inst; std::atomic<bool> live { false }; std::atomic<int> lastParam { -1 };
    std::function<void()> onChanged;                      // загрузился, упал или сменил задержку (поток интерфейса)
    PluginNode (const juce::String& id, bool isInstrument); ~PluginNode() override;
    void load (const PlugRef&, double sr, int bs);
    juce::String state() const;
    juce::String pendingState;                            // состояние, пока плагин не загрузился
    void openEditor(); void closeEditor(); bool editorOpen() const { return window != nullptr; }
    void prepare (double, int) override; void reset() override; int latency() const override;
    bool process (juce::AudioBuffer<float>&, int, const std::vector<Ev>*, const PlayCtx&) override;
    void automate (int, float) override; void clearAuto() override;
    void setOffline (bool);
private:
    juce::AudioBuffer<float> buf; juce::MidiBuffer midi; std::vector<std::pair<int, float>> touched; std::unique_ptr<juce::DocumentWindow> window; bool fromHost = false;
    void configure();
    void audioProcessorParameterChanged (juce::AudioProcessor*, int i, float) override;
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override;
    JUCE_DECLARE_WEAK_REFERENCEABLE (PluginNode)
};
// Красит системную полоску окна в цвета программы (Windows 11; в Windows 10 она просто тёмная).
void darkTitle (juce::Component&);
