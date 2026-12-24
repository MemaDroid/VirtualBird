# VirtualBird

2D-игра про птичку со стрельбой, 10 уровнями и скинами. Windows 7 и новее, один файл `VirtualBird.exe`, без установки.

При первом запуске выберите папку для сохранений на диске C или D. Путь к ней запоминается в реестре (HKCU\Software\VirtualBird).

## Управление
- Пробел / ↑ / ЛКМ: взмах
- X / Ctrl / ПКМ: выстрел
- P: пауза, Esc: меню или выход
- В меню: ←→ уровень, 1–4 и S скины, F папка сохранений, Enter играть

## Сборка (MinGW)
    i686-w64-mingw32-gcc -O2 -finput-charset=UTF-8 VirtualBird.c -o VirtualBird.exe -static -s -mwindows -Wl,--major-subsystem-version,6,--minor-subsystem-version,1 -lgdi32 -lshell32 -lole32 -lwinmm -ladvapi32
