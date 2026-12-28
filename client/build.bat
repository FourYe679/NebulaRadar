@echo off
chcp 65001 >nul
rem Build the Xingye user-mode collector (NebulaAgent.exe).
rem Sources live in src\; wr.h and obf_strings.h stay in this folder.
rem Every .cpp under src\ is compiled, one function per file.
setlocal
set "ROOT=%~dp0.."
set "OUT=%ROOT%\build"
set "MSVC=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.44.35207"
set "KITS=C:\Program Files (x86)\Windows Kits\10"
set "SDKINC=%KITS%\Include\10.0.26100.0"
set "SDKLIB=%KITS%\Lib\10.0.26100.0"
set "CLCMD=%MSVC%\bin\Hostx64\x64\cl.exe"
set "RCCMD=%KITS%\bin\10.0.26100.0\x64\rc.exe"
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%OUT%"

rem Collect every translation unit into the SRCS variable and pass them directly.
rem A response file is avoided on purpose: its encoding breaks non-ASCII paths.
set "SRCS="
for %%f in ("%~dp0src\*.cpp") do call set "SRCS=%%SRCS%% "%%~f""

"%RCCMD%" /nologo /fo "%OUT%\nebula.res" "%ROOT%\build\nebula.rc"
if errorlevel 1 goto fail
"%CLCMD%" /nologo /EHsc /O2 /GL /Gy /W3 /std:c++17 /utf-8 /D _CRT_SECURE_NO_WARNINGS ^
  /I"%~dp0." /I"%~dp0src" /I"%SDKINC%\um" /I"%SDKINC%\shared" /I"%SDKINC%\ucrt" /I"%MSVC%\include" ^
  /Fe:"%OUT%\NebulaAgent.exe" %SRCS% "%OUT%\nebula.res" ^
  /link /LTCG /OPT:REF /OPT:ICF /RELEASE ^
  /libpath:"%SDKLIB%\um\x64" /libpath:"%MSVC%\lib\x64" /libpath:"%SDKLIB%\ucrt\x64" ^
  Ws2_32.lib Advapi32.lib
if errorlevel 1 goto fail
del /q "%OUT%\*.obj" "%OUT%\*.res" 2>nul
echo BUILT: %OUT%\NebulaAgent.exe
exit /b 0
:fail
echo BUILD FAILED
exit /b 1
