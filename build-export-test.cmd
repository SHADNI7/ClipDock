@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
set "P=%~dp0"
set "S=%P%sdk"
if defined CLIPDOCK_SDK set "S=%CLIPDOCK_SDK%"
set "Q=%S%\qt6\include"
pushd "%P%build"
cl.exe /nologo /std:c++20 /Zc:__cplusplus /EHsc /utf-8 /O2 /MD /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DQT_NO_DEBUG /I"%Q%" /I"%Q%\QtCore" "%P%source\clip_export_test.cpp" "%P%source\clip_export.cpp" /Fe:clip-export-test.exe /link /NOLOGO "%S%\qt6\lib\Qt6Core.lib"
set RC=%errorlevel%
popd
exit /b %RC%