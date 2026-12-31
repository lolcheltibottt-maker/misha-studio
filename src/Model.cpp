#include "Model.h"
using namespace juce;

//==============================================================================  Параметры
StringArray ParamDef::choices() const { StringArray a; if (unit[0] == '|') { a.addTokens (U (unit + 1), "|", ""); } return a; }
float ParamDef::toNorm (float v) const { v = jlimit (lo, hi, v); return log ? std::log (v / lo) / std::log (hi / lo) : (v - lo) / (hi - lo); }
float ParamDef::fromNorm (float n) const { n = jlimit (0.f, 1.f, n); float v = log ? lo * std::pow (hi / lo, n) : lo + n * (hi - lo); if (unit[0] == '|') v = std::round (v); return v; }
String ParamDef::text (float v) const
{
    if (unit[0] == '|') return choices()[roundToInt (v)];
    auto u = U (unit);
    if (u == "%") return String (roundToInt (v * 100)) + "%";
    if (u == "Гц"_u && v >= 1000) return String (v / 1000, 1) + " кГц"_u;
    if (u == "с"_u && v < 1) return String (roundToInt (v * 1000)) + " мс"_u;
    int dec = (hi - lo) > 40 || u == "шаг"_u || u == "пт"_u ? 0 : 1; if (std::abs (v) < 1 && dec) dec = 2;
    return String (v, dec) + (u.isEmpty() ? "" : (u.startsWith (":") || u == "×"_u ? u : " " + u));
}
int TypeDef::index (const char* key) const { for (size_t i = 0; i < params.size(); ++i) if (std::strcmp (params[i].key, key) == 0) return (int) i; return -1; }

#define WN "|Синус|Треуг.|Пила|Квадрат"
const std::vector<TypeDef>& instTypes()
{
    static const std::vector<TypeDef> t {
        { "drum", "Барабан", "Синтезированный удар", {
            { "pitch", "Высота", -24, 24, 0, "пт", false, "Выше или ниже, в полутонах" }, { "decay", "Длина", .2f, 3, 1, "×", true, "Короткий щелчок или длинный хвост" },
            { "tone", "Яркость", 0, 1, .5f, "%", false, "Глухой или звонкий" }, { "drive", "Перегруз", 0, 1, 0, "%", false, "Добавляет хрипа и веса" } }, { { "Звук", 4 } } },
        { "synth", "Синтезатор", "Две волны, фильтр, колебания", {
            { "w1", "Волна 1", 0, 3, 2, WN, false, "Форма первой волны" }, { "w2", "Волна 2", 0, 3, 2, WN, false, "Форма второй волны" }, { "mix", "Баланс", 0, 1, .3f, "%", false, "Слева первая волна, справа вторая" }, { "semi", "Сдвиг 2", -24, 24, 0, "пт", false, "Сдвиг второй волны в полутонах" },
            { "det", "Расстрой", 0, 60, 12, "ц", false, "Делает звук шире и толще" }, { "uni", "Голоса", 1, 7, 1, "", false, "Сколько копий играет сразу" }, { "sub", "Саб", 0, 1, 0, "%", false, "Бас на октаву ниже" }, { "noise", "Шум", 0, 1, 0, "%", false, "Добавляет шипение" },
            { "cut", "Срез", 60, 18000, 6000, "Гц", true, "Главная ручка: глухо или ярко" }, { "res", "Резонанс", 0, 20, 1, "", false, "Кислотный свист" }, { "fenv", "Удар", 0, 1, .2f, "%", false, "Фильтр открывается в начале ноты" }, { "fdec", "Спад удара", .02f, 2, .25f, "с", true, "Как быстро фильтр закрывается" },
            { "a", "Атака", .002f, 3, .005f, "с", true, "Как плавно нота появляется" }, { "d", "Спад", .02f, 4, .3f, "с", true, "Как быстро падает после удара" }, { "s", "Удержание", 0, 1, .7f, "%", false, "Громкость, пока нота держится" }, { "r", "Затухание", .01f, 5, .2f, "с", true, "Хвост после конца ноты" },
            { "lfoR", "Скорость", .05f, 14, 4, "Гц", true, "Скорость колебаний" }, { "lfoF", "Фильтр", 0, 1, 0, "%", false, "Качать фильтр: вау-вау" }, { "lfoP", "Вибрато", 0, 1, 0, "%", false, "Качать высоту ноты" }, { "glide", "Глайд", 0, 1, 0, "%", false, "Высота плавно скользит от ноты к ноте" } },
            { { "Волны", 8 }, { "Фильтр", 4 }, { "Огибающая", 4 }, { "Колебания", 4 } } },
        { "fm", "FM-синт", "Колокола, электропиано, металл", {
            { "ratio", "Отношение", .5f, 14, 2, "×", false, "Целые числа: чисто, дробные: колокол" }, { "index", "Яркость", 0, 12, 3, "", false, "Сколько звона добавить" }, { "idec", "Спад звона", .02f, 4, .4f, "с", true, "Как быстро звон гаснет" }, { "fbk", "Тремоло", 0, 1, 0, "%", false, "Дрожание громкости" },
            { "a", "Атака", .002f, 3, .004f, "с", true, "Как плавно нота появляется" }, { "d", "Спад", .02f, 6, 1.2f, "с", true, "Как быстро падает" }, { "s", "Удержание", 0, 1, .2f, "%", false, "Громкость, пока нота держится" }, { "r", "Затухание", .01f, 5, .4f, "с", true, "Хвост после конца ноты" } },
            { { "Модуляция", 4 }, { "Огибающая", 4 } } },
        { "pluck", "Струна", "Гитара и другие щипковые", {
            { "damp", "Звон", 0, 1, .7f, "%", false, "Как долго звенит струна" }, { "bright", "Яркость", .05f, 1, .6f, "%", false, "Мягкий палец или медиатор" }, { "body", "Корпус", 0, 1, .3f, "%", false, "Гул деревянного корпуса" }, { "r", "Затухание", .02f, 3, .3f, "с", true, "Хвост после конца ноты" } }, { { "Струна", 4 } } },
        { "sample", "Сэмплер", "Играет твой звуковой файл", {
            { "pitch", "Высота", -24, 24, 0, "пт", false, "Сдвиг в полутонах" }, { "start", "Начало", 0, .95f, 0, "%", false, "Откуда играть" }, { "end", "Конец", .05f, 1, 1, "%", false, "Где остановиться" }, { "rev", "Наоборот", 0, 1, 0, "|Нет|Да", false, "Играть задом наперёд" }, { "hold", "Режим", 0, 1, 0, "|Целиком|По ноте", false, "Играть весь сэмпл или пока держится нота" },
            { "a", "Атака", .001f, 2, .001f, "с", true, "Плавное начало" }, { "r", "Затухание", .005f, 3, .05f, "с", true, "Плавный конец" }, { "cut", "Срез", 60, 20000, 20000, "Гц", true, "Глухо или ярко" } }, { { "Сэмпл", 5 }, { "Огибающая", 3 } } },
        { "plugin", "Плагин", "Сторонний инструмент VST3 или AU", {}, {} } };
    return t;
}
const std::vector<TypeDef>& fxTypes()
{
    static const std::vector<TypeDef> t {
        { "eq", "Эквалайзер", "Поднимает или убирает низ, середину и верх", { { "low", "Низ", -18, 18, 0, "дБ", false, "Громкость баса ниже 120 Гц" }, { "mid", "Середина", -18, 18, 0, "дБ", false, "Громкость выбранной средней частоты" }, { "mf", "Частота", 200, 6000, 1000, "Гц", true, "Какую середину крутим" }, { "high", "Верх", -18, 18, 0, "дБ", false, "Громкость звона и воздуха выше 6 кГц" } }, {} },
        { "comp", "Компрессор", "Выравнивает громкость: тихое ближе к громкому", { { "thr", "Порог", -50, 0, -20, "дБ", false, "С какой громкости начинать сжимать" }, { "ratio", "Сила", 1, 20, 4, ":1", false, "Насколько сильно сжимать" }, { "att", "Атака", .001f, .2f, .01f, "с", true, "Как быстро срабатывает" }, { "rel", "Возврат", .03f, 1, .2f, "с", true, "Как быстро отпускает" }, { "gain", "Усиление", 0, 18, 0, "дБ", false, "Добавить громкости после сжатия" } }, {} },
        { "reverb", "Реверб", "Эхо комнаты или большого зала", { { "size", "Размер", .3f, 6, 2, "с", false, "Маленькая комната или собор" }, { "cut", "Срез низа", 20, 1200, 250, "Гц", true, "Убирает гул из эха" }, { "mix", "Смесь", 0, 1, .25f, "%", false, "Сколько эха добавить" } }, {} },
        { "delay", "Дилей", "Повторы звука в темп трека", { { "time", "Время", 1, 8, 3, "шаг", false, "Через сколько шагов повтор" }, { "fb", "Повторы", 0, .9f, .4f, "%", false, "Сколько раз повторить" }, { "tone", "Тон", 400, 12000, 3500, "Гц", true, "Чем меньше, тем глуше повторы" }, { "mix", "Смесь", 0, 1, .25f, "%", false, "Громкость повторов" } }, {} },
        { "dist", "Дисторшн", "Хрип и перегруз, делает звук злее", { { "drive", "Перегруз", 0, 1, .3f, "%", false, "Сила искажения" }, { "tone", "Тон", 500, 18000, 9000, "Гц", true, "Срезает резкий верх" }, { "mix", "Смесь", 0, 1, .6f, "%", false, "Сколько искажённого звука" } }, {} },
        { "filter", "Фильтр", "Делает звук глухим или тонким, как из-за стены", { { "type", "Тип", 0, 2, 0, "|Низ|Верх|Полоса", false, "Что пропускать" }, { "cut", "Срез", 40, 18000, 1200, "Гц", true, "Граница фильтра" }, { "res", "Резонанс", 0, 18, 1, "", false, "Свист на границе" }, { "rate", "Скорость", .05f, 12, 1, "Гц", true, "Скорость качания" }, { "depth", "Качание", 0, 1, 0, "%", false, "Фильтр сам ходит туда-сюда" } }, {} },
        { "chorus", "Хорус", "Будто играют несколько инструментов сразу", { { "rate", "Скорость", .1f, 6, .8f, "Гц", true, "Скорость колебаний" }, { "depth", "Глубина", 0, 1, .4f, "%", false, "Насколько плывёт звук" }, { "mix", "Смесь", 0, 1, .4f, "%", false, "Сколько эффекта" } }, {} },
        { "crush", "Биткрашер", "Звук старой приставки, грязь для лоу-фая", { { "bits", "Биты", 2, 12, 6, "", false, "Меньше бит: грязнее" }, { "tone", "Тон", 500, 18000, 7000, "Гц", true, "Срезает песок сверху" }, { "mix", "Смесь", 0, 1, .5f, "%", false, "Сколько эффекта" } }, {} },
        { "pump", "Сайдчейн", "Звук приседает на каждый удар, как в хаусе", { { "depth", "Глубина", 0, 1, .7f, "%", false, "Насколько тихо в момент удара" }, { "rel", "Возврат", .2f, 1, .7f, "%", false, "Как долго возвращается громкость" } }, {} },
        { "limit", "Лимитер", "Делает громче и не даёт перегрузить", { { "gain", "Громче", 0, 24, 4, "дБ", false, "На сколько поднять громкость" }, { "ceil", "Потолок", -12, 0, -1, "дБ", false, "Громче этого звук не станет" }, { "rel", "Возврат", .02f, 1, .12f, "с", true, "Как быстро отпускает" } }, {} },
        { "width", "Стерео", "Сужает или расширяет звук по сторонам", { { "width", "Ширина", 0, 2, 1.3f, "%", false, "0 это моно, 200 это очень широко" }, { "mono", "Моно-бас", 20, 400, 120, "Гц", true, "Ниже этой частоты всё по центру" } }, {} },
        { "plugin", "Плагин", "Сторонний эффект VST3 или AU", {}, {} } };
    return t;
}
static const TypeDef* findIn (const std::vector<TypeDef>& v, const String& id) { for (auto& t : v) if (id == t.id) return &t; return nullptr; }
const TypeDef* findInst (const String& id) { return findIn (instTypes(), id); }
const TypeDef* findFx (const String& id) { return findIn (fxTypes(), id); }

