// Kolobeat: обновление программы. Спрашивает GitHub о свежем выпуске, скачивает его, сверяет SHA-256, заменяет себя и перезапускается.
#include "Ui.h"
#if JUCE_MAC
 #include <unistd.h>
#endif
using namespace juce;

namespace
{
const char* const kRepo = "lolcheltibottt-maker/misha-studio";
#if JUCE_MAC
const char* const kAsset = "Misha-Studio-Mac.zip";
#else
const char* const kAsset = "Misha-Studio-Windows.exe";
#endif

struct Release { String version, notes, url, sha; };
String page() { return "https://github.com/" + String (kRepo) + "/releases/latest"; }
String current() { return SystemStats::getEnvironmentVariable ("KOLOBEAT_FAKE_VERSION", KB_VERSION); }   // подмена нужна только для проверки обновления
bool newer (const String& a, const String& b)
{
    auto x = StringArray::fromTokens (a, ".", {}), y = StringArray::fromTokens (b, ".", {});
    for (int i = 0; i < jmax (x.size(), y.size()); ++i) if (x[i].getIntValue() != y[i].getIntValue()) return x[i].getIntValue() > y[i].getIntValue();
    return false;
}

// Чтение из сети в своём потоке. Соединение создаётся заранее, чтобы его можно было оборвать при закрытии окна.
struct Net : Thread
{
    WebInputStream web; Net (const String& url) : Thread ("update"), web (URL (url), false) { web.withConnectionTimeout (15000).withNumRedirectsToFollow (5).withExtraHeaders ("User-Agent: MishaStudio\r\nAccept: */*\r\n"); }
    void halt() { signalThreadShouldExit(); web.cancel(); stopThread (20000); }
    bool pull (OutputStream& out, std::atomic<double>* prog)
    {
        if (! web.connect (nullptr) || web.getStatusCode() != 200) return false; const auto total = web.getTotalLength(); int64 got = 0; HeapBlock<char> b (65536);
        while (! threadShouldExit()) { int n = web.read (b, 65536); if (n < 0) return false; if (n == 0) break; if (! out.write (b, (size_t) n)) return false; got += n; if (prog && total > 0) *prog = (double) got / (double) total; }
        return ! threadShouldExit() && got > 0 && (total <= 0 || got == total);
    }
};

// Замена программы. Пустая строка означает успех.
String install (const File& got)
{
    const auto app = File::getSpecialLocation (File::currentApplicationFile); const auto dir = app.getParentDirectory();
   #if JUCE_MAC
    if (app.getFullPathName().contains ("/AppTranslocation/") || app.getFullPathName().startsWith ("/Volumes/")) return "Сначала перетащи Misha Studio в папку «Программы» и открой оттуда"_u;
    auto box = dir.getChildFile (".misha-update-" + String::toHexString (Random::getSystemRandom().nextInt())); if (box.createDirectory().failed()) return "Нет прав на замену программы в этой папке"_u;
    auto run = [] (const StringArray& a) { ChildProcess p; return p.start (a, 0) && p.waitForProcessToFinish (120000) && p.getExitCode() == 0; };
    auto fresh = box.getChildFile ("new").getChildFile ("Misha Studio.app"), old = box.getChildFile ("old.app");
    if (! run ({ "/usr/bin/ditto", "-x", "-k", got.getFullPathName(), box.getChildFile ("new").getFullPathName() }) || ! fresh.isDirectory() || ! run ({ "/usr/bin/codesign", "--verify", "--deep", "--strict", fresh.getFullPathName() })) { box.deleteRecursively(); return "Скачанный файл повреждён, попробуй ещё раз"_u; }
    if (! app.moveFileTo (old)) { box.deleteRecursively(); return "Mac не разрешил заменить программу. Скачай новую версию вручную"_u; }
    if (! fresh.moveFileTo (app)) { old.moveFileTo (app); box.deleteRecursively(); return "Не удалось поставить новую версию, старая на месте"_u; }
    ChildProcess p; p.start ({ "/bin/sh", "-c", "while kill -0 \"$1\" 2>/dev/null; do sleep 0.2; done; rm -rf \"$2\"; open \"$3\"", "sh", String (getpid()), box.getFullPathName(), app.getFullPathName() }, 0);
   #else
    auto fresh = dir.getChildFile (app.getFileNameWithoutExtension() + ".new.exe"), old = dir.getChildFile (app.getFileNameWithoutExtension() + ".old.exe"); fresh.deleteFile(); old.deleteFile();
    if (! got.copyFileTo (fresh)) { fresh.deleteFile(); return "Нет прав на замену программы в этой папке"_u; }
    if (! app.moveFileTo (old)) { fresh.deleteFile(); return "Не удалось заменить программу, старая на месте"_u; }
    if (! fresh.moveFileTo (app)) { old.moveFileTo (app); fresh.deleteFile(); return "Не удалось поставить новую версию, старая на месте"_u; }
    if (! app.startAsProcess ("--updated")) return "Новая версия на месте. Закрой программу и открой её снова"_u;
   #endif
    return {};
}

bool testing = false;
void say (const String& s, bool bad) { S->toast (s); if (testing && bad) { std::cerr << s << std::endl; JUCEApplication::getInstance()->setApplicationReturnValue (1); JUCEApplication::getInstance()->quit(); } }

struct UpdateBox final : Component, Net
{
    Release r; Btn go { "Обновить"_u, "Скачать новую версию и перезапустить программу"_u, Btn::hot }, later { "Позже"_u, "Напомню при следующем запуске"_u }, web2 { "Скачать вручную"_u, "Открыть страницу с файлами в браузере"_u }; std::atomic<double> prog { 0 }; double shown = 0; ProgressBar bar { shown }; String error; bool busy = false;
    struct Tick : Timer { std::function<void()> f; void timerCallback() override { f(); } } tick;
    UpdateBox (const Release& x) : Net (x.url), r (x)
    {
        addAndMakeVisible (go); addAndMakeVisible (later); addChildComponent (web2); addChildComponent (bar); bar.setColour (ProgressBar::foregroundColourId, col::gold); bar.setColour (ProgressBar::backgroundColourId, col::dark); tick.f = [this] { shown = prog; };
        later.onClick = [] { closeSheet(); }; web2.onClick = [] { URL (page()).launchInDefaultBrowser(); }; go.onClick = [this] { begin(); };
    }
    ~UpdateBox() override { halt(); }
    void begin() { if (busy) return; busy = true; error.clear(); go.setVisible (false); bar.setVisible (true); tick.startTimerHz (20); repaint(); startThread(); }
    void resized() override { auto b = getLocalBounds().removeFromBottom (40); bar.setBounds (b.withTrimmedRight (140)); go.setBounds (b.removeFromLeft (150)); web2.setBounds (go.getBounds().withWidth (180)); later.setBounds (getLocalBounds().removeFromBottom (40).removeFromRight (120)); }
    void paint (Graphics& g) override { g.setColour (error.isEmpty() ? col::ink : col::rasp); g.setFont (uiFont (15)); g.drawFittedText (error.isNotEmpty() ? error : busy ? "Скачиваю. Трек сохраню, программа перезапустится сама."_u : r.notes, getLocalBounds().withTrimmedBottom (52), Justification::topLeft, 7, 1.f); }
    void run() override
    {
        TemporaryFile tmp (kAsset); bool ok = false; { FileOutputStream o (tmp.getFile()); ok = o.openedOk() && pull (o, &prog); o.flush(); ok = ok && o.getStatus().wasOk(); } if (threadShouldExit()) return;
        String e; if (! ok) e = "Не скачалось. Проверь интернет"_u; else if (SHA256 (tmp.getFile()).toHexString() != r.sha) e = "Скачанный файл повреждён, попробуй позже"_u;
        if (e.isEmpty()) { WaitableEvent saved; MessageManager::callAsync ([&saved] { S->stop(); S->autosave (true); saved.signal(); }); if (! saved.wait (10000)) e = "Не удалось сохранить трек, обновление отложено"_u; }
        if (e.isEmpty()) e = install (tmp.getFile());
        Component::SafePointer<UpdateBox> me (this); MessageManager::callAsync ([me, e] { if (e.isEmpty()) { JUCEApplication::getInstance()->systemRequestedQuit(); return; } if (! me) return; me->tick.stopTimer(); me->error = e; me->bar.setVisible (false); me->web2.setVisible (true); me->repaint(); say (e, true); });
    }
};

struct Checker final : Net, Timer
{
    bool manual; Release found; Checker (bool m) : Net ("https://api.github.com/repos/" + String (kRepo) + "/releases/latest"), manual (m) { startThread(); }
    ~Checker() override { stopTimer(); halt(); }
    void run() override
    {
        MemoryOutputStream o; const bool ok = pull (o, nullptr); if (threadShouldExit()) return; auto v = ok ? JSON::parse (o.toUTF8()) : var(); Release r; r.version = v["tag_name"].toString().trimCharactersAtStart ("v"); r.notes = v["body"].toString().replace ("\r", "").trim().substring (0, 500);
        if (auto* a = v["assets"].getArray()) for (auto& x : *a) if (x["name"].toString() == kAsset) { r.url = x["browser_download_url"].toString(); r.sha = x["digest"].toString().fromFirstOccurrenceOf ("sha256:", false, true); }
        const bool good = r.version.isNotEmpty() && r.sha.length() == 64 && r.url.startsWith ("https://github.com/" + String (kRepo) + "/releases/download/");
        MessageManager::callAsync ([this, r, good, alive = std::weak_ptr<int> (life)] { if (alive.expired()) return; if (! good) { if (manual || testing) say ("Не удалось узнать о новой версии. Проверь интернет"_u, true); return; } if (! newer (r.version, current())) { if (manual || testing) say ("У тебя самая новая версия: "_u + current(), true); return; } found = r; startTimer (300); });
    }
    // Не мешаем: ждём, пока закроют другое окно и остановят музыку.
    void timerCallback() override
    {
        if (! manual && (currentSheet() || S->playing())) return; stopTimer(); if (found.notes.isEmpty()) found.notes = "Стало лучше и стабильнее."_u;
        auto b = std::make_unique<UpdateBox> (found); auto* raw = b.get(); showSheet (std::make_unique<Sheet> ("Вышла новая версия"_u, "Misha Studio "_u + found.version + ". Треки и настройки останутся на месте."_u, std::move (b), 520, 330)); if (testing) raw->begin();
    }
    std::shared_ptr<int> life = std::make_shared<int> (0);
};
std::unique_ptr<Checker> checker;
}

void checkUpdates (bool manual, bool test) { testing = test; checker.reset(); checker = std::make_unique<Checker> (manual); if (manual && ! test) S->toast ("Проверяю обновления..."_u); }
void stopUpdates() { checker.reset(); }
void finishUpdate()
{
    // Прошлая копия программы удаляется, когда старый процесс закроется. Заодно ждём, пока он допишет настройки.
   #if JUCE_WINDOWS
    auto app = File::getSpecialLocation (File::currentApplicationFile); auto old = app.getSiblingFile (app.getFileNameWithoutExtension() + ".old.exe"); for (int i = 0; i < 75 && old.existsAsFile() && ! old.deleteFile(); ++i) Thread::sleep (200);
   #endif
}
String appVersion() { return KB_VERSION; }
