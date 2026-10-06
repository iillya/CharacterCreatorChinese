@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "QT=%ROOT%\..\_ThirdParty\Qt\5.12.5\msvc2017_64"
set "OUT=%ROOT%\build\release-acceptance"
if not exist "%OUT%" mkdir "%OUT%"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MD /W4 /WX /EHsc /std:c++17 /Zc:__cplusplus /utf-8 /I"%QT%\include" "%~dp0release_paint_acceptance.cpp" /Fo"%OUT%\release_paint_acceptance.obj" /Fe:"%OUT%\release_paint_acceptance.exe" /link "%QT%\lib\Qt5Core.lib" "%QT%\lib\Qt5Gui.lib" "%QT%\lib\Qt5Widgets.lib"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%~dp0run_release_acceptance.py"
exit /b %ERRORLEVEL%
