@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "photo=Lily-%RANDOM%-%RANDOM%.png"
echo Hanagasumi / Lily - 3840 x 2160 - 128 paths per pixel
echo The first frame takes time to build. Leave this window open until it finishes.
"RunealPhoto.exe" --backend vulkan --sky physical --size 3840x2160 --samples 128 --bounces 7 ^
  --sky-height 3072 --sky-steps 256 --time 3.25 --seed 701 ^
  --light morning ^
  --sun 0.77 0.38 -0.47 --clouds 0.125 --cirrus 0.22 --cloud-offset -8 6 --contrast 1.08 --exposure 1.15 --saturation 1.01 ^
  --wind 1.83 -0.72 --waves 0.181 --fog 0.00122 --mist 0.0019 --mist-height 1.36 --shafts 0.11 --volume-steps 3 ^
  --eye -0.764 0.393 4.311 --look -1.02 0.061 4.748 --fov 22.9 --focus-at -1.015 0.072 4.733 --f-stop 9 --blades 9 ^
  --definition 0.57 --shadow-lift 0.34 --balance 1.02 0.998 0.962 --output "%photo%"
if errorlevel 1 (
    echo Photo failed. Check your GPU driver and available memory.
    pause
    popd
    exit /b 1
)
echo Saved %photo% in the Studio folder.
popd
pause

