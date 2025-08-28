@echo off
REM 支持的着色器扩展
set EXTENSIONS=*.vert *.frag *.geom *.comp *.tesc *.tese *.mesh *.task *.rgen *.rint *.rahit *.rchit *.rmiss *.rcall

REM 遍历并编译
for %%F in (%EXTENSIONS%) do (
  echo 编译 %%F...
  "%VULKAN_SDK%\Bin\glslangValidator.exe" --target-env vulkan1.3 -V "%%F" -o "%%F.spv"
  if errorlevel 1 (
    echo ❌ 编译失败: %%F
  ) else (
    echo ✅ 编译成功: %%F.spv
  )
)

echo 全部着色器已编译完毕！
pause