# Virtual camera contract

The test-pattern worker owns the output independently of the QML render loop. The desktop app and standalone producer use the same publisher. The desktop worker ends when its process exits. The registered COM filter lives inside the consumer process and owns its own standby generator. It can run with the entire producer application closed.

**Device identity.** Cam Subject Tracker Camera, CLSID `{61C3D992-B10C-4BC2-A019-3C74CE38B78A}`, x64 DirectShow Video Input Device Category. The MSI owns the machine registration as Windows Installer registry components. Independent development registration through the DLL's COM exports also supports the DirectShow filter mapper. Use one registration method for a given installation.

**Output.** One capture pin reports `PIN_CATEGORY_CAPTURE` through `IKsPropertySet` and its sole mode through `IAMStreamConfig`. The pin advertises bottom-up, tightly packed RGB32 VIDEOINFOHEADER, stride 7,680 bytes and payload 8,294,400 bytes. Sample times use the 10 MHz DirectShow timebase and rational frame boundaries. A slow consumer skips elapsed frame intervals.

**IPC v1.** Handles are local-session objects prefixed by the Windows logon SID and channel name. A protected DACL grants that logon access. A producer-only named handle reserves the channel. A three-slot page-file mapping begins with an aligned 64-bit latest sequence (zero signals standby). Sequence modulo three selects a slot. Each slot records magic, protocol version, dimensions, stride, bit count, payload length, PID, epoch, sequence, system uptime in milliseconds and pixels.

The writer acquires a slot mutex without waiting, invalidates the slot, fills the data and publishes the sequence with an interlocked exchange. The reader uses a read-only mapping, an acquire load and a bounded 2 ms mutex wait. It checks the slot tag, layout, sequence and timestamp before copying the frame. Invalid metadata, an undersized mapping, an unavailable mutex or frames older than one second select standby. Missing producers are polled at most five times per second. Closing the producer clears the latest sequence. A crash frees its lease and the timestamp expires. A new producer can reuse a mapping still held by OBS with a fresh epoch.

**Milestone boundary.** The source of live pixels at this gate is a generated pattern. Device selection, Media Foundation capture, physical-device recovery and subject tracking are subsequent gated milestones.
