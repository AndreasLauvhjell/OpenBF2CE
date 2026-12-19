@echo off
rem [TEMP] Builds and runs the menu journeys against the x64 libraries of the modern menu build.
rem Usage: run-journeys.cmd [build directory of the x64 client] [output directory]
setlocal
set "BUILD=%~1"
if "%BUILD%"=="" set "BUILD=D:\OpenBF2\out\menu\x64\client"
set "OUT=%~2"
if "%OUT%"=="" set "OUT=D:\OpenBF2\out\menu\journeys"
set "SRC=%~dp0"
set "MENU=%SRC%..\..\BF2\Menu\Modern"
call "%SRC%..\..\Build\vsdevcmd.cmd" x64 >nul
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /EHsc /MD /std:c++17 /D_ITERATOR_DEBUG_LEVEL=0 /I "%MENU%" /Fo"%OUT%\\" /Fe"%OUT%\journeys.exe" "%SRC%journeys.cpp" /link ole32.lib mfuuid.lib "%BUILD%\bf2_modernmenu_ui.lib" "%BUILD%\bf2_freetype.lib" d3d9.lib user32.lib advapi32.lib
if errorlevel 1 exit /b 1
"%OUT%\journeys.exe" "%MENU%\pages" "%SRC%journeys.txt"
