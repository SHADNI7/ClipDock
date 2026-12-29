@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
set "P=%~dp0"
set "S=%P%sdk"
if defined CLIPDOCK_SDK set "S=%CLIPDOCK_SDK%"
set "Q=%S%\qt6\include"
set "INC=/I"%S%" /I"%S%\obs-official\libobs" /I"%S%\obs-official\frontend\api" /I"%Q%" /I"%Q%\QtCore" /I"%Q%\QtGui" /I"%Q%\QtWidgets""
if not exist "%P%build" mkdir "%P%build"
pushd "%P%build"
if "%1"=="link" goto linkstep
cl.exe /nologo /std:c++20 /Zc:__cplusplus /EHsc /utf-8 /O2 /MD /c /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DQT_NO_DEBUG %INC% "%P%source\clip_export.cpp" "%P%source\clip_dock.cpp"
if errorlevel 1 (popd & exit /b 1)
if "%1"=="objects" (popd & exit /b 0)
cl.exe /nologo /std:c++20 /Zc:__cplusplus /EHsc /utf-8 /O2 /MD /c /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DQT_NO_DEBUG %INC% "%P%source\chords.cpp" "%P%source\live_preview.cpp" "%P%source\clip_options.cpp" "%P%source\trim_dialog.cpp" "%P%source\cover_tools.cpp"
if errorlevel 1 (popd & exit /b 1)
:linkstep
rc.exe /nologo /fo clip_dock.res "%P%source\clip_dock.rc"
if errorlevel 1 (popd & exit /b 1)
link.exe /NOLOGO /DLL /MACHINE:X64 /OUT:clip-dock.dll /IMPLIB:clip-dock.lib clip_export.obj clip_dock.obj chords.obj live_preview.obj clip_options.obj trim_dialog.obj cover_tools.obj clip_dock.res "%S%\obs.lib" "%S%\obs-frontend-api.lib" "%S%\qt6\lib\Qt6Core.lib" "%S%\qt6\lib\Qt6Gui.lib" "%S%\qt6\lib\Qt6Widgets.lib" user32.lib winmm.lib
set "RC=%errorlevel%"
popd
exit /b %RC%