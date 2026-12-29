@echo off
setlocal
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
set "P=%~dp0"
set "S=%~dp0..\sdk\qt6"
if defined CLIPDOCK_SDK set "S=%CLIPDOCK_SDK%\qt6"
set "Q=%S%\include"
cd /d "%P%"
cl /nologo /std:c++20 /Zc:__cplusplus /EHsc /utf-8 /O2 /MD /DQT_NO_DEBUG /I"%Q%" /I"%Q%\QtCore" /I"%Q%\QtGui" /I"%Q%\QtWidgets" /I"%P%..\source" trim-dialog-test.cpp "%P%..\source\trim_dialog.cpp" trim-tools-test.cpp /Fe:trim-dialog-test.exe /link /NOLOGO "%S%\lib\Qt6Core.lib" "%S%\lib\Qt6Gui.lib" "%S%\lib\Qt6Widgets.lib"
exit /b %errorlevel%