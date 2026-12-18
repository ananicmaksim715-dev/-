# Статус сборки и проверок Windows-приложения

## Подтверждённый результат

**Последняя кросс-сборка Calculator.exe завершилась успешно.** Код завершения
компилятора — **0**, диагностических сообщений об ошибках и предупреждениях
не было. Использованы окончательные версии вычислительного ядра и интерфейса.

| Параметр | Фактическое значение |
|---|---|
| Компилятор | `x86_64-w64-mingw32-g++-posix (GCC) 14-posix` |
| Целевая платформа | Windows x64, PE32+ (`pei-x86-64`) |
| Подсистема EXE | Windows GUI |
| Стандарт | C++17 |
| Предупреждения | `-Wall -Wextra -Wpedantic -Wconversion` |
| Оптимизация | `-O2` |
| Библиотеки C++ / потоков | Статическая линковка `-static -pthread` |
| Файл | `bin/x64/Release/Calculator.exe` |
| Размер | 2689761 байт |
| SHA-256 EXE | `a819365bd8d6ef9b7d78b97e5f0e8097bab5579572b30dc3b37e0c6039bd19a6` |
| DLL из таблицы импорта | `COMCTL32.dll`, `GDI32.dll`, `KERNEL32.dll`, `msvcrt.dll`, `USER32.dll` |

Таблица импорта проверена через `objdump -p`. Перечисленные DLL относятся
к системным компонентам Windows; отдельных DLL MinGW, Qt или Python
рядом с программой не требуется. Ресурсы, значок и manifest встроены в EXE.

## Команды выполненной сборки

Рабочий каталог:

```text
/workspace/scratch/93b4c8d06d78/coursework/CalculatorCoursework
```

Сборка ресурсов (команда выполнена успешно):

```bash
/workspace/scratch/93b4c8d06d78/coursework/tools/root/usr/bin/x86_64-w64-mingw32-windres --preprocessor=/workspace/scratch/93b4c8d06d78/coursework/tools/root/usr/bin/x86_64-w64-mingw32-gcc-posix --preprocessor-arg=-E --preprocessor-arg=-xc --preprocessor-arg=-DRC_INVOKED -I resources resources/app.rc -O coff -o /workspace/scratch/93b4c8d06d78/coursework/app_resources.o
```

Последняя компиляция и линковка окончательных исходников:

```bash
/workspace/scratch/93b4c8d06d78/coursework/tools/root/usr/bin/x86_64-w64-mingw32-g++-posix -std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Iinclude src/main_win32.cpp src/math.cpp src/scientific.cpp src/programmer.cpp /workspace/scratch/93b4c8d06d78/coursework/app_resources.o -municode -mwindows -pthread -static -luser32 -lgdi32 -lcomctl32 -o bin/x64/Release/Calculator.exe
```

Это запись команд среды подготовки. Для обычной работы на Windows
пользователь открывает готовое `Calculator.sln` в Visual Studio;
устанавливать указанные Linux-инструменты ему не нужно.

## Visual Studio и CMake

Подготовлены готовое решение `Calculator.sln`, проекты `Calculator.vcxproj`
и `CoreTests.vcxproj`, файлы `.filters`, а также `CMakeLists.txt`.
В решении заданы VS2022/v143, x64 Debug/Release, C++17, Unicode, `/utf-8`,
Windows SDK 10.0, соответствующие подсистемы Windows/Console и системные
библиотеки интерфейса. Проверены корректность XML и существование всех
исходных файлов, перечисленных в проектах.

**MSVC и Visual Studio в среде подготовки не запускались.** Наличие готового
проекта и успешная сборка MinGW не заменяют фактическую сборку MSVC.
Пошаговое открытие решения, установка компонентов и перенацеливание
SDK/toolset описаны в `README_INSTRUCTIONS.md` и `ИНСТРУКЦИЯ.txt`.

## Что проверено статически

Выполнен независимый просмотр кода интерфейса. По его результатам исправлены:

- переполнение разности двух конечных ординат перед вызовом `Math::abs`
  при отрисовке графика;
- продолжение отрицательного результата степенью и факториалом: подставляемое
  значение заключается в скобки и сохраняется с `max_digits10`;
