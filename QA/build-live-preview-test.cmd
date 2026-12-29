@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
set "P=%~dp0..\"
set "S=%P%..\..\sdk"
set "Q=%S%\qt6\include"
set "PATH=C:\Program Files\obs-studio\bin\64bit;%PATH%"
pushd "%~dp0"
cl /nologo /std:c++20 /Zc:__cplusplus /EHsc /utf-8 /O2 /MD /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DQT_NO_DEBUG /I"%P%source" /I"%S%" /I"%S%\obs-official\libobs" /I"%Q%" /I"%Q%\QtCore" /I"%Q%\QtGui" live-preview-test.cpp "%P%source\live_preview.cpp" /Fe:live-preview-test.exe /link "%S%\obs.lib" "%S%\qt6\lib\Qt6Core.lib" "%S%\qt6\lib\Qt6Gui.lib"
if errorlevel 1 (popd & exit /b 1)
live-preview-test.exe
set "RC=%errorlevel%"
popd
exit /b %RC%