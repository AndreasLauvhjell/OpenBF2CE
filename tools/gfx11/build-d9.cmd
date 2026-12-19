@echo off
rem Builds the D3D9 layer test. Usage: tools\gfx11\build-d9.cmd [x86|x64] [out dir]
setlocal
set "ARCH=%~1"
if "%ARCH%"=="" set ARCH=x64
set "OUT=%~2"
if "%OUT%"=="" set "OUT=D:\OpenBF2\out\dx11\d9-%ARCH%"
set "REPO=%~dp0..\.."
set "P=%REPO%\Code\BF2\Platform"
if not exist "%OUT%\obj" mkdir "%OUT%\obj"
call "%REPO%\Code\Build\vsdevcmd.cmd" %ARCH% >nul || exit /b 1
cl /nologo /std:c++14 /EHsc /O2 /MT /W3 /MP /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DBF2_GFX_DX11=1 /DDEDICATED=0 /DBF2_IMAGE_RENDDX9=1 /FI"%REPO%\Code\BF2\Core\BuildConfig.h" /Fo"%OUT%\obj\\" /Fe"%OUT%\d9test.exe" "%~dp0d9test.cpp" "%P%\Gfx11\d9\D9Device.cpp" "%P%\Gfx11\d9\D9Resources.cpp" "%P%\Gfx11\d9\D9Draw.cpp" "%P%\Gfx11\d9\D9Fixed.cpp" "%P%\Gfx11\d9\D9Effect.cpp" "%P%\Gfx11\d9\D9Asm.cpp" "%P%\Gfx\Effect\Runtime.cpp" "%P%\Gfx11\rhi\RhiCommandList.cpp" "%P%\Gfx11\rhi\d3d11\RhiD3D11.cpp" "%P%\Gfx11\fx\Sm5Compiler.cpp" "%P%\Gfx11\fx\Ps1Translate.cpp" "%P%\Gfx11\fx\Sm5Link.cpp" "%P%\Gfx\Effect\FxBuild.cpp" "%P%\Gfx\Effect\FxParser.cpp" "%P%\Gfx\Effect\FxStates.cpp" "%P%\Gfx\Effect\D3DAsm.cpp" d3dcompiler.lib dxguid.lib user32.lib gdi32.lib || exit /b 1