const std::vector<DrumDef>& drumDefs()
{
    static const std::vector<DrumDef> d { { "kick", "Кик", 36 }, { "808", "Бас 808", 35 }, { "snare", "Снейр", 38 }, { "clap", "Клэп", 39 }, { "hat", "Хэт", 42 }, { "ohat", "Открытый хэт", 46 }, { "perc", "Перкуссия", 63 }, { "rim", "Римшот", 37 }, { "snap", "Щелчок", 39 }, { "shaker", "Шейкер", 70 }, { "tom", "Том", 45 }, { "cowbell", "Ковбелл", 56 }, { "crash", "Крэш", 49 } };
    return d;
}
int drumIndex (const String& k) { auto& d = drumDefs(); for (size_t i = 0; i < d.size(); ++i) if (k == d[i].id) return (int) i; return -1; }

const std::vector<PresetDef>& presets()
{
    static const std::vector<PresetDef> p {
        { "Жирный бас", "synth", "Бас", "w1=2 w2=3 mix=.4 semi=-12 det=8 sub=.5 cut=380 res=5 fenv=.45 fdec=.22 d=.4 s=.6 r=.08" },
        { "Саб", "synth", "Бас", "w1=0 w2=1 mix=.25 det=0 cut=700 fenv=0 s=.9 d=.5 r=.08" },
        { "Рис-бас", "synth", "Бас", "w1=2 w2=2 mix=.5 det=28 uni=3 sub=.5 cut=900 res=3 fenv=.1 s=.9 r=.1 lfoR=1.2 lfoF=.3" },
        { "Кислота", "synth", "Бас", "w1=2 mix=0 cut=420 res=16 fenv=.6 fdec=.18 d=.25 s=.3 r=.06 glide=.25" },
        { "Донк", "fm", "Бас", "ratio=1 index=6 idec=.12 d=.35 s=.1 r=.08" },
        { "Тёплый пад", "synth", "Пады", "w1=2 w2=1 mix=.4 semi=12 det=18 uni=5 cut=1500 fenv=.1 a=.5 d=1 s=.8 r=1.2 lfoR=.2 lfoF=.15" },
        { "Стеклянный пад", "synth", "Пады", "w1=1 w2=0 mix=.5 semi=19 det=10 uni=3 cut=5000 a=.35 s=.8 r=1.6 noise=.06" },
        { "Супер-пила", "synth", "Аккорды", "w1=2 w2=2 mix=.3 semi=12 det=26 uni=7 cut=7500 fenv=.15 d=.6 s=.7 r=.25" },
        { "Хаус-стэб", "synth", "Аккорды", "w1=2 w2=3 mix=.4 det=14 uni=3 cut=1100 res=3 fenv=.5 fdec=.18 d=.25 s=.15 r=.15" },
        { "Электропиано", "fm", "Аккорды", "ratio=1 index=1.6 idec=.7 a=.004 d=1.8 s=.3 r=.5 fbk=.15" },
        { "Орган", "synth", "Аккорды", "w1=0 w2=0 mix=.45 semi=12 det=3 sub=.5 cut=9000 fenv=0 d=.1 s=1 r=.08 lfoR=6 lfoP=.06" },
        { "Лид-пила", "synth", "Мелодии", "w1=2 w2=3 mix=.35 det=14 uni=3 cut=4500 res=2 fenv=.25 d=.3 s=.7 r=.2 lfoR=5.5 lfoP=.1" },
        { "8-бит", "synth", "Мелодии", "w1=3 mix=0 det=0 cut=12000 fenv=0 d=.15 s=.5 r=.05" },
        { "Свист", "synth", "Мелодии", "w1=0 w2=1 mix=.2 det=4 cut=6000 a=.03 s=.85 r=.2 lfoR=5 lfoP=.25 noise=.04 glide=.15" },
        { "Колокольчик", "fm", "Мелодии", "ratio=3.5 index=3 idec=.5 d=1.6 s=0 r=1.2" },
        { "Музыкальная шкатулка", "fm", "Мелодии", "ratio=7 index=1.4 idec=.15 d=1.1 s=0 r=1" },
        { "Гитара", "pluck", "Струны", "damp=.75 bright=.55 body=.5 r=.35" },
        { "Кото", "pluck", "Струны", "damp=.55 bright=.95 body=.1 r=.6" },
        { "Мягкая струна", "pluck", "Струны", "damp=.8 bright=.2 body=.6 r=.4" } };
    return p;
}
const std::vector<ScaleDef>& scales()
{
    static const std::vector<ScaleDef> s { { "minor", "Минор", { 0, 2, 3, 5, 7, 8, 10 } }, { "major", "Мажор", { 0, 2, 4, 5, 7, 9, 11 } }, { "harm", "Гармонический минор", { 0, 2, 3, 5, 7, 8, 11 } }, { "dorian", "Дорийский", { 0, 2, 3, 5, 7, 9, 10 } }, { "phryg", "Фригийский", { 0, 1, 3, 5, 7, 8, 10 } }, { "pent", "Минорная пентатоника", { 0, 3, 5, 7, 10 } }, { "blues", "Блюз", { 0, 3, 5, 6, 7, 10 } }, { "chrom", "Все ноты", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } } };
    return s;
}
const ScaleDef& findScale (const String& id) { for (auto& s : scales()) if (id == s.id) return s; return scales()[0]; }
const std::vector<ChordDef>& chords()
{
    static const std::vector<ChordDef> c { { "Одна нота", { 0 } }, { "Мажор", { 0, 4, 7 } }, { "Минор", { 0, 3, 7 } }, { "Септ", { 0, 4, 7, 10 } }, { "Большой мажорный", { 0, 4, 7, 11 } }, { "Малый минорный", { 0, 3, 7, 10 } }, { "Sus2", { 0, 2, 7 } }, { "Sus4", { 0, 5, 7 } }, { "Уменьшенный", { 0, 3, 6 } }, { "Квинта", { 0, 7, 12 } } };
    return c;
}
String noteName (int m, bool octave)
{
    static const char* n[] { "До", "До♯", "Ре", "Ре♯", "Ми", "Фа", "Фа♯", "Соль", "Соль♯", "Ля", "Ля♯", "Си" };
    return U (n[((m % 12) + 12) % 12]) + (octave ? " " + String (m / 12 - 1) : String());
}
Colour paletteColour (int i)
{
    static const uint32 c[] { 0xffffb938, 0xffff5d73, 0xff4fd0c4, 0xffff8f4d, 0xff8fc7ff, 0xfff49ac1, 0xffc9e265, 0xffffd9a0, 0xffe07be0, 0xff7fe0a0 };
    return Colour (c[((i % 10) + 10) % 10]);
}
String newId() { return String::toHexString (Random::getSystemRandom().nextInt64()).retainCharacters ("0123456789abcdef").paddedLeft ('0', 16); }

