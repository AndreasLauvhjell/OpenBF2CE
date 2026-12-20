@echo off
setlocal
rem [TEMP] Native x86 fixture for Bf2BarNode, Bf2CompassNode, Bf2EffectNode,
rem Bf2ColorEffect and their sixteen HUD builder rows. Unused builder/node
rem methods still need /FORCE:UNRESOLVED; every executed dependency must resolve.
call "%~dp0..\Build\vsdevcmd.cmd" x86
set "TASK_ROOT=%~dp0..\.."
if not defined BF2_BUILD_OUT set "BF2_BUILD_OUT=%~dp0..\Build\obj_hud_bar_compass_20260914"
if not exist "%BF2_BUILD_OUT%" mkdir "%BF2_BUILD_OUT%"
if not defined BF2_FIXTURE_OPT set "BF2_FIXTURE_OPT=/Od"
set "TASK_FLAGS=/nologo /c /MD /std:c++14 /permissive /EHsc %BF2_FIXTURE_OPT% /Z7 /Gy /DBF2_PLUGIN_ABI_NATIVE=1 /D_ITERATOR_DEBUG_LEVEL=0 /DDEDICATED=0"
set "TASK_OBJECTS="
for %%S in (Object TypeDescriptor Node NodeState System NamedObjectRegistry Data Quad Effect ColorEffect EffectNode PictureNode TransformNode) do (
  cl %TASK_FLAGS% /FI"%TASK_ROOT%\Code\BF2\Core\BuildConfig.h" "%TASK_ROOT%\Code\BF2\External\BFMeme\%%S.cpp" /Fo"%BF2_BUILD_OUT%\%%S.obj"
  if errorlevel 1 exit /b 1
  call set "TASK_OBJECTS=%%TASK_OBJECTS%% "%BF2_BUILD_OUT%\%%S.obj""
)
for %%S in (Debug StringUtil EventManager) do (
  cl %TASK_FLAGS% /FI"%TASK_ROOT%\Code\BF2\Core\BuildConfig.h" "%TASK_ROOT%\Code\BF2\Core\%%S.cpp" /Fo"%BF2_BUILD_OUT%\%%S.obj"
  if errorlevel 1 exit /b 1
  call set "TASK_OBJECTS=%%TASK_OBJECTS%% "%BF2_BUILD_OUT%\%%S.obj""
)
rem createPictureNode calls widescreen::enabled even for an unattached System.
for %%S in (Bf2PictureNode Bf2BarNode Bf2CompassNode Bf2EffectNode Bf2ColorEffect Bf2TransformNode BfTransformNode HudBlinker HudColors HudWidescreen) do (
  cl %TASK_FLAGS% /FI"%TASK_ROOT%\Code\BF2\Core\BuildConfig.h" "%TASK_ROOT%\Code\BF2\Menu\%%S.cpp" /Fo"%BF2_BUILD_OUT%\%%S.obj"
  if errorlevel 1 exit /b 1
  call set "TASK_OBJECTS=%%TASK_OBJECTS%% "%BF2_BUILD_OUT%\%%S.obj""
)
cl %TASK_FLAGS% /FI"%TASK_ROOT%\Code\BF2\Core\BuildConfig.h" "%TASK_ROOT%\Code\BF2\Game\HudInformationLayer.cpp" /Fo"%BF2_BUILD_OUT%\HudInformationLayer.obj"
if errorlevel 1 exit /b 1
call set "TASK_OBJECTS=%%TASK_OBJECTS%% "%BF2_BUILD_OUT%\HudInformationLayer.obj""
cl %TASK_FLAGS% /FI"%TASK_ROOT%\Code\BF2\Core\BuildConfig.h" "%~dp0hud_bar_compass_runtime.cpp" /Fo"%BF2_BUILD_OUT%\fixture.obj"
if errorlevel 1 exit /b 1
link /nologo /FORCE:UNRESOLVED /OPT:NOREF /INCREMENTAL:NO /DEBUG /SUBSYSTEM:CONSOLE /OUT:"%BF2_BUILD_OUT%\hud_bar_compass.exe" /MAP:"%BF2_BUILD_OUT%\hud_bar_compass.map" %TASK_OBJECTS% "%BF2_BUILD_OUT%\fixture.obj" >"%BF2_BUILD_OUT%\link.log" 2>&1
if errorlevel 1 (
  type "%BF2_BUILD_OUT%\link.log"
  exit /b 1
)
"%BF2_BUILD_OUT%\hud_bar_compass.exe"
if not "%errorlevel%"=="0" exit /b 1
"%BF2_BUILD_OUT%\hud_bar_compass.exe" snap-death >"%BF2_BUILD_OUT%\snap_death.log" 2>&1
if "%errorlevel%"=="0" exit /b 1
findstr /c:"FIXTURE_DEBUG line=1631 Failed setting snap on node: Absent" "%BF2_BUILD_OUT%\snap_death.log" >nul
if errorlevel 1 (
  type "%BF2_BUILD_OUT%\snap_death.log"
  exit /b 1
)
findstr /c:"FIXTURE_SNAP_RETURNED" "%BF2_BUILD_OUT%\snap_death.log" >nul
if not errorlevel 1 exit /b 1
"%BF2_BUILD_OUT%\hud_bar_compass.exe" color-death >"%BF2_BUILD_OUT%\color_death.log" 2>&1
if "%errorlevel%"=="0" exit /b 1
findstr /c:"FIXTURE_DEBUG line=1838 Failed setting color on node: Absent" "%BF2_BUILD_OUT%\color_death.log" >nul
if errorlevel 1 (
  type "%BF2_BUILD_OUT%\color_death.log"
  exit /b 1
)
findstr /c:"FIXTURE_COLOR_RETURNED" "%BF2_BUILD_OUT%\color_death.log" >nul
if not errorlevel 1 exit /b 1
echo HUD bar, compass, effect node, colour effect and their rows passed
exit /b 0
