@echo off
setlocal
set "SDK=%~dp0..\..\sdk"
if defined CLIPDOCK_SDK set "SDK=%CLIPDOCK_SDK%"
set "W=%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /Zc:__cplusplus /utf-8 /O2 /MD /LD /DWIN32_LEAN_AND_MEAN /DNOMINMAX /DQT_NO_DEBUG /I"%SDK%" /I"%SDK%\obs-official\libobs" /I"%SDK%\obs-official\frontend\api" /I"%SDK%\qt6\include" /I"%SDK%\qt6\include\QtCore" /I"%SDK%\qt6\include\QtGui" /I"%SDK%\qt6\include\QtWidgets" "%W%clipdock_qa.cpp" "%SDK%\obs.lib" "%SDK%\obs-frontend-api.lib" "%SDK%\qt6\lib\Qt6Core.lib" "%SDK%\qt6\lib\Qt6Gui.lib" "%SDK%\qt6\lib\Qt6Widgets.lib" /Fo"%W%clipdock_qa.obj" /link /OUT:"%W%clipdock-qa.dll" /IMPLIB:"%W%clipdock-qa.lib"
if errorlevel 1 exit /b 1
exit /b 0

