@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
if not exist "%ROOT%\build\performance" mkdir "%ROOT%\build\performance"
if /I "%~1"=="--capture-baseline" copy /Y "%ROOT%\source\hook.cpp" "%ROOT%\build\performance\hook_before.cpp" >nul
if /I "%~1"=="--baseline" if not exist "%ROOT%\build\performance\hook_before.cpp" exit /b 2
set "QT=%ROOT%\..\_ThirdParty\Qt\5.12.5\msvc2017_64"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "BASELINE="
set "LABEL=after"
if /I "%~1"=="--baseline" set "BASELINE=/DCHARACTERCREATOR_PERF_BASELINE"
if /I "%~1"=="--baseline" set "LABEL=before"
set "OUTPUT=%ROOT%\build\performance"
if /I "%~1"=="--audit-baseline" set "BASELINE=/DCHARACTERCREATOR_AUDIT_BASELINE"
if /I "%~1"=="--audit-baseline" set "LABEL=before"
if /I "%~1"=="--audit-baseline" set "OUTPUT=%ROOT%\build\release-audit"
if /I "%~1"=="--audit" set "OUTPUT=%ROOT%\build\release-audit"
if not exist "%OUTPUT%" mkdir "%OUTPUT%"
cl /nologo /O2 /MD /W4 /WX /EHsc /std:c++17 /Zc:__cplusplus /permissive- /utf-8 %BASELINE% /I"%ROOT%\source" /I"%QT%\include" "%~dp0performance.cpp" /Fo"%OUTPUT%\performance-%LABEL%.obj" /Fe:"%OUTPUT%\performance-%LABEL%.exe" /link "%QT%\lib\Qt5Core.lib" "%QT%\lib\Qt5Gui.lib" "%QT%\lib\Qt5Widgets.lib" "%QT%\lib\Qt5Qml.lib" "%QT%\lib\Qt5Quick.lib" "%QT%\lib\Qt5QuickWidgets.lib" user32.lib shell32.lib version.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "ORIGINAL_PATH=%PATH%"
set "PATH=%QT%\bin;%ORIGINAL_PATH%"
set "QT_QPA_PLATFORM=offscreen"
set "QT_QPA_FONTDIR=%WINDIR%\Fonts"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%QT%\plugins\platforms"
set "QML2_IMPORT_PATH=%QT%\qml"
"%OUTPUT%\performance-%LABEL%.exe" "%ROOT%\build\out" >"%OUTPUT%\%LABEL%-5.12.5.json"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "QT=%ROOT%\..\_ThirdParty\Qt\5.15.2\msvc2019_64"
set "PATH=%QT%\bin;%ORIGINAL_PATH%"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%QT%\plugins\platforms"
set "QML2_IMPORT_PATH=%QT%\qml"
"%OUTPUT%\performance-%LABEL%.exe" "%ROOT%\build\out" >"%OUTPUT%\%LABEL%-5.15.2.json"
exit /b %ERRORLEVEL%
