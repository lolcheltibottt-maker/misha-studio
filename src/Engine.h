// Kolobeat: движок реального времени. Интерфейс собирает неизменяемый план, звуковой поток играет по нему.
#pragma once
#include "Plugins.h"

struct Plan : juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<Plan>;
    struct Ch { Node::Ptr node; int ins = 1; float l = 0, r = 0; DelayBuf::Ptr dly; int choke = -1; };
    struct PN { double t, l; int ch, n; float v; };
    struct Pat { int len; std::vector<PN> ev; };
    struct Cl { int kind, t, len, off, ref, ins; Sample* smp; };   // kind: 0 паттерн, 1 звук, 2 автоматизация
    struct Au { int kind = -1, ins = 0, idx = 0; Node* node = nullptr; AutoClip a; };   // 0 vol, 1 pan, 2 cut, 3 hp, 4 параметр узла
    struct In { std::vector<Node::Ptr> fx; std::vector<float> mix; std::vector<DelayBuf::Ptr> dry; DelayBuf::Ptr dly; float l = 0, r = 0; };
    double bpm = 120; std::vector<Ch> ch; std::vector<Pat> pats; std::vector<Cl> clips; std::vector<Au> autos; std::vector<In> ins; int patIdx = 0, songLen = 16, loopA = 0, loopB = 0, latency = 0;
};

class Engine : public juce::AudioIODeviceCallback, public juce::MidiInputCallback, private juce::AudioPlayHead
{
public:
    Engine(); ~Engine() override;
    // --- поток интерфейса
    void sync (const Project&, const juce::String& patId, int onlyInsert = -1);
    void storeStates (Project&);                         // забрать состояния плагинов перед сохранением
    void forget();                                       // открыт другой проект
    PluginNode* plugin (const juce::String& id) const;
    void play (double from); void stop(); void seek (double);
    void noteOn (const juce::String& ch, int note, float vel); void noteOff (const juce::String& ch, int note);
    void prepareAll (double sr, int bs);
    bool render (const Project&, const juce::String& patId, bool song, int onlyInsert, double sr, juce::AudioBuffer<float>& out, std::function<bool (float)> progress);   // из фонового потока
    void beginRender (double sr); void endRender();      // поток интерфейса
    void process (float* const* out, int nOut, int n);   // вызывается звуковым потоком или render
    std::function<void()> onNeedSync;
    std::atomic<bool> playing { false }, song { false }, metronome { false }, recording { false }; std::atomic<double> posNow { 0 }; std::atomic<float> cpu { 0 }, peak[kInserts + 1][2], scope[512]; std::atomic<int> scopeW { 0 };
    std::atomic<int> midiTarget { -1 };                  // индекс канала для MIDI-клавиатуры
    struct RecEv { juce::String ch; int note; float vel; bool on; double pos; }; std::vector<RecEv> takeRecorded();
    bool startAudioRecord (const juce::File&); double stopAudioRecord();   // вернёт позицию начала в шагах
    std::atomic<float> inputPeak { 0 }; double sampleRate() const { return sr; } int blockSize() const { return bs; } int inputLatency = 0, outputLatency = 0;
    std::atomic<int> midiActivity { 0 };
private:
    struct Live { int ch; Ev e; }; struct Held { Node* node; int note; double left; bool fresh; }; struct RecRaw { int ch, note; float vel; bool on; double pos; };
    void push (int ch, const Ev&); void block (int n); void collect (const Plan&, double a, double b, int off, int n); void emit (const Plan&, int ch, int note, float v, double lenSteps, int off); void applyAuto (const Plan&, double pos); void clearAuto(); void rebuildTrash();
    Node::Ptr nodeFor (const juce::String& id, const juce::String& sig, std::function<Node::Ptr()> make);
    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const*, int, int, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override; void audioDeviceStopped() override {}
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    juce::Optional<PositionInfo> getPosition() const override;

    double sr = 44100, savedSr = 44100; int bs = 512, savedBs = 512; juce::CriticalSection procLock; juce::SpinLock planLock, liveLock, recLock; Plan::Ptr plan, active; std::vector<Plan::Ptr> kept;
    struct Reg { juce::String sig; Node::Ptr node; bool used = false; }; std::map<juce::String, Reg> nodes; std::map<juce::String, juce::String> stash; std::map<juce::String, DelayBuf::Ptr> delays; std::vector<juce::String> chIds;
    juce::AbstractFifo fifo { 1024 }; std::vector<Live> fifoBuf { 1024 }; std::vector<RecRaw> recs;
    std::vector<std::vector<Ev>> evs; std::vector<Held> held; juce::AudioBuffer<float> tmp, dryBuf; std::vector<juce::AudioBuffer<float>> insBuf; std::vector<char> insHot;
    struct InState { float l = 0, r = 0, av = 1, ap = 0, ac = 1, ah = 0; float sl = 0, sr = 0; Biquad lp, hp; int tail = 0; }; std::vector<InState> st;
    std::atomic<double> seekTo { -1 }; std::atomic<bool> wantPlay { false }, wantStop { false }; double pos = 0; bool oneShot = false, ended = false, fresh = true; PlayCtx cx;
    float clickPh = 0, clickEnv = 0, clickF = 0; float limEnv = 1, limHold = 1; int limLeft = 0; juce::AudioBuffer<float> lim; int limW = 0;
    std::atomic<juce::AudioFormatWriter::ThreadedWriter*> writer { nullptr }; std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writerOwn; juce::TimeSliceThread disk { "rec" }; std::atomic<double> recStart { -1 };
};
