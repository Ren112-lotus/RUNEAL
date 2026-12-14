@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "log=Ultra-%RANDOM%-%RANDOM%.txt"
echo Measuring Five Lights in Ultra, offscreen with TAA.
echo Defaults are 1920 x 1080, 24 warmup frames and a ten-second path.
echo This window will show the results when complete.
"Hanagasumi.exe" --game --quality ultra --taa --size 1920x1080 --benchmark 600 --fps 60 --warmup 24 %* >"%log%" 2>&1
set "result=%errorlevel%"
type "%log%"
echo Saved %log%
popd
pause
exit /b %result%
