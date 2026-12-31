// Kolobeat: данные проекта, описания параметров, пресеты, генератор «Замес».
#pragma once
#include <JuceHeader.h>
#include <map>
#include <set>
#include <vector>

inline juce::String operator""_u (const char* s, size_t n) { return juce::String::fromUTF8 (s, (int) n); }
inline juce::String U (const char* s) { return juce::String::fromUTF8 (s); }

struct ParamDef
{
    const char* key; const char* name; float lo, hi, def;
    const char* unit;   // начинается с '|': список вариантов через '|'
    bool log; const char* help;
    juce::StringArray choices() const;
    juce::String text (float v) const;
    float toNorm (float v) const;
    float fromNorm (float n) const;
};

struct TypeDef
{
    const char* id; const char* name; const char* about;
    std::vector<ParamDef> params;
    std::vector<std::pair<const char*, int>> groups;   // название, сколько параметров подряд
    int index (const char* key) const;
};

const std::vector<TypeDef>& instTypes();
const std::vector<TypeDef>& fxTypes();
const TypeDef* findInst (const juce::String& id);
const TypeDef* findFx (const juce::String& id);

struct DrumDef { const char* id; const char* name; int gm; };
const std::vector<DrumDef>& drumDefs();
int drumIndex (const juce::String& kind);

struct PresetDef { const char* name; const char* type; const char* group; const char* params; };
const std::vector<PresetDef>& presets();

struct ScaleDef { const char* id; const char* name; std::vector<int> tones; };
const std::vector<ScaleDef>& scales();
const ScaleDef& findScale (const juce::String& id);
struct ChordDef { const char* name; std::vector<int> tones; };
const std::vector<ChordDef>& chords();
juce::String noteName (int midi, bool octave = true);

constexpr int kInserts = 32, kTracks = 40, kMaxPatLen = 256;
juce::Colour paletteColour (int i);
juce::String newId();

struct PlugRef { juce::String xml, state; bool empty() const { return xml.isEmpty(); } };

struct Note { double t = 0, l = 1; int n = 60; float v = .8f; bool sel = false; };

struct Channel
{
    juce::String id, name, type { "synth" }, kind, smp, preset;
    juce::Colour color; std::vector<float> p;
    float vol = .75f, pan = 0; bool mute = false, solo = false, mono = false;
    int ins = 1, note = 60; PlugRef plug;
    float get (const char* key) const; void set (const char* key, float v);
    bool isDrum (const char* k) const { return type == "drum" && kind == k; }
};
struct Fx { juce::String id, type; bool on = true; std::vector<float> p; PlugRef plug; float mix = 1; };
struct Strip { juce::String name; float vol = .8f, pan = 0; bool mute = false, solo = false; std::vector<Fx> fx; };
struct Pattern
{
    juce::String id, name; juce::Colour color; int len = 16;
    std::map<juce::String, std::vector<float>> steps;
    std::map<juce::String, std::vector<Note>> notes;
    bool hasNotes (const juce::String& ch) const { auto i = notes.find (ch); return i != notes.end() && ! i->second.empty(); }
    bool hasSteps (const juce::String& ch) const { auto i = steps.find (ch); if (i == steps.end()) return false; for (auto v : i->second) if (v > 0) return true; return false; }
};
struct AutoClip
{
    juce::String id, name, target;   // vol|pan|cut|hp:insert, fx:<id>:<n>, ch:<id>:<n>
    std::vector<std::pair<float, float>> pts;
    float at (float x) const;
};
struct Clip { juce::String id; int tr = 0, t = 0, len = 16, off = 0; juce::String kind { "pat" }, ref; bool sel = false; };
struct Track { juce::String name; bool mute = false; int ins = 0; };

struct Project
{
    juce::String name, scale { "minor" }, genre; double bpm = 120; int swing = 0, root = 9;
    std::vector<Channel> channels; std::vector<Pattern> patterns; std::vector<Clip> clips;
    std::vector<Track> tracks; std::vector<Strip> mixer; std::vector<AutoClip> autos;
    int loopA = 0, loopB = 0;   // цикл включён, если B > A

    Channel* ch (const juce::String& id); Pattern* pat (const juce::String& id); AutoClip* autom (const juce::String& id); Fx* fx (const juce::String& id);
    int songLen() const;
    juce::var toVar (bool withPluginState) const;
    static bool fromVar (const juce::var&, Project&, juce::String& error);
};

Channel mkChannel (const juce::String& type);
Channel mkDrum (const juce::String& kind, int ins = 1, const char* params = "", float vol = .8f);
Channel mkPreset (const juce::String& name, int ins = 1, float vol = .75f);
void applyParams (const TypeDef&, std::vector<float>&, const char* text);
Fx mkFx (const juce::String& type, const char* params = "");
Pattern mkPattern (const juce::String& name, int len = 16, int colour = 0);
Project newProject();

struct GenreDef
{
    const char* id; const char* name; const char* about; int bpmLo, bpmHi, swing;
    std::vector<const char*> scale; std::vector<int> roots; std::vector<const char*> lead, chord; const char* bass;
    const char* style; const char* bstyle; double dens; const char* flags;
    std::vector<std::pair<const char*, std::vector<const char*>>> kit;
};
const std::vector<GenreDef>& genres();
Project generateBeat (const juce::String& genre, juce::int64 seed);
juce::String rerollPart (Project&, const juce::String& part, juce::int64 seed);   // beat|bass|chords|lead, вернёт id паттерна

// Сэмплы живут до конца сеанса: звуковой поток может читать их в любой момент.
struct Sample { juce::String id, name; juce::AudioBuffer<float> buf; double sr = 44100; std::vector<std::pair<float, float>> peaks; double seconds() const { return buf.getNumSamples() / sr; } };
struct SampleStore
{
    std::map<juce::String, std::unique_ptr<Sample>> items;
    Sample* get (const juce::String& id) const { auto i = items.find (id); return i == items.end() ? nullptr : i->second.get(); }
    Sample* add (const juce::String& name, juce::AudioBuffer<float>&&, double sr, juce::String id = {});
    Sample* load (const juce::File&, juce::String& error);
    juce::String toBase64 (const Sample&) const;
    Sample* fromBase64 (const juce::String& id, const juce::String& name, const juce::String& data);
};
SampleStore& samples();
juce::AudioFormatManager& audioFormats();
// Растянуть звук без смены высоты (WSOLA) и/или сдвинуть высоту без смены длины.
juce::AudioBuffer<float> stretchAudio (const juce::AudioBuffer<float>&, double sr, double ratio, double semitones);
juce::MemoryBlock projectToMidi (const Project&);
bool midiToNotes (juce::InputStream&, std::vector<Note>&);
