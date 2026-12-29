@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
set "S=%~dp0..\sdk"
if defined CLIPDOCK_SDK set "S=%CLIPDOCK_SDK%"
set "PATH=C:\Program Files\obs-studio\bin\64bit;%PATH%"
cl /nologo /std:c++20 /Zc:__cplusplus /utf-8 /EHsc /MD /I"%S%\qt6\include" /I"%S%\qt6\include\QtCore" /I"..\source" completion-sound-test.cpp /Fe:completion-sound-test.exe /link /LIBPATH:"%S%\qt6\lib" Qt6Core.lib
if errorlevel 1 exit /b 1
completion-sound-test.exe
exit /b %errorlevel%
