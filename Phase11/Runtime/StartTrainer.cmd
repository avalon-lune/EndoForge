@echo off
setlocal
rem Windows PowerShell restores its own standard modules when this is empty.
rem A caller using PowerShell 7 may otherwise pass an incompatible module path.
set "PSModulePath="
if not "%~1"=="" goto RunOnce
:SelectSolver
cls
echo ENDO / FORGE - PHASE 11
echo.
echo F - FEM  (SOFA corotational tetrahedral finite elements)
echo X - XPBD (native tetrahedral constraint projection)
echo H - HYBRID (XPBD prediction + FEM tissue correction with contact handling)
echo Q - Exit
echo.
choice /c FXHQ /n /m "Select solver [F/X/H/Q]: "
if errorlevel 4 exit /b 0
if errorlevel 3 (
  set "SolverMode=HYBRID"
) else if errorlevel 2 (
  set "SolverMode=XPBD"
) else (
  set "SolverMode=FEM"
)
echo.
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0StartTrainer.ps1" -SolverMode %SolverMode%
set "TrainerExitCode=%ERRORLEVEL%"
echo.
if not "%TrainerExitCode%"=="0" echo Session failed. Read the message above and the Logs folder.
echo Session ended. Select FEM, XPBD, or HYBRID to restart with the same scene and controls.
pause
goto SelectSolver
:RunOnce
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0StartTrainer.ps1" %*
set "TrainerExitCode=%ERRORLEVEL%"
if not "%TrainerExitCode%"=="0" (
  echo.
  echo Startup or session failed. Read the message above and the Logs folder.
)
exit /b %TrainerExitCode%
