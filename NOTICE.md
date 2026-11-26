# Third-party components

Build dependencies are pinned in `scripts/bootstrap.ps1`. The desktop application loads Qt 6.5.3 shared libraries. Qt Core, Gui, Network, OpenGL, Qml and Quick have LGPLv3 options. Retain the applicable Qt and bundled third-party notices when redistributing. Corresponding source for these binaries is available in the [Qt release archive](https://download.qt.io/archive/qt/6.5/6.5.3/submodules/). Users may replace the shared libraries or debug modifications to them.

The DirectShow base classes are from [Microsoft Windows classic samples](https://github.com/microsoft/Windows-classic-samples/blob/434f6002bdf9cf9829406c3ff2b33387982d6168/LICENSE) under the MIT license. GoogleTest 1.15.2 uses BSD-3-Clause and is linked only by test programs. WiX and aqtinstall are build tools. Windows system DLLs are supplied by the operating system. No model weights ship in this build.
