@echo off
setlocal
pushd "%~dp0" || exit /b 1
set "photo=Sunset-%RANDOM%-%RANDOM%.png"
echo Hanagasumi / Sunset - 3840 x 2160 - 128 paths per pixel
echo The first frame takes time to build. Leave this window open until it finishes.
"RunealPhoto.exe" --backend vulkan --sky physical --size 3840x2160 --samples 128 --bounces 7 ^
  --sky-height 3072 --sky-steps 256 --time 3.25 --seed 701 ^
  --light sunset --sun-radius 0.0091 --cirrus 0.21 --haze 0.97 --contrast 1.037 --exposure 1.24 --saturation 1.01 --bloom 0.141 ^
  --sun 0.017 0.248 -1 --cloud-offset 5.45 -3.16 --clouds 0.149 ^
  --wind 1.86 -0.57 --waves 0.168 --fog 0.00164 --mist 0.00673 --mist-height 1.21 --shafts 0.079 --volume-steps 7 ^
  --definition 0.51 --shadow-lift 0.68 --balance 0.972 1.025 1.043 --output "%photo%"
if errorlevel 1 (
    echo Photo failed. Check your GPU driver and available memory.
    pause
    popd
    exit /b 1
)
echo Saved %photo% in the Studio folder.
popd
pause

