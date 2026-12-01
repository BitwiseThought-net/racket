@echo off
REM Packages a standalone Windows build. Usage: set UE_ROOT=C:\Program Files\Epic Games\UE_5.5 ^& Scripts\build_package_windows.bat
if "%UE_ROOT%"=="" (echo Set UE_ROOT to your Unreal Engine install folder & exit /b 1)
set PROJ=%~dp0..\DiaphragmPachinko.uproject
call "%UE_ROOT%\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%PROJ%" -platform=Win64 -clientconfig=Development -build -cook -stage -pak -archive -archivedirectory="%~dp0..\Packaged"
echo Done. Run: Packaged\Windows\DiaphragmPachinko.exe