- повторное вычисление выражения с `ans` при M+/M−;
- различие между последним ответом `ans` и видимым нулём после C;
- сохранение единиц DEG/RAD и точного значения результата в истории;
- повторное определение `WIN32_LEAN_AND_MEAN` при сборке из проекта.

Это проверка исходников, а не утверждение о прохождении оконного теста.

## Граница проверки интерфейса

**Запуск GUI, визуальная проверка окна, проверка поведения на реальном
Windows и GUI smoke-test в среде подготовки не выполнены.** Попытка подготовить
Wine/Xvfb показала ограничение среды на создание необходимых локальных
сокетов (EPERM). Поэтому готовый EXE проверен компиляцией и статическим
анализом, без вымышленного протокола запуска и без подмены скриншотов макетами.

Проверки вычислительного ядра выполнялись отдельно; их фактические
результаты приведены в `docs/CORE_TEST_STATUS.md` и
`docs/reference_results.json`. Они не являются проверкой Win32-окна.

## Предусмотренные GUI smoke-сценарии — ещё не выполнены

Запуск на Windows:

```powershell
.\bin\x64\Release\Calculator.exe --smoke-test
```

| № | Сценарий | Ожидаемый результат |
|---|---|---|
| 1 | Инженерный: `sin(30)+2^3`, DEG | 8.5 |
| 2 | Получить −2, продолжить кнопками степени и 2 | 4 |
| 3 | Получить −2, применить кнопку факториала | Сообщение об ошибке |
| 4 | Получить ans=2, вычислить `ans+1`, нажать M+ | В памяти 3; повторного вычисления нет |
| 5 | После предыдущего сценария нажать C и M+ | Память остаётся 3; ans остаётся 3 |
| 6 | Программист: `0xFF+1`, 8 бит | 0 |
| 7 | Инженерный: `1/0` | Сообщение об ошибке с позицией |
| 8 | График `sin(x)`, RAD | 801 допустимая точка |

После теста программа записывает `gui_smoke_test.log` рядом с EXE и
закрывается. Успех обозначается `RESULT: PASS` и кодом завершения 0;
ошибка — `RESULT: FAIL` и/или кодом 1. Тайм-аут также записывается как ошибка.
Режим `--keep-open` сохраняет окно после завершения проверок.

Параметр `--screenshots-dir "ПУТЬ"` дополнительно сохраняет реальные BMP-снимки
отображаемого окна в трёх режимах: `01_scientific.bmp`,
`02_programmer.bmp`, `03_graph.bmp`. Получение снимков добавляет три проверки
успешной записи файлов. Пока такой запуск не выполнен, этих снимков в комплекте
нет. Во время запуска окно должно оставаться видимым и не перекрываться.

## Контрольные суммы исходников последней сборки

| Файл | SHA-256 |
|---|---|
| `include/calculator.hpp` | `e18c444054992d2320f380668da214c9b1685de253a080f8052422c73e828d01` |
| `src/math.cpp` | `d13c88af40f1a68d5ebb348d985191602c8b861941c2b690674acd8d118dae5d` |
| `src/scientific.cpp` | `eaf990fbf02965a1261da746c493f23a30db7cbb9cc00331f120741447fdfaf8` |
| `src/programmer.cpp` | `eaab1c5b58d1b2f2fa45e94416cfb0fc1af80ba739e0122fa9f7e8361aa514d5` |
| `src/main_win32.cpp` | `dd877d3597040aabe266480450419e677fd0f326ceb44de77e89f9efdda70239` |
| `resources/app.rc` | `26dc8d2aa03ac81bbe154e57a2e555b2814ffa1318b1b844c10760bccfa198c2` |
| `resources/app.manifest` | `9b81cc72e241277581ffd135ae88aaac41b55c1dfeb30118bc6caa6a9f8cf9af` |
| `resources/calculator.ico` | `ddb4fc5ea05b2e60545f8661a94acfba51cef8c5081528a54b91fb4879eb106c` |
| `bin/x64/Release/Calculator.exe` | `a819365bd8d6ef9b7d78b97e5f0e8097bab5579572b30dc3b37e0c6039bd19a6` |
