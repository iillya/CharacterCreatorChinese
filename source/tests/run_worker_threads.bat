@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "QT=%ROOT%\..\_ThirdParty\Qt\5.12.5\msvc2017_64"
if not exist "%ROOT%\build\tests" mkdir "%ROOT%\build\tests"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MD /W4 /WX /EHsc /std:c++17 /Zc:__cplusplus /permissive- /utf-8 /I"%QT%\include" /I"%ROOT%\source" "%~dp0worker_threads.cpp" /Fo"%ROOT%\build\tests\worker_threads.obj" /Fe:"%ROOT%\build\tests\worker_threads.exe" /link "%QT%\lib\Qt5Core.lib" "%QT%\lib\Qt5Gui.lib" "%QT%\lib\Qt5Widgets.lib" "%QT%\lib\Qt5Qml.lib" "%QT%\lib\Qt5Quick.lib" "%QT%\lib\Qt5QuickWidgets.lib" user32.lib shell32.lib version.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "ORIGINAL_PATH=%PATH%"
set "PATH=%QT%\bin;%ORIGINAL_PATH%"
set "QT_QPA_PLATFORM=offscreen"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%QT%\plugins\platforms"
set "QT_QPA_FONTDIR=%WINDIR%\Fonts"
"%ROOT%\build\tests\worker_threads.exe"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "QT=%ROOT%\..\_ThirdParty\Qt\5.15.2\msvc2019_64"
set "PATH=%QT%\bin;%ORIGINAL_PATH%"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%QT%\plugins\platforms"
"%ROOT%\build\tests\worker_threads.exe"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "HOST_QT=C:\Program Files\Reallusion\Character Creator 5\Bin64"
if not exist "%HOST_QT%\Qt5Core.dll" exit /b 0
set "PATH=%HOST_QT%;%QT%\bin;%ORIGINAL_PATH%"
set "QT_QPA_PLATFORM=windows"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%HOST_QT%\platforms"
echo Installed Character Creator Qt runtime:
"%ROOT%\build\tests\worker_threads.exe"
exit /b %ERRORLEVEL%
