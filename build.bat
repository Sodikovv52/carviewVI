@echo off
rem Builds carviewVI.exe and carviewVI-cli.exe into the dist folder. Needs Visual Studio 2022 (or its Build Tools) with C++ and the Windows SDK.
setlocal
cd /d "%~dp0"
where cl >nul 2>nul && goto ready
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if exist "%VSW%" for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS for %%e in (BuildTools Community Professional Enterprise) do for %%p in ("%ProgramFiles%" "%ProgramFiles(x86)%") do if exist "%%~p\Microsoft Visual Studio\2022\%%e\VC\Auxiliary\Build\vcvars64.bat" set "VS=%%~p\Microsoft Visual Studio\2022\%%e"
if not defined VS echo Visual Studio C++ tools were not found & exit /b 1
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
:ready
if not exist obj mkdir obj
if not exist dist mkdir dist
for %%s in ("vs_5_0 vs car_vs" "ps_5_0 ps car_ps" "vs_5_0 dvs dyn_vs" "ps_5_0 dps dyn_ps") do for /f "tokens=1-3" %%a in (%%s) do fxc /nologo /O3 /T %%a /E %%b /Vn g_%%b /Fh obj\%%c.h shaders\car.hlsl >nul 2>nul || (echo shader %%b failed & exit /b 1)
rc /nologo /dGUI /fo obj\gui.res src\carviewVI.rc || exit /b 1
rc /nologo /fo obj\cli.res src\carviewVI.rc || exit /b 1
set CORE=src\base.cpp src\zft.cpp src\geo.cpp src\json.cpp src\car.cpp src\checks.cpp src\image.cpp src\render.cpp src\shot.cpp
set OPT=/nologo /std:c++20 /utf-8 /O1 /Ob2 /GL /Gy /Gw /MP4 /EHsc /MT /W3 /wd4244 /wd4267 /wd4305 /wd4996 /DNDEBUG /Iobj
cl %OPT% /c /Foobj\ %CORE% src\ui.cpp src\app.cpp src\cli.cpp || exit /b 1
set LIBS=user32.lib d3d11.lib dxgi.lib ole32.lib windowscodecs.lib
set LINK_OPT=/nologo /LTCG /OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /RELEASE
set OBJ=obj\base.obj obj\zft.obj obj\geo.obj obj\json.obj obj\car.obj obj\checks.obj obj\image.obj obj\render.obj obj\shot.obj
link %LINK_OPT% /SUBSYSTEM:WINDOWS /OUT:dist\carviewVI.exe %OBJ% obj\ui.obj obj\app.obj obj\gui.res %LIBS% d2d1.lib dwrite.lib gdi32.lib shell32.lib comdlg32.lib uuid.lib || exit /b 1
link %LINK_OPT% /SUBSYSTEM:CONSOLE /OUT:dist\carviewVI-cli.exe %OBJ% obj\cli.obj obj\cli.res %LIBS% || exit /b 1
echo Done: dist\carviewVI.exe, dist\carviewVI-cli.exe
