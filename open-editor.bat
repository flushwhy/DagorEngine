@echo off
rem Launch daEditor3x on an editor workspace.
rem Usage: open-editor.bat [path\to\application.blk]
rem Default: templates\minimal_workspace\application.blk
setlocal
set "WS=%~dp0templates\minimal_workspace\application.blk"
if not "%~1"=="" set "WS=%~1"
set "ARGS=\"%WS%\""
if not "%~2"=="" set "ARGS=%ARGS% \"%~2\""
set "ARCH=%PROCESSOR_ARCHITEW6432%"
if not defined ARCH set "ARCH=%PROCESSOR_ARCHITECTURE%"
if /i "%ARCH%"=="ARM64" (set "ARCH_NAME=arm64") else (set "ARCH_NAME=x86_64")
set "EXE=%~dp0tools\dagor_cdk\windows-%ARCH_NAME%\daEditor3x-dev.exe"
if not exist "%EXE%" (
  echo daEditor3x not found: %EXE%
  echo Build it with the Jam reference build:
  echo   cd prog\tools ^&^& jam -s Root=../.. -f sceneTools/daEditorX/jamfile-editor
  exit /b 1
)
start "" "%EXE%" %ARGS%
endlocal