//==============================================================================  Проект
float Channel::get (const char* k) const { auto* d = findInst (type); int i = d ? d->index (k) : -1; return i >= 0 && i < (int) p.size() ? p[(size_t) i] : 0; }
void Channel::set (const char* k, float v) { auto* d = findInst (type); int i = d ? d->index (k) : -1; if (i >= 0 && i < (int) p.size()) p[(size_t) i] = v; }
float AutoClip::at (float x) const
{
    if (pts.empty()) return .5f; if (x <= pts[0].first) return pts[0].second;
    for (size_t i = 1; i < pts.size(); ++i) if (x <= pts[i].first) { auto a = pts[i - 1], b = pts[i]; return b.first <= a.first ? b.second : a.second + (b.second - a.second) * (x - a.first) / (b.first - a.first); }
    return pts.back().second;
}
Channel* Project::ch (const String& id) { for (auto& c : channels) if (c.id == id) return &c; return nullptr; }
Pattern* Project::pat (const String& id) { for (auto& c : patterns) if (c.id == id) return &c; return nullptr; }
AutoClip* Project::autom (const String& id) { for (auto& c : autos) if (c.id == id) return &c; return nullptr; }
Fx* Project::fx (const String& id) { for (auto& m : mixer) for (auto& f : m.fx) if (f.id == id) return &f; return nullptr; }
int Project::songLen() const { int m = 1; for (auto& c : clips) m = jmax (m, c.t + c.len); return (m + 15) / 16 * 16; }

static std::vector<float> defaults (const TypeDef& d) { std::vector<float> v; for (auto& p : d.params) v.push_back (p.def); return v; }
void applyParams (const TypeDef& d, std::vector<float>& p, const char* text)
{
    for (auto& tok : StringArray::fromTokens (text, " ", "")) { int i = d.index (tok.upToFirstOccurrenceOf ("=", false, false).toRawUTF8()); if (i >= 0) p[(size_t) i] = tok.fromFirstOccurrenceOf ("=", false, false).getFloatValue(); }
}
Channel mkChannel (const String& type) { Channel c; c.id = newId(); c.type = type; c.name = "Канал"_u; c.color = paletteColour (0); c.p = defaults (*findInst (type)); return c; }
Channel mkDrum (const String& kind, int ins, const char* params, float vol)
{
    auto c = mkChannel ("drum"); int i = jmax (0, drumIndex (kind)); c.kind = drumDefs()[(size_t) i].id; c.name = U (drumDefs()[(size_t) i].name); c.ins = ins; c.vol = vol; c.color = paletteColour (i); applyParams (*findInst ("drum"), c.p, params); return c;
}
Channel mkPreset (const String& name, int ins, float vol)
{
    int i = 0; auto& all = presets(); for (size_t k = 0; k < all.size(); ++k) if (U (all[k].name) == name) i = (int) k;
    auto& q = all[(size_t) i]; auto c = mkChannel (q.type); c.name = c.preset = U (q.name); c.ins = ins; c.vol = vol; c.mono = U (q.group) == "Бас"_u; c.note = c.mono ? 36 : 60; c.color = paletteColour (i); applyParams (*findInst (q.type), c.p, q.params); return c;
}
Fx mkFx (const String& type, const char* params) { Fx f; f.id = newId(); f.type = type; auto* d = findFx (type); f.p = defaults (*d); applyParams (*d, f.p, params); return f; }
Pattern mkPattern (const String& name, int len, int colour) { Pattern p; p.id = newId(); p.name = name; p.len = len; p.color = paletteColour (colour); return p; }
static void emptyBoards (Project& P)
{
    P.mixer.clear(); P.tracks.clear();
    for (int i = 0; i <= kInserts; ++i) { Strip s; s.name = i ? "Канал "_u + String (i) : "Мастер"_u; P.mixer.push_back (s); }
    for (int i = 0; i < kTracks; ++i) { Track t; t.name = "Дорожка "_u + String (i + 1); P.tracks.push_back (t); }
}
Project newProject()
{
    Project P; P.name = "Новый трек"_u; emptyBoards (P);
    P.channels = { mkDrum ("kick", 1), mkDrum ("clap", 2), mkDrum ("hat", 3), mkPreset ("Жирный бас"_u, 4), mkPreset ("Электропиано"_u, 5) };
    const char* n[] { "Кик", "Клэп", "Хэты", "Бас", "Мелодия" }; for (int i = 0; i < 5; ++i) P.mixer[(size_t) i + 1].name = U (n[i]);
    P.patterns.push_back (mkPattern ("Паттерн 1"_u)); return P;
}

