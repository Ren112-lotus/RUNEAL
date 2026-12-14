@echo off
setlocal
pushd "%~dp0" || exit /b 1
echo Hanagasumi / Five Lights - Ultra - TAA
echo F11 fullscreen, F3 performance, Esc quit
"Hanagasumi.exe" --game --quality ultra --taa %*
set "result=%errorlevel%"
if not "%result%"=="0" pause
popd
exit /b %result%
