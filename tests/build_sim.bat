@echo off
rem Headless UI simulation: ui.c + views.c + save.c + gamedata.c with stubbed libctru / citro2d (MSVC).
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0.."
cl /nologo /O1 /W3 /wd4996 /wd4244 /D_CRT_SECURE_NO_WARNINGS /Itests\stubs /Fo:tests\ /Fe:tests\ui_sim.exe /DAPP_VERSION=\"1.1.3\" tests\ui_sim.c source\ui.c source\views.c source\save.c source\gamedata.c source\updater.c source\mjson.c source\sha256.c
