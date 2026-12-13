@echo off
rem Build clr_lalr.exe with Visual Studio (MSVC)
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0"
cl /nologo /W4 /Zi /Od clr_lalr.c /Fe:clr_lalr.exe
