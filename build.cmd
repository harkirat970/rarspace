@echo off
cd /d "%~dp0"
windres app.rc -O coff -o app.o || exit /b 1
g++ -O2 -std=c++20 -static -s -municode -mwindows main.cpp app.o -o RarSpace.exe -lcomctl32 -lcomdlg32 -luxtheme -lshell32 -lgdi32 -luser32
