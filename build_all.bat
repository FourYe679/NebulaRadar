@echo off
chcp 65001 >nul
rem Xingye build: user-mode collector plus the Windows server.
rem Linux server binaries are produced by server\linux\build.sh on a Linux host.
setlocal
call "%~dp0client\build.bat"
if errorlevel 1 exit /b 1
call "%~dp0server\windows\build.bat"
if errorlevel 1 exit /b 1
rem Keep only deliverable executables and reusable source resources.
del /q "%~dp0build\*.obj" "%~dp0build\*.res" 2>nul
echo.
echo Build complete: build\NebulaAgent.exe and build\NebulaNode.exe
exit /b 0
