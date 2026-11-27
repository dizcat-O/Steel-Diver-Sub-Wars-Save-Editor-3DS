@echo off
rem Builds the host test driver for source/save.c with MSVC (Visual Studio 2022 Community).
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0.."
cl /nologo /O2 /W3 /D_CRT_SECURE_NO_WARNINGS /Fo:tests\ /Fe:tests\save_cli.exe tests\save_cli.c source\save.c
