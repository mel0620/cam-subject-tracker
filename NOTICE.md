# Third-party components

The [MIT License](LICENSE) covers Cam Subject Tracker's original code and documentation. The bundled dependencies below retain their own licenses. Keep the applicable notices and license texts when redistributing them.

Build dependencies are pinned in `scripts/bootstrap.ps1`. The desktop application loads Qt 6.5.3 shared libraries. Qt Core, Gui, Network, OpenGL, Qml and Quick have LGPLv3 options. Retain the applicable Qt and bundled third-party notices when redistributing. Corresponding source for these binaries is available in the [Qt release archive](https://download.qt.io/archive/qt/6.5/6.5.3/submodules/). Users may replace the shared libraries or debug modifications to them.

The DirectShow base classes are from [Microsoft Windows classic samples](https://github.com/microsoft/Windows-classic-samples/blob/434f6002bdf9cf9829406c3ff2b33387982d6168/LICENSE) under the MIT license. GoogleTest 1.15.2 uses BSD-3-Clause and is linked only by test programs. WiX and aqtinstall are build tools. Windows system DLLs are supplied by the operating system.

The installer includes the DirectShow license and Qt module license texts and attribution manifests under `licenses/`. The Qt SDK is dynamically linked. See the manifests for dependencies of Qt's GUI, QML, Quick, Controls, network, SVG and related plugins. The package includes Microsoft Visual C++ x64 redistributable DLLs from the selected Visual Studio installation. Their redistribution is governed by the applicable Visual Studio license and REDIST list. A public release requires the distributor's licensing review and signing decision.

Cam Subject Tracker uses ONNX Runtime 1.20.1 under the MIT license and OpenCV Zoo's NanoDet 2022nov model under Apache-2.0. The CPU runtime, model, and third-party notices are packaged for offline operation. Model revision, weight checksum and license checksum are pinned in `scripts/tracking-dependencies.ps1`. [OpenCV Zoo NanoDet](https://github.com/opencv/opencv_zoo/tree/48b10fa505aeb51fbd127fc60a5c660040e823b7/models/object_detection_nanodet) · [ONNX Runtime](https://github.com/microsoft/onnxruntime/tree/v1.20.1)

Geist Sans 1.4.2 is bundled under the SIL Open Font License 1.1. The installer includes the license text. [Geist font project](https://github.com/vercel/geist-font)
