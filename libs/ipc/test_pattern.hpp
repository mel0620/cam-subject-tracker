#pragma once
#include <stop_token>
#include <string>

namespace cst {
// Runs on the caller's worker thread until stopped. Frame deadlines are absolute.
void publishTestPattern(std::stop_token stop, const std::wstring& channel);
}
