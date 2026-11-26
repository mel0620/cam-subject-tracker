# Cam Subject Tracker

Windows x64 native camera project following [the engineering specification](Cam_Subject_Tracker_Build_Plan.md).

## Build

Install Visual Studio 2019 16.11 or 2022 with the x64 C++ desktop workload, Windows 10/11 SDK and CMake/Ninja tools. Install Git, Python 3.12+ and .NET 8 SDK. From PowerShell run:

```powershell
./scripts/bootstrap.ps1
./build.cmd
```

The first command downloads the pinned SDK and build dependencies. The second configures the Release preset, builds the desktop program and runs CTest. Source and binary architecture must be x64. Run the desktop app with the Qt SDK bin directory on PATH or use the deployed installer.
