@echo off
chcp 65001 >nul
title iPad HID Web Controller
echo ============================================
echo   iPad HID Web Controller
echo ============================================
echo Starting local server...
echo Opening browser at http://127.0.0.1:8765/
echo Keep this window open while using the page.
echo ============================================
start "" "http://127.0.0.1:8765/"
"C:\Espressif\tools\python\v5.5.5\venv\Scripts\python.exe" "%~dp0server.py"
pause
