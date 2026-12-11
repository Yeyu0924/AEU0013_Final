@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion

if not exist "third_party\raylib\include\raylib.h" (
    echo [ERROR] 找不到 third_party\raylib\include\raylib.h
    exit /b 1
)
if not exist "third_party\raylib\lib\libraylibdll.a" (
    echo [ERROR] 找不到 third_party\raylib\lib\libraylibdll.a
    exit /b 1
)
if not exist "third_party\raylib\lib\raylib.dll" (
    echo [ERROR] 找不到 third_party\raylib\lib\raylib.dll
    exit /b 1
)

set "SRCS="
for /R src %%f in (*.cpp) do (
    set "SRCS=!SRCS! "%%f""
)

echo [BUILD] 正在編譯 ProtocolZero.exe (C++17 + raylib)...
g++ -std=c++17 -O2 -Wall -Wextra -DUSE_LIBTYPE_SHARED -Iinclude -Ithird_party/raylib/include !SRCS! -o ProtocolZero.exe third_party/raylib/lib/libraylibdll.a -lopengl32 -lgdi32 -lwinmm -static-libgcc -static-libstdc++

if %errorlevel% neq 0 (
    echo [FAIL] 編譯失敗，請複製上方 g++ 錯誤訊息。
    exit /b 1
)

copy /Y "third_party\raylib\lib\raylib.dll" "raylib.dll" >nul
echo [OK] 編譯完成:ProtocolZero.exe (已同步複製 raylib.dll)
endlocal