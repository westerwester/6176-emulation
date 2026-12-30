@echo off
rem V76 Vintage Channel Strip - local Windows build
rem Requirements: Visual Studio 2022 or newer (workload "Desktop development with C++"), CMake 3.22+, Git.
rem JUCE 8.0.9 is downloaded automatically on the first configure.

rem uses the newest Visual Studio installed
cmake -B build -A x64
if errorlevel 1 goto :error
cmake --build build --config Release --parallel
if errorlevel 1 goto :error

echo.
echo Running the DSP measurement suite...
if not exist measurements mkdir measurements
build\Release\V76DspTests.exe measurements

echo.
echo Done. Plug-in:
echo   build\V76ChannelStrip_artefacts\Release\VST3\V76 Vintage Channel Strip.vst3
echo Copy that folder into  C:\Program Files\Common Files\VST3\
echo then in FL Studio: Options ^> Manage plugins ^> Find installed plugins.
goto :eof

:error
echo Build failed.
exit /b 1
