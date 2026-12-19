@echo off
rem Offline pixel shader compare (ps_1_x with d3dx9_31 vs ps_2_x with d3dx9_43). Does not start the game. See README.md.
cd /d "%~dp0"
python -B shadercompare.py %*
echo.
echo Report: D:\OpenBF2\out\dx9-pure-43\shadercompare\results.md
pause
