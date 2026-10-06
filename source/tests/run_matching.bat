@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "QT=%ROOT%\..\_ThirdParty\Qt\5.12.5\msvc2017_64"
if not exist "%ROOT%\build\tests" mkdir "%ROOT%\build\tests"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MD /W4 /WX /EHsc /std:c++17 /Zc:__cplusplus /permissive- /utf-8 /I"%QT%\include" "%~dp0matching.cpp" /Fo"%ROOT%\build\tests\matching.obj" /Fe:"%ROOT%\build\tests\matching.exe" /link "%QT%\lib\Qt5Core.lib" "%QT%\lib\Qt5Gui.lib" "%QT%\lib\Qt5Widgets.lib" "%QT%\lib\Qt5Qml.lib" "%QT%\lib\Qt5Quick.lib" "%QT%\lib\Qt5QuickWidgets.lib" user32.lib shell32.lib version.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "ORIGINAL_PATH=%PATH%"
set "PATH=%QT%\bin;%ORIGINAL_PATH%"
set "QT_QPA_PLATFORM=offscreen"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%QT%\plugins\platforms"
set "QML2_IMPORT_PATH=%QT%\qml"
"%ROOT%\build\tests\matching.exe" "%ROOT%\build\out" >"%ROOT%\build\tests\matching-5.12.5.txt"
set "TEST_RESULT=%ERRORLEVEL%"
type "%ROOT%\build\tests\matching-5.12.5.txt"
if not "%TEST_RESULT%"=="0" exit /b %TEST_RESULT%
set "QT=%ROOT%\..\_ThirdParty\Qt\5.15.2\msvc2019_64"
set "PATH=%QT%\bin;%ORIGINAL_PATH%"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%QT%\plugins\platforms"
set "QML2_IMPORT_PATH=%QT%\qml"
"%ROOT%\build\tests\matching.exe" "%ROOT%\build\out" >"%ROOT%\build\tests\matching-5.15.2.txt"
set "TEST_RESULT=%ERRORLEVEL%"
type "%ROOT%\build\tests\matching-5.15.2.txt"
exit /b %TEST_RESULT%
