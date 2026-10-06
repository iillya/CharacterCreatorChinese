@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "QT=%ROOT%\..\_ThirdParty\Qt\5.12.5\msvc2017_64"
if not exist "%ROOT%\build\launcher-smoke" mkdir "%ROOT%\build\launcher-smoke"
if not exist "%ROOT%\build\tests" mkdir "%ROOT%\build\tests"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MD /W4 /WX /EHsc /std:c++17 /Zc:__cplusplus /permissive- /utf-8 /I"%QT%\include" "%~dp0launcher_smoke.cpp" /Fo"%ROOT%\build\tests\launcher_smoke.obj" /Fe:"%ROOT%\build\launcher-smoke\CharacterCreator.exe" /link "%QT%\lib\Qt5Core.lib" "%QT%\lib\Qt5Gui.lib" "%QT%\lib\Qt5Widgets.lib" "%QT%\lib\Qt5Qml.lib" "%QT%\lib\Qt5Quick.lib" "%QT%\lib\Qt5QuickWidgets.lib"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MD /W4 /WX /LD /EHsc /std:c++17 /Zc:__cplusplus /permissive- /utf-8 /I"%QT%\include" "%~dp0late_metrics.cpp" /Fo"%ROOT%\build\tests\late_metrics.obj" /Fe:"%ROOT%\build\launcher-smoke\LateMetrics.dll" /link /IMPLIB:"%ROOT%\build\tests\late_metrics.lib" "%QT%\lib\Qt5Core.lib" "%QT%\lib\Qt5Gui.lib"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%~dp0test_launcher_smoke.py"
exit /b %ERRORLEVEL%
