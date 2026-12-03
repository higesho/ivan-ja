@echo off
set "HERE=%~dp0"
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d "%HERE%"
cl /nologo /O2 /utf-8 /D_CRT_SECURE_NO_WARNINGS trtest.c ..\..\src\text.c /Fetrtest.exe >nul && echo OK
