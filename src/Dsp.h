// Kolobeat: узлы звука. Встроенные инструменты и эффекты.
#pragma once
#include "Model.h"

struct Ev { int off = 0; int type = 0; int note = 0; float vel = 0; juce::uint8 raw[3] {}; };   // тип: см. EvType
enum EvType { evOff = 0, evOn = 1, evChoke = 2, evRaw = 3, evKill = 4 };

struct PlayCtx { double bpm = 120, pos = 0, sps = 5512, sr = 44100; bool playing = false; juce::AudioPlayHead* head = nullptr; };

// Базовый узел. Параметры пишет поток интерфейса, автоматизация живёт в звуковом потоке поверх них.
struct Node : juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<Node>;
    static constexpr int kMax = 24;
    const TypeDef& def; double sr = 44100; int bs = 512;
    std::atomic<float> base[kMax] {}; float ov[kMax] {}, cur[kMax] {}; juce::uint32 ovMask = 0;
    float gl = 0, gr = 0;   // сглаженные громкости канала
    explicit Node (const TypeDef& d) : def (d) { for (size_t i = 0; i < d.params.size(); ++i) base[i] = d.params[i].def; }
    void setParams (const std::vector<float>& p) { for (size_t i = 0; i < p.size() && i < kMax; ++i) base[i].store (p[i], std::memory_order_relaxed); }
    void latch() { for (size_t i = 0; i < def.params.size(); ++i) cur[i] = (ovMask >> i) & 1 ? ov[i] : base[i].load (std::memory_order_relaxed); }
    virtual void prepare (double s, int b) { sr = s; bs = b; }
    virtual void reset() {}
    virtual int latency() const { return 0; }
    virtual bool process (juce::AudioBuffer<float>&, int n, const std::vector<Ev>*, const PlayCtx&) = 0;   // false: тишина
    virtual void automate (int i, float norm) { if (i >= 0 && i < (int) def.params.size()) { ov[i] = def.params[(size_t) i].fromNorm (norm); ovMask |= 1u << i; } }
    virtual void clearAuto() { ovMask = 0; }
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {};
    void clear() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
    float run (float x, int c = 0) { float y = b0 * x + z1[c]; z1[c] = b1 * x - a1 * y + z2[c]; z2[c] = b2 * x - a2 * y; return y; }
    enum Type { lp, hp, bp, peak, lowShelf, highShelf };
    void set (Type t, double f, double q, double gainDb, double sr);   // lp/hp: q в дБ
};
struct DelayBuf : juce::ReferenceCountedObject
{
    using Ptr = juce::ReferenceCountedObjectPtr<DelayBuf>;
    juce::AudioBuffer<float> b; int w = 0, d = 0;
    explicit DelayBuf (int delay) : d (delay) { b.setSize (2, juce::jmax (1, delay)); b.clear(); }
    void run (juce::AudioBuffer<float>& a, int n) { if (d < 1) return; for (int i = 0; i < n; ++i) { for (int c = 0; c < 2; ++c) { float* p = a.getWritePointer (c); float* q = b.getWritePointer (c); std::swap (p[i], q[w]); } if (++w >= d) w = 0; } }
};
Node::Ptr makeInstrument (const juce::String& type, const juce::String& kind);
Node::Ptr makeEffect (const juce::String& type);
struct BuiltinExtras { std::atomic<bool> mono { false }; std::atomic<Sample*> smp { nullptr }; };   // общее для встроенных инструментов
