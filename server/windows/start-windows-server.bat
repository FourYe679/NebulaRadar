@echo off
chcp 65001 >nul
rem Start the radar server from the package root, so web and map tiles resolve.
cd /d "%~dp0..\.."
echo [run] http://127.0.0.1:8080/
build\NebulaNode.exe --ws-port 8080 --http-port 8080
pause
