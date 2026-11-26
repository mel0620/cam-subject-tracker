#include "test_pattern.hpp"
#include <windows.h>
#include <iostream>

namespace {
std::stop_source shutdown;
BOOL WINAPI stop(DWORD event) {
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) return FALSE;
    shutdown.request_stop();
    return TRUE;
}
}
int wmain(int argc, wchar_t** argv) {
    try {
        if (argc > 2) { std::cerr << "Usage: test_frame_producer [channel]\n"; return 2; }
        SetConsoleCtrlHandler(stop, TRUE);
        cst::publishTestPattern(shutdown.get_token(), argc == 2 ? argv[1] : L"Program");
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
