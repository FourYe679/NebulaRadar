@echo off
chcp 65001 >nul
rem Build the Xingye Windows server (NebulaNode.exe).
rem Shared sources live in ..\src (one function per file);
rem the executable is written to the package root build folder
rem so the server can find web and the map tile indexes at runtime.
setlocal
set "ROOT=%~dp0..\.."
set "SRC=%~dp0..\src"
set "OUT=%ROOT%\build"
set "MSVC=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\MSVC\14.44.35207"
set "KITS=C:\Program Files (x86)\Windows Kits\10"
set "SDKINC=%KITS%\Include\10.0.26100.0"
set "SDKLIB=%KITS%\Lib\10.0.26100.0"
set "CLCMD=%MSVC%\bin\Hostx64\x64\cl.exe"
set "RCCMD=%KITS%\bin\10.0.26100.0\x64\rc.exe"
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%OUT%"

rem Collect every translation unit; a response file would break non-ASCII paths.
set "SRCS="
for %%f in ("%SRC%\*.cpp") do call set "SRCS=%%SRCS%% "%%~f""

"%RCCMD%" /nologo /fo "%OUT%\nebula_node.res" "%ROOT%\build\nebula_node.rc"
if errorlevel 1 goto fail
"%CLCMD%" /nologo /EHsc /O2 /W3 /std:c++17 /utf-8 /D _CRT_SECURE_NO_WARNINGS ^
  /I"%SRC%" /I"%SDKINC%\um" /I"%SDKINC%\shared" /I"%SDKINC%\ucrt" /I"%MSVC%\include" ^
  /Fe:"%OUT%\NebulaNode.exe" %SRCS% "%OUT%\nebula_node.res" ^
  /link /libpath:"%SDKLIB%\um\x64" /libpath:"%MSVC%\lib\x64" /libpath:"%SDKLIB%\ucrt\x64" ^
  Ws2_32.lib Advapi32.lib
if errorlevel 1 goto fail
del /q "%OUT%\*.obj" "%OUT%\*.res" 2>nul
echo BUILT: %OUT%\NebulaNode.exe
exit /b 0
:fail
echo BUILD FAILED
exit /b 1
