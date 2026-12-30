@echo off
setlocal
echo 正在把 lv_conf.h 安装到 Arduino libraries 目录...
set DST=%USERPROFILE%\Documents\Arduino\libraries\lv_conf.h
if not exist "%USERPROFILE%\Documents\Arduino\libraries" (
  echo [错误] 找不到 %USERPROFILE%\Documents\Arduino\libraries
  pause
  exit /b 1
)
copy /Y "%~dp0lv_conf.h" "%DST%" >nul
if errorlevel 1 (
  echo [失败] 复制失败，请关闭占用程序后重试
) else (
  echo [完成] 已写入 %DST%
  echo   ^(若你的 Arduino 库目录不在默认位置，请手动复制 lv_conf.h 到 Arduino\libraries\ 下^)
)
pause