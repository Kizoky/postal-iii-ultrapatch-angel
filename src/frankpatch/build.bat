@echo off
rem Run from an "x86 Native Tools Command Prompt for VS" (32-bit; the game is 32-bit).
if not exist out mkdir out
cl /nologo /std:c++17 /O2 /MT /W4 /EHsc /GS /Fo"out\\" /LD src\p3rawinput.cpp /Fe:out\p3rawinput.dll /link user32.lib winmm.lib advapi32.lib /SUBSYSTEM:WINDOWS,6.01 || exit /b 1
cl /nologo /std:c++17 /O2 /MT /W4 /EHsc /Fo"out\\" test\logic.cpp /Fe:out\logic.exe || exit /b 1
.\out\logic.exe
