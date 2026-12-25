@echo off
rem Builds the offline DX11 tools (x64) into %1 (default D:\OpenBF2\out\dx11\tools). No game code is linked.
setlocal
set "REPO=%~dp0..\.."
set "OUT=%~1"
if "%OUT%"=="" set "OUT=D:\OpenBF2\out\dx11\tools"
if not exist "%OUT%\obj" mkdir "%OUT%\obj"
call "%REPO%\Code\Build\vsdevcmd.cmd" x64 >nul || exit /b 1
set "FX=%REPO%\Code\BF2\Platform\Gfx\Effect"
cl /nologo /std:c++17 /EHsc /O2 /W3 /DBF2_GFX_DX11=1 /DDEDICATED=0 /DBF2_IMAGE_RENDDX9=1 /FI"%REPO%\Code\BF2\Core\BuildConfig.h" /Fo"%OUT%\obj\\" /Fe"%OUT%\fxsm5.exe" "%~dp0fxsm5.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\Sm5Compiler.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\ShaderKey.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\ShaderLater.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\ShaderPack.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\Ps1Translate.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\Sm5Link.cpp" "%FX%\FxBuild.cpp" "%FX%\FxParser.cpp" "%FX%\FxStates.cpp" "%FX%\D3DAsm.cpp" d3dcompiler.lib dxguid.lib || exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /W3 /DBF2_GFX_DX11=1 /DDEDICATED=0 /DBF2_IMAGE_RENDDX9=1 /FI"%REPO%\Code\BF2\Core\BuildConfig.h" /Fo"%OUT%\obj\\" /Fe"%OUT%\fxsm51.exe" "%~dp0fxsm51.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\Sm5Compiler.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\ShaderKey.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\ShaderLater.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\ShaderPack.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\Ps1Translate.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\Sm5Link.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\Sm51Text.cpp" "%FX%\FxBuild.cpp" "%FX%\FxParser.cpp" "%FX%\FxStates.cpp" "%FX%\D3DAsm.cpp" d3dcompiler.lib dxguid.lib || exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /W3 /DBF2_GFX_DX11=1 /DDEDICATED=0 /DBF2_IMAGE_RENDDX9=1 /FI"%REPO%\Code\BF2\Core\BuildConfig.h" /Fo"%OUT%\obj\\" /Fe"%OUT%\effecttest.exe" "%~dp0effecttest.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\Sm5Compiler.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\ShaderKey.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\ShaderLater.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\ShaderPack.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\Ps1Translate.cpp" "%REPO%\Code\BF2\Platform\Gfx11\fx\Sm5Link.cpp" "%REPO%\Code\BF2\Platform\Gfx\Effect\Runtime.cpp" "%FX%\FxBuild.cpp" "%FX%\FxParser.cpp" "%FX%\FxStates.cpp" "%FX%\D3DAsm.cpp" d3dcompiler.lib dxguid.lib || exit /b 1
