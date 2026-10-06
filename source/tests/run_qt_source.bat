@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "QT=%ROOT%\..\_ThirdParty\Qt\5.12.5\msvc2017_64"
if not exist "%ROOT%\build\tests" mkdir "%ROOT%\build\tests"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MD /W4 /WX /EHsc /std:c++17 /Zc:__cplusplus /permissive- /utf-8 /I"%QT%\include" "%~dp0qt_source.cpp" /Fo"%ROOT%\build\tests\qt_source.obj" /Fe:"%ROOT%\build\tests\qt_source.exe" /link "%QT%\lib\Qt5Core.lib" "%QT%\lib\Qt5Gui.lib" "%QT%\lib\Qt5Qml.lib" "%QT%\lib\Qt5Quick.lib"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "ORIGINAL_PATH=%PATH%"
set "PATH=%QT%\bin;%ORIGINAL_PATH%"
set "QT_QPA_PLATFORM=offscreen"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%QT%\plugins\platforms"
set "QML2_IMPORT_PATH=%QT%\qml"
"%ROOT%\build\tests\qt_source.exe" "%ROOT%\source\translations\dictionary_qt_source_zh.json"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
set "QT=%ROOT%\..\_ThirdParty\Qt\5.15.2\msvc2019_64"
set "PATH=%QT%\bin;%ORIGINAL_PATH%"
set "QT_QPA_PLATFORM_PLUGIN_PATH=%QT%\plugins\platforms"
set "QML2_IMPORT_PATH=%QT%\qml"
"%ROOT%\build\tests\qt_source.exe" "%ROOT%\source\translations\dictionary_qt_source_zh.json"
exit /b %ERRORLEVEL%
