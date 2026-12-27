@echo off
setlocal
rem Run from the repository root in an x64 Native Tools Command Prompt (v143).
rem Reuse the game project module graph, including StageConfig -> JsonValue -> JsonIO.
for %%T in (MovementTests BaseMotionTests) do (
    msbuild ProjectName\project\BaseColliderTests.vcxproj /nologo /v:minimal /p:Configuration=Debug /p:Platform=x64 /p:TestSuite=%%T
    if errorlevel 1 exit /b 1
    .verification\%%T.exe
    if errorlevel 1 exit /b 1
)
exit /b 0
