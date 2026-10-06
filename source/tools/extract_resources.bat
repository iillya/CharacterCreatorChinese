@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
set "QT=%ROOT%\..\_ThirdParty\Qt\5.15.2\msvc2019_64"
if not exist "%ROOT%\build\tools" mkdir "%ROOT%\build\tools"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /O2 /MD /EHsc /std:c++17 /Zc:__cplusplus /utf-8 /I"%QT%\include" "%~dp0extract_resources.cpp" /Fo"%ROOT%\build\tools\extract_resources.obj" /Fe:"%ROOT%\build\tools\extract_resources.exe" /link "%QT%\lib\Qt5Core.lib"
if errorlevel 1 exit /b 1
set "PATH=%QT%\bin;%PATH%"
"%ROOT%\build\tools\extract_resources.exe" "C:\Program Files\Reallusion\Character Creator 5\Resource" "%ROOT%\build\extraction\resources"
exit /b %ERRORLEVEL%
