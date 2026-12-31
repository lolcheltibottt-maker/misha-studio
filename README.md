# Misha Studio

Студия для создания битов на Mac и Windows: стойка каналов, пианоролл, плейлист, микшер, плагины VST3 и AU, уроки для новичков.

## Скачать

Открой [последний выпуск](https://github.com/lolcheltibottt-maker/misha-studio/releases/latest):

- **Mac** (macOS 12 и новее): `Misha-Studio-Mac.dmg`. Перетащи программу в «Программы». При первом запуске зайди в «Системные настройки → Конфиденциальность и безопасность» и нажми «Всё равно открыть».
- **Windows**: `Misha-Studio-Windows.exe`. Устанавливать не нужно.

Дальше программа обновляется сама: при запуске она предложит новую версию.

## Собрать самому

Нужны CMake и Xcode (Mac) или Visual Studio (Windows). JUCE скачается автоматически.

```
cmake -S . -B build
cmake --build build --config Release --target Kolobeat
```

## Лицензия

AGPLv3, см. `LICENSE`. Звуковая основа: [JUCE](https://juce.com). Шрифты Golos Text и Unbounded: OFL. VST и ASIO это торговые марки Steinberg Media Technologies GmbH.
