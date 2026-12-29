@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
set "SDK=%~dp0..\..\sdk"
if defined CLIPDOCK_SDK set "SDK=%CLIPDOCK_SDK%"
set "SRC=%~dp0..\..\source"
pushd "%~dp0"
cl.exe /nologo /std:c++20 /Zc:__cplusplus /EHsc /utf-8 /O2 /MD /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DQT_NO_DEBUG /I"%SDK%\qt6\include" /I"%SDK%\qt6\include\QtCore" "%SRC%\clip_export_test.cpp" "%SRC%\clip_export.cpp" /Fe:clip-export-compat.exe /link /NOLOGO "%SDK%\qt6\lib\Qt6Core.lib"
set RC=%errorlevel%
popd
exit /b %RC%
