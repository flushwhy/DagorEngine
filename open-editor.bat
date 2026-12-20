@echo off
rem Launch daEditor3x on an editor workspace.
rem Usage: open-editor.bat [path\to\application.blk]
rem        (default: Black Powder & Brass workspace)
setlocal
set WS=%~dp0games\black_powder\develop\application.blk
if not "%~1"=="" set WS=%~1
set ARGS="%WS%"
if not "%~2"=="" set ARGS=%ARGS% "%~2"
set EXE=%~dp0tools\dagor_cdk\windows-x86_64\daEditor3x-dev.exe
if not exist "%EXE%" (
  echo daEditor3x not found: %EXE%
  echo Build it with the Jam reference build:
  echo   cd prog\tools ^&^& jam -s Root=../.. -f sceneTools/daEditorX/jamfile-editor
  exit /b 1
)
start "" "%EXE%" %ARGS%
endlocal
