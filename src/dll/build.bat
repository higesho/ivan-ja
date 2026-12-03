@echo off
rem build.bat      : ????? winmm.dll??.\build\release??rem build.bat test : ???????????????????????????????????.\build\test??????????call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d "%~dp0"
set O=..\build\release
set DEF=
set EXTRA=
if "%1"=="test" (
  set O=..\build\test
  set DEF=/DIVJP_TEST
  set EXTRA=testio.c
)
if not exist %O% mkdir %O%
set MH=minhook\src\hook.c minhook\src\buffer.c minhook\src\trampoline.c minhook\src\hde\hde64.c
rc /nologo /fo %O%\ivjp.res ivjp.rc || exit /b 1
ml64 /nologo /c /Fo%O%\proxy_jmp.obj proxy_jmp.asm || exit /b 1
cl /nologo /O2 /MT /W3 /utf-8 /LD /D_CRT_SECURE_NO_WARNINGS %DEF% /Fo%O%\ ivjp.c sym.c text.c proxy.c pad.c %EXTRA% %MH% %O%\proxy_jmp.obj %O%\ivjp.res /Fe%O%\winmm.dll /link /DEF:winmm.def kernel32.lib user32.lib || exit /b 1
echo BUILD OK %O%\winmm.dll
