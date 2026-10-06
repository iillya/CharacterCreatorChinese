@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "QT=%ROOT%\..\_ThirdParty\Qt\5.12.5\msvc2017_64"
set "OUTPUT=%ROOT%\build\toggle-performance"
if not exist "%OUTPUT%" mkdir "%OUTPUT%"
set "BASELINE="
set "LABEL=after"
if /I "%~1"=="--baseline" set "BASELINE=/DCHARACTERCREATOR_TOGGLE_BASELINE"
if /I "%~1"=="--baseline" set "LABEL=before"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MD /W4 /WX /EHsc /std:c++17 /Zc:__cplusplus /permissive- /utf-8 %BASELINE% /I"%ROOT%\source" /I"%QT%\include" "%~dp0toggle_performance.cpp" /Fo"%OUTPUT%\toggle-%LABEL%.obj" /Fe:"%OUTPUT%\toggle-%LABEL%.exe" /link "%QT%\lib\Qt5Core.lib" "%QT%\lib\Qt5Gui.lib" "%QT%\lib\Qt5Widgets.lib" "%QT%\lib\Qt5Qml.lib" "%QT%\lib\Qt5Quick.lib" "%QT%\lib\Qt5QuickWidgets.lib" user32.lib shell32.lib version.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "ORIGINAL_PATH=%PATH%"
set "QT_QPA_PLATFORM=offscreen"
set "QT_QPA_FONTDIR=%WINDIR%\Fonts"
set "QT_QUICK_BACKEND=software"
for %%V in (5.12.5 5.15.2) do (
    if "%%V"=="5.15.2" set "QT=%ROOT%\..\_ThirdParty\Qt\5.15.2\msvc2019_64"
    call :measure %%V
    if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
)
exit /b 0
:measure
set "PATH=%QT%\bin;%ORIGINAL_PATH%"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%QT%\plugins\platforms"
set "QML2_IMPORT_PATH=%QT%\qml"
"%OUTPUT%\toggle-%LABEL%.exe" "%ROOT%\build\out" >"%OUTPUT%\%LABEL%-%1.json"
exit /b %ERRORLEVEL%
