// Kolobeat: общее для интерфейса. Состояние студии, цвета, кнопки, ручки.
#pragma once
#include "../Engine.h"
#include "BinaryData.h"

namespace col
{
const juce::Colour bg { 0xff24121b }, pan { 0xff341c29 }, pan2 { 0xff472838 }, line { 0xff5d384a }, ink { 0xfffff0dc }, mut { 0xffd0b0ae }, gold { 0xffffb938 }, rasp { 0xffff5d73 }, teal { 0xff4fd0c4 }, dark { 0xff1a0c13 };
}
juce::Font uiFont (float size, int weight = 400);
juce::Font headFont (float size);
juce::String lower (const juce::String&);   // нижний регистр и для кириллицы
void drawText (juce::Graphics&, const juce::String&, juce::Rectangle<int>, float size, juce::Colour, juce::Justification = juce::Justification::centredLeft, int weight = 400);
juce::Drawable* logo();
juce::Path iconPath (const juce::String& name);
int latinKey (const juce::KeyPress&);   // буква клавиши независимо от русской раскладки

enum Tab { tSong, tRoll, tMix };
enum Tool { toDraw, toSelect, toErase, toCut };

struct Studio
{
    Project P; std::unique_ptr<Engine> eng; juce::AudioDeviceManager dev; std::unique_ptr<juce::PropertiesFile> prefs; juce::File dataDir, file;
    juce::String curCh, curPat, brush; juce::String brushKind { "pat" }; int curIns = 1; bool inspIns = false; Tab tab = tSong; Tool tool = toDraw; double snap = 1; bool lockScale = true; int chord = 0; double lastLen = 2;
    std::vector<juce::String> undoS, redoS; juce::String lastSnap; bool dirty = false; std::function<void()> refresh, onToast; juce::String toastText; juce::uint32 toastAt = 0; bool exported = false; int keysPlayed = 0, pluginsOpened = 0;
    Studio(); ~Studio();
    Channel* ch() { return P.ch (curCh); } Pattern* pat() { return P.pat (curPat); }
    void touch(); void commit(); void undo(); void redo(); void restore (const juce::String&);
    void setProject (Project, const juce::File& f = {}); void toast (const juce::String&);
    void play(); void stop(); bool playing() const { return eng->playing; } void setSong (bool);
    juce::String serialize(); bool openText (const juce::String&, const juce::File&); void autosave (bool withPlugins);
    void saveAs (bool ask); void open(); void openFile (const juce::File&); void exportAudio (int kind); void exportTo (int kind, juce::File); void exportMidi(); void importAudio(); void dropFile (const juce::File&, int track, int step);
    void selectChannel (const juce::String&); int freeInsert() const; Channel& addChannel (Channel); void addPluginChannel (const juce::PluginDescription&); void addPluginFx (int ins, const juce::PluginDescription&); void openPlugin (const juce::String& id);
    void automate (const juce::String& target, const juce::String& name, float norm); juce::String targetName (const juce::String& target);
    void recordMic (bool on); bool micOn = false; juce::File micFile; double micFrom = 0; void takeNotes(); std::map<juce::String, std::pair<double, float>> recOn;
    int pref (const char* k, int d) const { return prefs->getIntValue (k, d); }
};
extern Studio* S;
std::vector<Note>& notesOf (Pattern&, const Channel&);   // шаги превращаются в ноты при первой правке

struct Look : juce::LookAndFeel_V4
{
    Look(); juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override; juce::Font getPopupMenuFont() override { return uiFont (15); } juce::Font getAlertWindowMessageFont() override { return uiFont (15); } juce::Font getAlertWindowTitleFont() override { return headFont (18); } juce::Font getAlertWindowFont() override { return uiFont (15); } juce::Font getTextButtonFont (juce::TextButton&, int) override { return uiFont (14); }
    void drawPopupMenuBackground (juce::Graphics&, int, int) override; void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int, int, int, int, bool, int, int, bool, bool) override; void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override; int getDefaultScrollbarWidth() override { return 10; }
};

struct Btn : juce::Button
{
    enum Kind { plain, hot, learn, flat, round }; Kind kind; juce::String icon; juce::Colour onCol { col::gold }; bool arrow = false; float fs = 14;
    Btn (const juce::String& text, const juce::String& help, Kind k = plain, const juce::String& ic = {}) : Button (text), kind (k), icon (ic) { setButtonText (text); setHelpText (help); setTitle (text.isEmpty() ? help.upToFirstOccurrenceOf (".", false, false) : text); setWantsKeyboardFocus (false); }
    int fit() const { return (icon.isEmpty() ? 0 : 24) + (getButtonText().isEmpty() ? 12 : 22 + juce::GlyphArrangement::getStringWidthInt (uiFont (fs, 600), getButtonText())) + (arrow ? 14 : 0); }
    void paintButton (juce::Graphics&, bool, bool) override;
};
struct Knob : juce::Component
{
    ParamDef def; std::function<float()> get; std::function<void (float)> set; juce::String target; float from = 0; bool small = false; bool moved = false;
    Knob (const ParamDef& d, std::function<float()> g, std::function<void (float)> s, const juce::String& automation = {});
    void paint (juce::Graphics&) override; void mouseDown (const juce::MouseEvent&) override; void mouseDrag (const juce::MouseEvent&) override; void mouseUp (const juce::MouseEvent&) override; void mouseDoubleClick (const juce::MouseEvent&) override; void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override; void menu(); void put (float);
};
void pickMenu (juce::Component* at, const juce::StringArray& items, int ticked, std::function<void (int)> done, const juce::StringArray& headers = {});
void askText (const juce::String& title, const juce::String& value, std::function<void (juce::String)> ok);
void confirm (const juce::String& title, const juce::String& text, const juce::String& yes, std::function<void()> ok);

// Диалог поверх окна: затемнение, заголовок с Колобитом, содержимое.
struct Sheet : juce::Component
{
    juce::String title, sub; int w, h; std::function<void()> onClose; std::unique_ptr<juce::Component> body; Btn x { "", "Закрыть"_u, Btn::flat, "x" };
    Sheet (const juce::String& t, const juce::String& s, std::unique_ptr<juce::Component> b, int width, int height);
    void paint (juce::Graphics&) override; void resized() override; void mouseDown (const juce::MouseEvent&) override; juce::Rectangle<int> card() const;
};
void showSheet (std::unique_ptr<Sheet>); void closeSheet(); Sheet* currentSheet();

struct View : juce::Component { virtual void tick() {} virtual void sync() {} };
std::unique_ptr<View> makeSong(); std::unique_ptr<View> makeRoll(); std::unique_ptr<View> makeMixer(); std::unique_ptr<View> makeRack(); std::unique_ptr<View> makeInspector(); std::unique_ptr<View> makeBrowser();
void fxMenu (juce::Component* at, int insert); void instrumentMenu (juce::Component* at);
void showLearn (int tab = 0); void showZames(); void showGame(); void showWelcome(); void showPlugins(); void showAudio(); void startLesson (const juce::String& id); void coachTick();
juce::Component* findUi (const juce::String& id);   // по componentID, для уроков
juce::Component* mainView(); void setTab (Tab); juce::StringArray wantedSteps(); extern juce::String wantChannel;
bool rollKey (const juce::KeyPress&); bool songKey (const juce::KeyPress&);
// Обновления
void checkUpdates (bool manual, bool test = false); void stopUpdates(); void finishUpdate(); juce::String appVersion();