static var obj (std::initializer_list<std::pair<const char*, var>> l) { auto* o = new DynamicObject(); for (auto& i : l) o->setProperty (i.first, i.second); return o; }
static String colText (Colour c) { return "#" + c.toDisplayString (false).toLowerCase(); }
static var parVar (const TypeDef& d, const std::vector<float>& p) { auto* o = new DynamicObject(); for (size_t i = 0; i < d.params.size() && i < p.size(); ++i) o->setProperty (d.params[i].key, (double) p[i]); return o; }

var Project::toVar (bool st) const
{
    auto plug = [st] (var v, const PlugRef& r) { if (! r.empty()) { v.getDynamicObject()->setProperty ("plugin", r.xml); if (st) v.getDynamicObject()->setProperty ("state", r.state); } return v; };
    Array<var> cs, ps, cl, ts, ms, as;
    for (auto& c : channels)
    {
        auto v = obj ({ { "id", c.id }, { "name", c.name }, { "color", colText (c.color) }, { "type", c.type }, { "p", parVar (*findInst (c.type), c.p) }, { "vol", c.vol }, { "pan", c.pan }, { "mute", c.mute }, { "solo", c.solo }, { "ins", c.ins }, { "note", c.note }, { "mono", c.mono } });
        if (c.kind.isNotEmpty()) v.getDynamicObject()->setProperty ("kind", c.kind); if (c.smp.isNotEmpty()) v.getDynamicObject()->setProperty ("smp", c.smp); if (c.preset.isNotEmpty()) v.getDynamicObject()->setProperty ("preset", c.preset);
        cs.add (plug (v, c.plug));
    }
    for (auto& p : patterns)
    {
        auto *s = new DynamicObject(), *n = new DynamicObject(); var sv (s), nv (n);
        for (auto& i : p.steps) { Array<var> a; for (auto x : i.second) a.add ((double) x); s->setProperty (Identifier ("_" + i.first), a); }
        for (auto& i : p.notes) { Array<var> a; for (auto& x : i.second) a.add (obj ({ { "t", x.t }, { "l", x.l }, { "n", x.n }, { "v", (double) x.v } })); n->setProperty (Identifier ("_" + i.first), a); }
        ps.add (obj ({ { "id", p.id }, { "name", p.name }, { "color", colText (p.color) }, { "len", p.len }, { "steps", sv }, { "notes", nv } }));
    }
    for (auto& c : clips) cl.add (obj ({ { "id", c.id }, { "tr", c.tr }, { "t", c.t }, { "len", c.len }, { "off", c.off }, { "kind", c.kind }, { "ref", c.ref } }));
    for (auto& t : tracks) ts.add (obj ({ { "name", t.name }, { "mute", t.mute }, { "ins", t.ins } }));
    for (auto& m : mixer)
    {
        Array<var> f; for (auto& x : m.fx) f.add (plug (obj ({ { "id", x.id }, { "type", x.type }, { "on", x.on }, { "mix", x.mix }, { "p", parVar (*findFx (x.type), x.p) } }), x.plug));
        ms.add (obj ({ { "name", m.name }, { "vol", m.vol }, { "pan", m.pan }, { "mute", m.mute }, { "solo", m.solo }, { "fx", f } }));
    }
    for (auto& a : autos) { Array<var> q; for (auto& x : a.pts) q.add (Array<var> { (double) x.first, (double) x.second }); as.add (obj ({ { "id", a.id }, { "name", a.name }, { "target", a.target }, { "pts", q } })); }
    var loop; if (loopB > loopA) loop = Array<var> { loopA, loopB };
    return obj ({ { "app", "Kolobeat" }, { "v", 2 }, { "name", name }, { "bpm", bpm }, { "swing", swing }, { "root", root }, { "scale", scale }, { "genre", genre }, { "channels", cs }, { "patterns", ps }, { "clips", cl }, { "tracks", ts }, { "mixer", ms }, { "autos", as }, { "loop", loop } });
}

