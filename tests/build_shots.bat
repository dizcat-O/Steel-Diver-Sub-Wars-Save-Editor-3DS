@echo off
rem Records draw calls of the real UI code for README screenshots (then: python tests/render_shots.py).
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
cd /d "%~dp0.."
if not exist tests\_shots mkdir tests\_shots
cl /nologo /O1 /W3 /wd4996 /wd4244 /D_CRT_SECURE_NO_WARNINGS /Itests\stubs /Fo:tests\ /Fe:tests\shot.exe tests\shot.c source\ui.c source\views.c source\save.c source\gamedata.c
if errorlevel 1 exit /b 1
tests\shot.exe
