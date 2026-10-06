@echo off
setlocal EnableExtensions
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
if not errorlevel 0 exit /b 1
for %%V in (5.12.5 5.15.2) do (
    if "%%V"=="5.12.5" (set "KIT=msvc2017_64") else (set "KIT=msvc2019_64")
    call :run_version %%V
    if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
if not errorlevel 0 exit /b 1
)
exit /b 0

:run_version
set "QT=%ROOT%\..\_ThirdParty\Qt\%~1\%KIT%"
set "OUT=%ROOT%\build\tests\quick-display-%~1"
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /O2 /MD /W4 /WX /EHsc /std:c++17 /Zc:__cplusplus /permissive- /utf-8 /I"%QT%\include" ^
 "%ROOT%\source\tests\quick_display.cpp" /Fo"%OUT%\test.obj" /Fe:"%OUT%\test.exe" ^
 /link "%QT%\lib\Qt5Core.lib" "%QT%\lib\Qt5Gui.lib" "%QT%\lib\Qt5Qml.lib" "%QT%\lib\Qt5Quick.lib" "%QT%\lib\Qt5Widgets.lib" "%QT%\lib\Qt5QuickWidgets.lib"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
if not errorlevel 0 exit /b 1
set "PATH=%QT%\bin;%PATH%"
set "QT_QPA_PLATFORM=offscreen"
set "QT_QUICK_BACKEND=software"
set "QT_QPA_FONTDIR=%WINDIR%\Fonts"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%QT%\plugins\platforms"
set "QML2_IMPORT_PATH=%QT%\qml"
"%OUT%\test.exe"
exit /b %ERRORLEVEL%
