@echo off
setlocal
for %%I in ("%~dp0..\..") do set "ROOT=%%~fI"
if not exist "%ROOT%\build\tests" mkdir "%ROOT%\build\tests"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
cl /nologo /O2 /MT /W4 /WX /EHsc /std:c++17 /utf-8 "%~dp0compatibility.cpp" /Fo"%ROOT%\build\tests\compatibility.obj" /Fe:"%ROOT%\build\tests\compatibility.exe" /link version.lib
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%ROOT%\build\tests\compatibility.exe" "%ROOT%\build\out\CharacterCreatorChineseHook.dll" "%ROOT%\..\_ThirdParty\Qt\5.12.5\msvc2017_64\bin"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%ROOT%\build\tests\compatibility.exe" "%ROOT%\build\out\CharacterCreatorChineseHook.dll" "%ROOT%\..\_ThirdParty\Qt\5.15.2\msvc2019_64\bin"
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
"%ROOT%\build\tests\compatibility.exe" "%ROOT%\build\out\CharacterCreatorChineseHook.dll" "%ROOT%\..\_ThirdParty\Qt\5.6.1\msvc2015_64\bin" reject
if errorlevel 1 exit /b 1
if not errorlevel 0 exit /b 1
python "%~dp0test_qt_family.py"
exit /b %ERRORLEVEL%
