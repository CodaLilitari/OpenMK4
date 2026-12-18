@echo off
rem Build the OpenMK4 hook proxy (dsound.dll) and its host-side test
rem harness. Toolchain: MSVC x86 from Visual Studio (2022/18),
rem located via vswhere. Output goes to <repo>\build\hook (gitignored).
rem Usage: build.bat [test]   -- "test" also runs the harness.
setlocal
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT (echo Visual Studio not found via vswhere & exit /b 1)
call "%VSROOT%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 (echo vcvars32 failed & exit /b 1)

set "OUT=..\..\build\hook"
if not exist "%OUT%" mkdir "%OUT%"
set "CFLAGS=/nologo /W4 /WX /O2 /MT /D_CRT_SECURE_NO_WARNINGS"

set "REP_SRCS=replacements.c reg_thunk.c rep_fsys.c rep_config.c rep_audio.c rep_engine.c"

cl %CFLAGS% /LD /Fe"%OUT%\dsound.dll" dsound_proxy.c hook.c mci_cue.c %REP_SRCS% trace.c sha256.c advapi32.lib gdi32.lib /link /DEF:dsound.def
if errorlevel 1 exit /b 1

cl %CFLAGS% /Fe"%OUT%\test_harness.exe" test_harness.c hook.c mci_cue.c %REP_SRCS% trace.c sha256.c advapi32.lib gdi32.lib
if errorlevel 1 exit /b 1

del /q *.obj "%OUT%\*.exp" "%OUT%\*.lib" 2>nul
echo Built: %OUT%\dsound.dll, %OUT%\test_harness.exe

if /i "%1"=="test" (
    "%OUT%\test_harness.exe" "%OUT%\dsound.dll" "E:\OpenMK4-work\install\MK4.EXE"
    exit /b %errorlevel%
)
