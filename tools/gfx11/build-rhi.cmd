@echo off
rem Builds the rhi test. Usage: tools\gfx11\build-rhi.cmd [x86|x64] [out dir]
setlocal
set ARCH=%1
if "%ARCH%"=="" set ARCH=x64
set OUT=%~2
if "%OUT%"=="" set OUT=D:\OpenBF2\out\dx11\rhi-%ARCH%
set REPO=%~dp0..\..
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VS=%%i
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" %ARCH% >nul
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /EHsc /std:c++14 /W3 /O2 /MT /Fo"%OUT%\\" /Fe"%OUT%\rhitest.exe" "%REPO%\tools\gfx11\rhitest.cpp" "%REPO%\Code\BF2\Platform\Gfx11\rhi\RhiCommandList.cpp" "%REPO%\Code\BF2\Platform\Gfx11\rhi\d3d11\RhiD3D11.cpp" "%REPO%\Code\BF2\Platform\Gfx11\rhi\d3d12\RhiD3D12.cpp" "%REPO%\Code\BF2\Platform\Gfx11\rhi\RhiReplay.cpp" "%REPO%\Code\BF2\Platform\Gfx11\rhi\RhiValidate.cpp" "%REPO%\Code\BF2\Platform\Gfx11\rhi\RhiPipelineCache.cpp" "%REPO%\Code\BF2\Platform\Gfx11\rhi\RhiPipelineAhead.cpp" "%REPO%\Code\BF2\Platform\Gfx11\rhi\RhiReflect.cpp" d3dcompiler.lib dxguid.lib