// Чужой или испорченный файл не должен ронять программу: каждое значение проверяется и ограничивается.
static double num (const var& v, double lo, double hi, double d) { if (! (v.isInt() || v.isInt64() || v.isDouble() || v.isBool())) return d; double x = v; return std::isfinite (x) ? jlimit (lo, hi, x) : d; }
static var item (const var& v, int i) { auto* a = v.getArray(); return a && i >= 0 && i < a->size() ? (*a)[i] : var(); }
static String str (const var& v, const String& d) { return v.isString() && v.toString().isNotEmpty() ? v.toString().substring (0, 80) : d; }
static String idOf (const var& v) { auto s = v.toString(); return s.isNotEmpty() && s.length() <= 40 && s.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") ? s : newId(); }
static Colour colOf (const var& v, int i) { auto s = v.toString(); return s.length() == 7 && s[0] == '#' ? Colour (0xff000000u | (uint32) s.substring (1).getHexValue32()) : paletteColour (i); }
static std::vector<float> parOf (const TypeDef& d, const var& p) { std::vector<float> r; for (auto& q : d.params) r.push_back ((float) num (p[Identifier (q.key)], q.lo, q.hi, q.def)); return r; }
bool Project::fromVar (const var& o, Project& P, String& err)
{
    if (! o["channels"].isArray() || ! o["patterns"].isArray()) { err = "Это не проект Misha Studio"_u; return false; }
    P = {}; P.name = str (o["name"], "Трек"_u); P.bpm = num (o["bpm"], 40, 240, 120); P.swing = (int) num (o["swing"], 0, 100, 0); P.root = (int) num (o["root"], 0, 11, 9); P.scale = findScale (o["scale"].toString()).id;
    for (auto& g : genres()) if (o["genre"].toString() == g.id) P.genre = g.id;
    emptyBoards (P); std::set<String> seen;
    auto unique = [&] (const var& v) { auto s = idOf (v); while (! seen.insert (s).second) s = newId(); return s; };
    auto plug = [] (const var& v) { PlugRef r; r.xml = v["plugin"].toString(); r.state = v["state"].toString(); return r; };
    int i = 0;
    for (auto& c : *o["channels"].getArray())
    {
        if (i >= 128) break; Channel r; auto* d = findInst (c["type"].toString()); if (! d) d = findInst ("synth");
        r.id = unique (c["id"]); r.name = str (c["name"], "Канал"_u); r.color = colOf (c["color"], i++); r.type = d->id; r.p = parOf (*d, c["p"]); r.vol = (float) num (c["vol"], 0, 1, .75); r.pan = (float) num (c["pan"], -1, 1, 0); r.mute = c["mute"]; r.solo = c["solo"]; r.mono = c["mono"];
        r.ins = (int) num (c["ins"], 0, kInserts, 1); r.note = (int) num (c["note"], 0, 127, 60); if (r.type == "drum") r.kind = drumDefs()[(size_t) jmax (0, drumIndex (c["kind"].toString()))].id; if (r.type == "sample") r.smp = c["smp"].toString().substring (0, 40); r.preset = str (c["preset"], {}); if (r.type == "plugin") r.plug = plug (c);
        P.channels.push_back (r);
    }
    i = 0;
    for (auto& p : *o["patterns"].getArray())
    {
        if (i >= 500) break; Pattern q; q.id = unique (p["id"]); q.name = str (p["name"], "Паттерн"_u); q.color = colOf (p["color"], i++); q.len = jlimit (16, kMaxPatLen, ((int) num (p["len"], 16, kMaxPatLen, 16) + 15) / 16 * 16);
        for (auto& c : P.channels)
        {
            // Старые файлы (веб-версия) пишут ключ без подчёркивания.
            auto pick = [&] (const char* k) { auto v = p[k][Identifier ("_" + c.id)]; return v.isArray() ? v : p[k][Identifier (c.id)]; };
            auto s = pick ("steps"), n = pick ("notes");
            if (s.isArray()) { auto& a = q.steps[c.id]; for (auto& v : *s.getArray()) if (a.size() < kMaxPatLen) a.push_back ((float) num (v, 0, 1, 0)); }
            if (n.isArray()) { auto& a = q.notes[c.id]; for (auto& x : *n.getArray()) if (a.size() < 20000) { Note z; z.t = num (x["t"], 0, kMaxPatLen, 0); z.l = num (x["l"], .05, kMaxPatLen, 1); z.n = (int) num (x["n"], 0, 127, 60); z.v = (float) num (x["v"], .02, 1, .8); a.push_back (z); } }
        }
        P.patterns.push_back (q);
    }
    if (P.patterns.empty()) P.patterns.push_back (mkPattern ("Паттерн 1"_u));
    for (int k = 0; k < kTracks; ++k) { auto s = item (o["tracks"], k); auto& t = P.tracks[(size_t) k]; t.name = str (s["name"], t.name); t.mute = s["mute"]; t.ins = (int) num (s["ins"], 0, kInserts, 0); }
    for (int k = 0; k <= kInserts; ++k)
    {
        auto s = item (o["mixer"], k); auto& m = P.mixer[(size_t) k]; m.name = str (s["name"], m.name); m.vol = (float) num (s["vol"], 0, 1, .8); m.pan = (float) num (s["pan"], -1, 1, 0); m.mute = s["mute"]; m.solo = s["solo"];
        if (auto* a = s["fx"].getArray()) for (auto& f : *a) if (auto* d = findFx (f["type"].toString())) { if (m.fx.size() >= 10) break; Fx x; x.id = unique (f["id"]); x.type = d->id; x.on = f["on"]; x.mix = (float) num (f["mix"], 0, 1, 1); x.p = parOf (*d, f["p"]); if (x.type == "plugin") x.plug = plug (f); m.fx.push_back (x); }
    }
    if (auto* a = o["autos"].getArray()) for (auto& q : *a)
    {
        AutoClip x; x.id = unique (q["id"]); x.name = str (q["name"], "Автоматизация"_u); x.target = q["target"].toString().substring (0, 80);
        if (auto* z = q["pts"].getArray()) for (auto& w : *z) if (x.pts.size() < 1000) x.pts.push_back ({ (float) num (item (w, 0), 0, 1, 0), (float) num (item (w, 1), 0, 1, .5) });
        std::sort (x.pts.begin(), x.pts.end(), [] (auto& l, auto& r) { return l.first < r.first; }); P.autos.push_back (x);
    }
    if (auto* a = o["clips"].getArray()) for (auto& c : *a)
    {
        auto k = c["kind"].toString(); if ((k != "pat" && k != "audio" && k != "auto") || P.clips.size() > 10000) continue;
        Clip x; x.id = newId(); x.kind = k; x.tr = (int) num (c["tr"], 0, kTracks - 1, 0); x.t = (int) num (c["t"], 0, 99999, 0); x.len = (int) num (c["len"], 1, 9999, 16); x.off = (int) num (c["off"], 0, 9999, 0); x.ref = c["ref"].toString(); P.clips.push_back (x);
    }
    if (o["loop"].isArray()) { P.loopA = (int) num (item (o["loop"], 0), 0, 99998, 0); P.loopB = (int) num (item (o["loop"], 1), 0, 99999, 0); }
    return true;
}

//==============================================================================  «Замес»
const std::vector<GenreDef>& genres()
{
    static const std::vector<GenreDef> g {
        { "trap", "Трэп", "Тяжёлый 808 и быстрые хэты", 136, 150, 0, { "harm", "minor", "phryg" }, { 0, 1, 3, 5, 8 }, { "Колокольчик", "Кото", "Музыкальная шкатулка" }, { "Стеклянный пад", "Тёплый пад" }, "808", "hold", "", .5, "roll",
          { { "kick", { "x.....x...x.....", "x..x......x...?.", "x......x..x..?.." } }, { "clap", { "........x......." } }, { "hat", { "x.x.x.x.x.x.x.x.", "x.xxx.x.x.x.xxx." } }, { "ohat", { "..............?.", "......x........." } }, { "rim", { "...?......?....." } } } },
        { "house", "Хаус", "Ровная бочка, хочется танцевать", 122, 127, 12, { "minor", "dorian" }, { 5, 7, 9, 0 }, { "Свист", "Лид-пила", "Гитара" }, { "Хаус-стэб", "Орган" }, "Жирный бас", "stab", "off", .35, "pump",
          { { "kick", { "x...x...x...x..." } }, { "clap", { "....x.......x..." } }, { "ohat", { "..x...x...x...x." } }, { "shaker", { "xoxoxoxoxoxoxoxo" } }, { "perc", { "...x..?...x..?..", "?.....x..x....x." } } } },
        { "lofi", "Лоу-фай", "Тёплый бит под учёбу и дождь", 74, 86, 55, { "dorian", "major", "minor" }, { 0, 2, 5, 7 }, { "Мягкая струна", "Колокольчик", "Гитара" }, { "Электропиано" }, "Саб", "hold7", "walk", .35, "dusty",
          { { "kick", { "x......x..x.....", "x.....?x..x....?" } }, { "snare", { "....x.......x...", "....x.......x..o" } }, { "hat", { "x.o.x.o.x.o.x.o.", "x.x.x.xox.x.x.x." } }, { "rim", { "..........?....." } }, { "shaker", { "..o...o...o...o." } } } },
        { "boombap", "Бум-бэп", "Старая школа хип-хопа", 86, 95, 40, { "minor", "blues" }, { 9, 2, 4, 7 }, { "Гитара", "Электропиано", "Кото" }, { "Орган", "Электропиано" }, "Саб", "stab", "walk", .4, "dusty",
          { { "kick", { "x.x.......x.....", "x......xx.x.....", "x.....x...xx...." } }, { "snare", { "....x.......x...", "....x..o....x..o" } }, { "hat", { "x.x.x.x.x.x.x.x." } }, { "ohat", { "......?.......x." } }, { "perc", { "...........?...." } } } },
        { "phonk", "Фонк", "Ковбелл, перегруз и ночная трасса", 138, 156, 0, { "phryg", "minor" }, { 1, 3, 5, 6 }, { "cowbell" }, { "Рис-бас", "Тёплый пад" }, "808", "hold", "", .75, "dirty",
          { { "kick", { "x..x..x...x.x...", "x...x..x..x..x.." } }, { "clap", { "....x.......x..." } }, { "hat", { "x.x.x.x.x.x.x.x.", "xxxxxxxxxxxxxxxx" } }, { "ohat", { "..x.......x....." } }, { "snare", { "..............?." } } } },
        { "dnb", "Драм-н-бэйс", "Быстрые ломаные барабаны", 170, 176, 8, { "minor", "dorian" }, { 4, 5, 7, 9 }, { "Стеклянный пад", "Колокольчик", "Свист" }, { "Тёплый пад", "Супер-пила" }, "Рис-бас", "hold", "long", .3, "",
          { { "kick", { "x.........x.....", "x.x.......x....." } }, { "snare", { "....x.......x...", "....x..o.o..x..." } }, { "hat", { "x.x.x.x.x.x.x.x.", "xoxoxoxoxoxoxoxo" } }, { "ohat", { "..............x." } }, { "shaker", { "..x...x...x...x." } } } },
        { "synthwave", "Синтвейв", "Неон, восьмидесятые, закат", 96, 112, 0, { "minor", "major" }, { 9, 4, 2, 0 }, { "Лид-пила", "8-бит" }, { "Супер-пила", "Тёплый пад" }, "Жирный бас", "hold", "eights", .45, "pump",
          { { "kick", { "x...x...x...x...", "x.....x.x.....x." } }, { "snare", { "....x.......x..." } }, { "hat", { "x.x.x.x.x.x.x.x." } }, { "ohat", { "..x...x...x...x." } }, { "tom", { ".............?x?" } } } },
        { "techno", "Техно", "Гипноз и кислотный бас", 128, 138, 0, { "phryg", "minor" }, { 0, 2, 5, 9 }, { "Донк", "8-бит" }, { "Хаус-стэб" }, "Кислота", "stab", "acid", .5, "",
          { { "kick", { "x...x...x...x..." } }, { "clap", { "....x.......x...", "............x..." } }, { "ohat", { "..x...x...x...x." } }, { "hat", { "xoxxxoxxxoxxxoxx" } }, { "rim", { "...x..x..x....x.", "..?..x....x..x.." } } } } };
    return g;
}
namespace
{
struct Gen
{
    Random R; const GenreDef& G; std::vector<int> sc, prog; int root = 0; String bass, style, bstyle;
    Gen (const GenreDef& g, int64 seed) : R (seed), G (g), bass (U (g.bass)), style (g.style), bstyle (g.bstyle) {}
    double r() { return R.nextDouble(); }
    template <class T> const T& pick (const std::vector<T>& a) { return a[(size_t) R.nextInt ((int) a.size())]; }
    void setup (const String& scale, int rt) { sc = findScale (scale).tones; if (sc.size() != 7) sc = scales()[0].tones; root = rt; static const std::vector<std::vector<int>> pr { { 0, 5, 2, 6 }, { 0, 3, 5, 4 }, { 0, 6, 5, 6 }, { 0, 5, 3, 4 }, { 0, 0, 5, 6 }, { 0, 2, 5, 3 } }; prog = pick (pr); }
    int deg (int base, int d) const { int o = (int) std::floor (d / 7.0); return base + root + sc[(size_t) (d - o * 7)] + 12 * o; }
    static Note mk (double t, double l, int n, double v) { Note x; x.t = t; x.l = l; x.n = jlimit (0, 127, n); x.v = (float) v; return x; }
    std::vector<float> beat (const std::vector<const char*>& pats)
    {
        std::string s = std::string (pick (pats)) + pick (pats); std::vector<float> o;
        for (size_t i = 0; i < s.size(); ++i) o.push_back ((float) (s[i] == 'x' ? (i % 4 ? .75 + r() * .1 : .9) : s[i] == 'o' ? .4 : s[i] == '?' && r() < .5 ? .6 : 0)); return o;
    }
    std::vector<Note> genBass (const std::vector<float>& kick)
    {
        std::vector<Note> N; bool b808 = bass == "808"; int base = b808 ? 48 : 24;
        for (int b = 0; b < 4; ++b)
        {
            int d = prog[(size_t) b], n = deg (base, d), low = n > base + 16 ? n - 12 : n; auto add = [&] (double t, double l, int x, double v) { N.push_back (mk (b * 16 + t, l, x, v)); };
            if (b808) { std::vector<int> h; for (int i = 0; i < 16; ++i) if (kick[(size_t) (b % 2 * 16 + i)] > 0) h.push_back (i); for (size_t i = 0; i < h.size(); ++i) { int e = i + 1 < h.size() ? h[i + 1] : 16; add (h[i], e - h[i], i + 1 == h.size() && r() < .35 ? low + (r() < .5 ? 12 : 7) : low, .9); } }
            else if (bstyle == "off") for (int t = 2; t < 16; t += 4) add (t, 1.6, t == 14 && r() < .5 ? low + 12 : low, .85);
            else if (bstyle == "eights") for (int t = 0; t < 16; t += 2) add (t, 1.5, t % 8 == 6 ? low + 12 : low, t % 4 ? .7 : .85);
            else if (bstyle == "acid") { for (int t = 0; t < 16; ++t) if (r() < .72) { double q = r(); add (t, r() < .2 ? 1.6 : .7, low + (q < .6 ? 0 : q < .8 ? 12 : q < .9 ? 7 : 3), t % 4 ? .65 : .9); } }
            else if (bstyle == "long") { add (0, 9, low, .85); add (10, 5.5, r() < .5 ? low + 7 : low, .85); }
            else { add (0, 5, low, .85); add (7, 2, low, .7); add (10, 3, low + 7, .75); if (r() < .6) add (14, 1.6, deg (base, d + 1), .65); }
        }
        return N;
    }
    std::vector<Note> genChords()
    {
        std::vector<Note> N; std::vector<int> tones { 0, 2, 4 }; if (style == "hold7") tones.push_back (6);
        std::vector<std::pair<double, double>> hits { { 0, 15.5 } };
        if (style == "stab") { static const std::vector<std::vector<std::pair<double, double>>> h { { { 0, 2 }, { 3, 2 }, { 6, 2 }, { 10, 2 } }, { { 2, 1.5 }, { 6, 1.5 }, { 10, 1.5 }, { 13, 2 } }, { { 0, 3 }, { 7, 2 }, { 10, 1.5 } } }; hits = pick (h); }
        for (int b = 0; b < 4; ++b) for (auto& h : hits) for (int x : tones) { int n = deg (48, prog[(size_t) b] + x); while (n > 69) n -= 12; while (n < 52) n += 12; N.push_back (mk (b * 16 + h.first + (style == "hold7" ? x * .08 : 0), h.second, n, x ? .55 : .65)); }
        return N;
    }
    std::vector<Note> genLead (int base)
    {
        static const std::vector<std::vector<int>> cells { { 0, 3, 6, 8, 11, 14 }, { 0, 2, 4, 8, 10, 12 }, { 0, 6, 8, 14 }, { 0, 3, 6, 10, 12 }, { 2, 4, 7, 10, 12, 15 }, { 0, 4, 6, 8, 12 } };
        auto thin = [&] (std::vector<int> c, double k) { std::vector<int> o; for (size_t i = 0; i < c.size(); ++i) if (! i || r() < k + G.dens * .6) o.push_back (c[i]); return o; };
        auto A = thin (pick (cells), .55), B = thin (pick (cells), .5); std::vector<int> mv; for (size_t i = 0; i < A.size(); ++i) mv.push_back (R.nextInt (5) - 2);
        std::vector<Note> N;
        for (int b = 0; b < 4; ++b)
        {
            auto& q = b == 3 ? B : A; int d0 = prog[(size_t) b], d = d0 + 2 * R.nextInt (3);
            for (size_t i = 0; i < q.size(); ++i)
            {
                int t = q[i]; if (i) d += b == 3 ? R.nextInt (5) - 2 : mv[i % mv.size()]; if (t % 8 == 0) d = d0 + 2 * roundToInt ((d - d0) / 2.0);
                int n = deg (base, d); while (n > base + 19) n -= 12; while (n < base) n += 12; int e = i + 1 < q.size() ? q[i + 1] : 16;
                N.push_back (mk (b * 16 + t, jmax (.9, jmin (4.0, (double) (e - t)) * .9), n, t % 4 ? .62 + r() * .12 : .82));
            }
        }
        return N;
    }
};
const GenreDef& genreOf (const String& id) { for (auto& g : genres()) if (id == g.id) return g; return genres()[1]; }
}
Project generateBeat (const String& gid, int64 seed)
{
    auto& G = genreOf (gid); Gen g (G, seed); Project P; emptyBoards (P); String fl (G.flags);
    P.bpm = G.bpmLo + g.R.nextInt (G.bpmHi - G.bpmLo + 1); P.swing = G.swing; P.scale = g.pick (G.scale); P.root = g.pick (G.roots); P.genre = G.id; g.setup (P.scale, P.root);
    static const std::vector<const char*> a1 { "Горячий", "Ночной", "Сдобный", "Хрустящий", "Лесной", "Дерзкий", "Румяный", "Сонный" }, a2 { "каравай", "замес", "пирог", "бублик", "противень", "крендель", "сухарь" };
    P.name = U (g.pick (a1)) + " " + U (g.pick (a2));
    std::map<String, String> ids; auto add = [&] (Channel c) { P.channels.push_back (c); return c.id; };
    for (auto& k : G.kit)
    {
        String n (k.first); int ins = n == "kick" ? 1 : n == "snare" || n == "clap" ? 2 : n == "hat" || n == "ohat" || n == "shaker" ? 3 : 4;
        float v = n == "kick" ? .9f : n == "hat" || n == "rim" ? .55f : n == "ohat" || n == "shaker" ? .5f : n == "perc" ? .6f : .75f;
        ids[n] = add (mkDrum (n, ins, fl == "dirty" && n == "kick" ? "drive=.4" : fl == "dusty" ? "tone=.3" : "", v));
    }
    String roll; if (fl == "roll") { auto c = mkDrum ("hat", 3, "pitch=3", .5f); c.name = "Хэт-роллы"_u; c.color = paletteColour (8); roll = add (c); }
    auto bass = add (g.bass == "808" ? mkDrum ("808", 5, fl == "dirty" ? "drive=.5" : "drive=.1", .8f) : mkPreset (g.bass, 5, .8f));
    auto chord = add (mkPreset (U (g.pick (G.chord)), 6, g.style == "hold" ? .55f : .62f)); String ln = U (g.pick (G.lead)); auto lead = add (ln == "cowbell" ? mkDrum ("cowbell", 7, "", .7f) : mkPreset (ln, 7, .62f));
    P.patterns = { mkPattern ("Бит"_u, 32, 0), mkPattern ("Бит со сбивкой"_u, 32, 3), mkPattern ("Бас"_u, 64, 2), mkPattern ("Аккорды"_u, 64, 4), mkPattern ("Мелодия"_u, 64, 1) };
    std::vector<float> kick; bool hasSnare = ids.count ("snare") > 0;
    for (auto& k : G.kit)
    {
        String n (k.first); auto s = g.beat (k.second); P.patterns[0].steps[ids[n]] = s; if (n == "kick") { kick = s; for (size_t i = 26; i < 32; ++i) s[i] = 0; }
        if (n == "snare" || (n == "clap" && ! hasSnare)) { int j = 0; for (size_t i : { 26, 28, 29, 30, 31 }) s[i] = .45f + (float) j++ * .11f; } P.patterns[1].steps[ids[n]] = s;
    }
    if (roll.isNotEmpty()) for (int q = 0; q < 2; ++q) { static const std::vector<int> ats { 14, 30, 6 }; int at = g.pick (ats); for (int b : { at, (at + 16) % 32 }) for (int i = 0; i < (b == at ? 6 : 4); ++i) P.patterns[(size_t) q].notes[roll].push_back (Gen::mk (b + i / 3.0, .3, 60 + (b == at ? i : 0), .5 + i * .06)); }
    P.patterns[2].notes[bass] = g.genBass (kick); P.patterns[3].notes[chord] = g.genChords(); P.patterns[4].notes[lead] = g.genLead (ln == "cowbell" ? 55 : 60);
    auto clip = [&] (int p, int tr, int bar, int bars) { Clip c; c.id = newId(); c.tr = tr; c.t = bar * 16; c.len = bars * 16; c.ref = P.patterns[(size_t) p].id; P.clips.push_back (c); };
    auto beats = [&] (int b, int n) { for (int i = 0; i < n; i += 2) clip ((i + 2) % 8 == 0 || i + 2 == n ? 1 : 0, 0, b + i, 2); };
    clip (3, 2, 0, 4); clip (4, 3, 2, 2); beats (4, 8); clip (2, 1, 4, 4); clip (2, 1, 8, 4); clip (3, 2, 4, 4); clip (3, 2, 8, 4); clip (4, 3, 8, 4);
    clip (3, 2, 12, 4); clip (4, 3, 12, 4); beats (16, 8); for (int b : { 16, 20 }) { clip (2, 1, b, 4); clip (3, 2, b, 4); clip (4, 3, b, 4); }
    AutoClip sw; sw.id = newId(); sw.name = "Подъём фильтра"_u; sw.target = "cut:6"; sw.pts = { { 0.f, .3f }, { .75f, .62f }, { 1.f, 1.f } }; P.autos.push_back (sw);
    for (int b : { 0, 12 }) { Clip c; c.id = newId(); c.tr = 4; c.t = b * 16; c.len = 64; c.kind = "auto"; c.ref = sw.id; P.clips.push_back (c); }
    int i = 0; for (auto* n : { "Барабаны", "Бас", "Аккорды", "Мелодия", "Автоматизация" }) P.tracks[(size_t) i++].name = U (n);
    i = 1; for (auto* n : { "Кик", "Снейр", "Хэты", "Перкуссия", "Бас", "Аккорды", "Мелодия" }) P.mixer[(size_t) i++].name = U (n);
    auto fx = [&] (int m, const char* t, const char* p, bool front = false) { auto& v = P.mixer[(size_t) m].fx; v.insert (front ? v.begin() : v.end(), mkFx (t, p)); };
    fx (2, "reverb", "size=1.1 mix=.12"); fx (6, "reverb", "size=2.6 mix=.25"); fx (7, "delay", "mix=.22"); fx (7, "reverb", "size=2.2 mix=.22");
    if (fl == "pump") { fx (5, "pump", "depth=.6"); fx (6, "pump", ""); }
    if (fl == "dusty") { fx (6, "chorus", "", true); fx (0, "crush", "bits=9 mix=.2"); fx (0, "eq", "low=2 high=-4"); }
    if (fl == "dirty") { fx (7, "dist", "drive=.25", true); fx (0, "dist", "drive=.06 mix=.35"); }
    fx (0, "comp", "thr=-16 ratio=2.5"); return P;
}
String rerollPart (Project& P, const String& part, int64 seed)
{
    auto gid = P.genre.isEmpty() ? String ("house") : P.genre; auto Q = generateBeat (gid, seed); Gen g (genreOf (gid), seed ^ 0x5bd1e995); g.setup (P.scale, P.root);
    size_t si = part == "beat" ? 0 : part == "bass" ? 2 : part == "chords" ? 3 : 4; auto& src = Q.patterns[si];
    Pattern* dst = nullptr; for (auto& p : P.patterns) if (p.name == src.name) { dst = &p; break; }
    if (! dst) { P.patterns.push_back (mkPattern (src.name, src.len, (int) P.patterns.size())); dst = &P.patterns.back(); }
    if (part == "beat")
    {
        for (auto& c : Q.channels) { auto s = src.steps.find (c.id); if (s == src.steps.end()) continue; Channel* t = nullptr; for (auto& x : P.channels) if (x.type == "drum" && x.kind == c.kind) { t = &x; break; } if (! t) { P.channels.push_back (c); t = &P.channels.back(); } dst->steps[t->id] = s->second; dst->notes.erase (t->id); }
        dst->len = 32; return dst->id;
    }
    Channel* c = nullptr; for (auto& n : dst->notes) if (! n.second.empty()) if ((c = P.ch (n.first))) break;
    if (! c) for (auto& x : Q.channels) if (src.hasNotes (x.id)) { P.channels.push_back (x); c = &P.channels.back(); break; }
    if (! c) return dst->id;
    g.bass = c->isDrum ("808") ? "808" : "x"; std::vector<float> kick; for (auto& x : P.channels) if (x.isDrum ("kick")) for (auto& p : P.patterns) if (kick.empty() && p.hasSteps (x.id)) kick = p.steps[x.id];
    if (kick.empty()) kick = Q.patterns[0].steps.begin()->second; if (kick.size() < 32) { auto k = kick; k.resize (16, 0.f); kick = k; kick.insert (kick.end(), k.begin(), k.end()); }
    dst->len = 64; dst->notes[c->id] = part == "bass" ? g.genBass (kick) : part == "chords" ? g.genChords() : g.genLead (60); return dst->id;
}

//==============================================================================  Сэмплы
SampleStore& samples() { static SampleStore s; return s; }
AudioFormatManager& audioFormats() { static AudioFormatManager m; if (m.getNumKnownFormats() == 0) m.registerBasicFormats(); return m; }
Sample* SampleStore::add (const String& name, AudioBuffer<float>&& b, double sr, String id)
{
    auto s = std::make_unique<Sample>(); s->id = id.isEmpty() ? newId() : id; s->name = name.substring (0, 80); s->buf = std::move (b); s->sr = sr > 0 ? sr : 44100;
    const int n = s->buf.getNumSamples(), step = jmax (64, (int) (s->sr / 200)); for (int i = 0; i < n; i += step) { auto r = s->buf.findMinMax (0, i, jmin (step, n - i)); s->peaks.push_back ({ r.getStart(), r.getEnd() }); }
    auto* p = s.get(); auto key = p->id; if (items.count (key)) { p->id = key = newId(); } items[key] = std::move (s); return p;
}
static Sample* readSample (SampleStore& st, AudioFormatReader* r, const String& name, const String& id, String& err)
{
    std::unique_ptr<AudioFormatReader> rd (r); if (! rd) { err = "Не удалось прочитать звук: неизвестный формат"_u; return nullptr; }
    if (rd->lengthInSamples < 1 || rd->lengthInSamples / jmax (1.0, rd->sampleRate) > 1800) { err = "Файл пустой или длиннее 30 минут"_u; return nullptr; }
    AudioBuffer<float> b (jlimit (1, 2, (int) rd->numChannels), (int) rd->lengthInSamples); rd->read (&b, 0, b.getNumSamples(), 0, true, true); return st.add (name, std::move (b), rd->sampleRate, id);
}
Sample* SampleStore::load (const File& f, String& err) { return readSample (*this, audioFormats().createReaderFor (f), f.getFileNameWithoutExtension(), {}, err); }
String SampleStore::toBase64 (const Sample& s) const
{
    MemoryBlock mb; { std::unique_ptr<OutputStream> os (new MemoryOutputStream (mb, false)); WavAudioFormat wf; auto w = wf.createWriterFor (os, AudioFormatWriterOptions{}.withSampleRate (s.sr).withNumChannels (s.buf.getNumChannels()).withBitsPerSample (24)); if (w) w->writeFromAudioSampleBuffer (s.buf, 0, s.buf.getNumSamples()); }
    return Base64::toBase64 (mb.getData(), mb.getSize());
}
Sample* SampleStore::fromBase64 (const String& id, const String& name, const String& data)
{
    if (auto* s = get (id)) return s; MemoryOutputStream o; if (! Base64::convertFromBase64 (o, data)) return nullptr; String e;
    return readSample (*this, audioFormats().createReaderFor (std::make_unique<MemoryInputStream> (o.getMemoryBlock(), true)), name, id, e);
}

static AudioBuffer<float> resample (const AudioBuffer<float>& in, double ratio)   // ratio: во сколько раз длиннее
{
    const int n = in.getNumSamples(), m = jmax (1, (int) (n * ratio)); AudioBuffer<float> out (in.getNumChannels(), m);
    for (int c = 0; c < in.getNumChannels(); ++c) { auto* s = in.getReadPointer (c); auto* d = out.getWritePointer (c); auto at = [&] (int i) { return s[jlimit (0, n - 1, i)]; };
        for (int i = 0; i < m; ++i) { double x = i / ratio; int k = (int) x; float f = (float) (x - k), a = at (k - 1), b = at (k), e = at (k + 1), g = at (k + 2); d[i] = b + .5f * f * (e - a + f * (2 * a - 5 * b + 4 * e - g + f * (3 * (b - e) + g - a))); } }
    return out;
}
AudioBuffer<float> stretchAudio (const AudioBuffer<float>& src, double sr, double ratio, double semi)
{
    double pr = std::pow (2.0, semi / 12); ratio = jlimit (.1, 10.0, ratio); auto in = std::abs (semi) > .001 ? resample (src, 1 / pr) : src; const double st = ratio * (std::abs (semi) > .001 ? pr : 1.0);
    if (std::abs (st - 1) < 1e-4) return in;
    const int n = in.getNumSamples(), ch = in.getNumChannels(), win = (int) (sr * .05) & ~1, hop = win / 2, seek = (int) (sr * .012), m = jmax (1, (int) (n * st)); AudioBuffer<float> out (ch, m + win); out.clear();
    std::vector<float> mono ((size_t) (n + win * 2 + seek * 2 + 8), 0.f), w ((size_t) win); for (int c = 0; c < ch; ++c) for (int i = 0; i < n; ++i) mono[(size_t) i] += in.getSample (c, i);
    for (int i = 0; i < win; ++i) w[(size_t) i] = .5f - .5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) win);
    int prev = 0;
    for (int o = 0, k = 0; o < m; o += hop, ++k)
    {
        int want = (int) (o / st), best = want;
        if (k) { float bs = -1e9f; int ref = prev + hop; for (int d = -seek; d <= seek; d += 2) { int p = want + d; if (p < 0 || p + hop >= (int) mono.size() || ref + hop >= (int) mono.size()) continue; float x = 0, e = 1e-6f; for (int i = 0; i < hop; i += 4) { float a = mono[(size_t) (p + i)]; x += a * mono[(size_t) (ref + i)]; e += a * a; } x /= std::sqrt (e); if (x > bs) { bs = x; best = p; } } }
        for (int c = 0; c < ch; ++c) { auto* d = out.getWritePointer (c); auto* s = in.getReadPointer (c); for (int i = 0; i < win && o + i < out.getNumSamples(); ++i) if (best + i < n) d[o + i] += s[best + i] * (k == 0 && i < hop ? 1.f : w[(size_t) i]); }
        prev = best;
    }
    out.setSize (ch, m, true); return out;
}

