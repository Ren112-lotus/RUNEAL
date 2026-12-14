@echo off
pushd "%~dp0.." || exit /b 1
"Hanagasumi.exe" --taa --view 1 --quality high --light morning %*
if errorlevel 1 pause
popd
