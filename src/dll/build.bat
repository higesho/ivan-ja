@echo off
rem build.bat [test] [x86]
rem   test : test build (IVJP_TEST): input/screenshot harness
rem   x86  : 32-bit build for the official attnam.com release (run under vcvars32)
rem   out  : ..\build\release, ..\build\test (x86: release32, test32)
cd /d "%~dp0"
set O=..\build\release
set DEF=
set EXTRA=
set X86=
if "%1"=="test" (
  set O=..\build\test
  set DEF=/DIVJP_TEST
  set EXTRA=testio.c
)
if "%1"=="x86" set X86=1
if "%2"=="x86" set X86=1
if defined X86 set O=%O%32
if not exist %O% mkdir %O%
set MH=minhook\src\hook.c minhook\src\buffer.c minhook\src\trampoline.c minhook\src\hde\hde64.c
rc /nologo /fo %O%\ivjp.res ivjp.rc || exit /b 1
if defined X86 (
  set MH=%MH% minhook\src\hde\hde32.c
  set PX=proxy_x86.c
) else (
  ml64 /nologo /c /Fo%O%\proxy_jmp.obj proxy_jmp.asm || exit /b 1
  set PX=%O%\proxy_jmp.obj
)
cl /nologo /O2 /MT /W3 /utf-8 /LD /D_CRT_SECURE_NO_WARNINGS %DEF% /Fo%O%\ ivjp.c sym.c text.c proxy.c pad.c %EXTRA% %MH% %PX% %O%\ivjp.res /Fe%O%\winmm.dll /link /DEF:winmm.def kernel32.lib user32.lib || exit /b 1
echo BUILD OK %O%\winmm.dll
