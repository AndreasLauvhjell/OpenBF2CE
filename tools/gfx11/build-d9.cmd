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
set "G=%P%\Gfx"
set "FB=%REPO%\Code\RendDX9Abi\D3dxFallbackInclude"
if not exist "%OUT%\d3dx" mkdir "%OUT%\d3dx"
cl /nologo %D9_EXTRA% /c /std:c++14 /EHsc /O2 /MT /W0 /MP /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DBF2_D3DX_PORT=1 /DDEDICATED=0 /DBF2_IMAGE_RENDDX9=1 /FI"%REPO%\Code\BF2\Core\BuildConfig.h" /FI"%P%\Gfx11\d9\D9D3dxNames.h" /I"%FB%" /I"%REPO%\Code\RendDX9Abi" /Fo"%OUT%\d3dx\\" "%G%\Metal\D3DXGeometry.cpp" "%G%\Metal\D3DXImages.cpp" "%G%\Metal\D3DXLine.cpp" "%G%\Metal\D3DXMath.cpp" "%G%\Metal\D3DXMesh.cpp" "%G%\Metal\D3DXPixels.cpp" "%G%\Metal\D3DXTextures.cpp" "%G%\D3D9Forward\Native\D3DXResources.cpp" "%REPO%\Code\BF2\External\meshoptimizer\stripifier.cpp" "%~dp0d9testd3dx.cpp" || exit /b 1
cl /nologo %D9_EXTRA% /std:c++14 /EHsc /O2 /MT /W3 /MP /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DBF2_GFX_DX11=1 /DDEDICATED=0 /DBF2_IMAGE_RENDDX9=1 /FI"%REPO%\Code\BF2\Core\BuildConfig.h" /Fo"%OUT%\obj\\" /Fe"%OUT%\d9test.exe" "%~dp0d9test.cpp" "%P%\Gfx11\d9\D9Device.cpp" "%P%\Gfx11\d9\D9CoarseShading.cpp" "%P%\Gfx11\d9\D9DepthPicture.cpp" "%P%\Gfx11\d9\D9Resources.cpp" "%P%\Gfx11\d9\D9Draw.cpp" "%P%\Gfx11\d9\D9Fixed.cpp" "%P%\Gfx11\d9\D9Effect.cpp" "%P%\Gfx11\d9\D9Asm.cpp" "%P%\Gfx11\d9\LinkAhead.cpp" "%P%\Gfx\Effect\Runtime.cpp" "%P%\Gfx11\rhi\RhiCommandList.cpp" "%P%\Gfx11\rhi\d3d11\RhiD3D11.cpp" "%P%\Gfx11\rhi\d3d12\RhiD3D12.cpp" "%P%\Gfx11\rhi\RhiReplay.cpp" "%P%\Gfx11\rhi\RhiValidate.cpp" "%P%\Gfx11\rhi\RhiPipelineCache.cpp" "%P%\Gfx11\rhi\RhiPipelineAhead.cpp" "%P%\Gfx11\rhi\RhiReflect.cpp" "%P%\Gfx11\fx\Sm5Compiler.cpp" "%P%\Gfx11\fx\ShaderKey.cpp" "%P%\Gfx11\fx\ShaderLater.cpp" "%P%\Gfx11\fx\ShaderPack.cpp" "%P%\Gfx11\fx\Ps1Translate.cpp" "%P%\Gfx11\fx\Sm5Link.cpp" "%P%\Gfx11\fx\Sm51Text.cpp" "%P%\Gfx11\fx\Sm6Compiler.cpp" "%P%\Gfx11\fx\Sm6Twin.cpp" "%P%\Gfx\Effect\FxBuild.cpp" "%P%\Gfx\Effect\FxParser.cpp" "%P%\Gfx\Effect\FxStates.cpp" "%P%\Gfx\Effect\D3DAsm.cpp" "%OUT%\d3dx\*.obj" d3dcompiler.lib dxguid.lib user32.lib gdi32.lib windowscodecs.lib ole32.lib || exit /b 1
