@echo off
cd /d "%~dp0"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (echo C++ tools not found. & pause & exit /b 1)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
rem close the running test build, the C# RiceNotes.exe is left alone
taskkill /f /im RiceNotesCpp.exe >nul 2>&1
powershell -NoProfile -ExecutionPolicy Bypass -File make-icon.ps1
if errorlevel 1 (echo BUILD FAILED & pause & exit /b 1)
rc /nologo fonts.rc
if errorlevel 1 (echo BUILD FAILED & pause & exit /b 1)
cl /nologo /std:c++20 /utf-8 /W3 /O1 /MT /EHsc /DUNICODE /D_UNICODE main.cpp ocr.cpp fonts.res /Fe:RiceNotesCpp.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib imm32.lib d2d1.lib dwrite.lib shell32.lib windowsapp.lib
if errorlevel 1 (echo BUILD FAILED & pause & exit /b 1)
for %%f in (RiceNotesCpp.exe) do echo OK - size: %%~zf bytes
start "" RiceNotesCpp.exe
pause
