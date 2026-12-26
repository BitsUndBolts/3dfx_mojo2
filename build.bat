@echo off
rem Build MOJO2.EXE (DOS, one file) with Open Watcom 2 on Windows.
rem The DOS extender (DOS/32A, part of Open Watcom) is linked into the EXE.
rem Same steps as build.sh. Needs the WATCOM variable (e.g. C:\WATCOM).
rem Output: build\MOJO2.EXE, copied to dist\MOJO2.EXE
setlocal
if "%WATCOM%"=="" (
  echo Set WATCOM to your OpenWatcom 2 folder, e.g. set WATCOM=C:\WATCOM
  exit /b 1
)
set "PATH=%WATCOM%\binnt64;%WATCOM%\binnt;%WATCOM%\binw;%PATH%"
set "INCLUDE=%WATCOM%\h"
set "ROOT=%~dp0"
set "ROOT=%ROOT:~0,-1%"
set "OUT=%ROOT%\build"
if not exist "%OUT%" mkdir "%OUT%"
if not exist "%ROOT%\dist" mkdir "%ROOT%\dist"
pushd "%OUT%"
set CF=-bt=dos -5r -fp5 -mf -zq -ox -s -w3 -ei -zp4 -D__DOS32__ -D__DOS__ -DINIT_DOS -i="%ROOT%\inc" -i="%ROOT%\sst1" -i="%WATCOM%\h"

rem 3dfx SST-1 init code + fxpci
for %%f in (sst1init info print parse gamma util sli video dac fxpci fxdpmi2 sst1_pci fxmsr fxinfo) do (
  echo   %%f.c
  wcc386 %CF% -fo=%%f.obj "%ROOT%\sst1\%%f.c" || goto fail
)
rem MOJO2
for %%f in (console hw wiring tests measure health mojo2) do (
  echo   %%f.c
  wcc386 %CF% -w4 -fo=%%f.obj "%ROOT%\src\%%f.c" || goto fail
)

(
  echo system dos32a
  echo name MOJO2.EXE
  echo option stack=128k
  echo option quiet
  for %%o in (*.obj) do echo file %%o
) > mojo2.lnk
wlink @mojo2.lnk || goto fail
copy /y MOJO2.EXE "%ROOT%\dist\MOJO2.EXE" >nul || goto fail
popd
echo.
echo Built: %ROOT%\dist\MOJO2.EXE
dir "%ROOT%\dist\MOJO2.EXE" | find "MOJO2.EXE"
exit /b 0

:fail
popd
echo.
echo BUILD FAILED - see the messages above.
exit /b 1
