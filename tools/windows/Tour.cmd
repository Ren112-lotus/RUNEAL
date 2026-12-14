@echo off
pushd "%~dp0.." || exit /b 1
"Hanagasumi.exe" --taa --film --quality high %*
if errorlevel 1 pause
popd