//==============================================================================  MIDI
MemoryBlock projectToMidi (const Project& P)
{
    MidiFile mf; mf.setTicksPerQuarterNote (96); MidiMessageSequence tempo; tempo.addEvent (MidiMessage::tempoMetaEvent (roundToInt (6e7 / P.bpm))); mf.addTrack (tempo); int k = 0;
    for (auto& ch : P.channels)
    {
        bool drum = ch.type == "drum" && ch.kind != "808"; int mc = 10; if (! drum) { mc = k++ % 15 + 1; if (mc >= 10) ++mc; } MidiMessageSequence s; s.addEvent (MidiMessage::textMetaEvent (3, ch.name));
        int shift = ch.isDrum ("808") ? -24 : 0; bool any = false;
        auto add = [&] (double t, double l, int n, float v) { n = drum ? drumDefs()[(size_t) jmax (0, drumIndex (ch.kind))].gm : jlimit (0, 127, n + shift); s.addEvent (MidiMessage::noteOn (mc, n, jlimit (.01f, 1.f, v)), t * 24); s.addEvent (MidiMessage::noteOff (mc, n), jmax (t * 24 + 1, (t + l) * 24)); any = true; };
        for (auto& c : P.clips)
        {
            if (c.kind != "pat" || P.tracks[(size_t) c.tr].mute) continue; const Pattern* p = nullptr; for (auto& x : P.patterns) if (x.id == c.ref) p = &x; if (! p) continue;
            for (int base = -(c.off % p->len); base < c.len; base += p->len)
            {
                auto put = [&] (double t, double l, int n, float v) { if (t >= p->len) return; t += base; if (t >= 0 && t < c.len) add (c.t + t, jmin (l, c.len - t), n, v); };
                if (p->hasNotes (ch.id)) for (auto& n : p->notes.at (ch.id)) put (n.t, n.l, n.n, n.v); else if (p->hasSteps (ch.id)) { auto& st = p->steps.at (ch.id); for (size_t i = 0; i < st.size(); ++i) if (st[i] > 0) put ((double) i, 1, ch.note, st[i]); }
            }
        }
        if (any) { s.sort(); s.updateMatchedPairs(); mf.addTrack (s); }
    }
    MemoryBlock mb; { MemoryOutputStream o (mb, false); mf.writeTo (o); } return mb;
}
bool midiToNotes (InputStream& in, std::vector<Note>& out)
{
    MidiFile mf; if (! mf.readFrom (in)) return false; const double q = mf.getTimeFormat() > 0 ? mf.getTimeFormat() / 4.0 : 24.0;
    for (int t = 0; t < mf.getNumTracks(); ++t) { MidiMessageSequence s (*mf.getTrack (t)); s.updateMatchedPairs(); for (auto* e : s) if (e->message.isNoteOn() && e->message.getChannel() != 10) { double a = e->message.getTimeStamp(), b = e->noteOffObject ? e->noteOffObject->message.getTimeStamp() : a + q; Note n; n.t = a / q; n.l = jmax (.25, (b - a) / q); n.n = e->message.getNoteNumber(); n.v = jmax (.02f, e->message.getFloatVelocity()); out.push_back (n); } }
    return true;
}
