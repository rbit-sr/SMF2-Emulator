// Console output for the command-line tools: std::format, one line at a time.
#pragma once

#include <format>
#include <iostream>
#include <utility>

namespace smf2 {

// Writes a formatted line to stdout and flushes it (progress shows at once,
// even when the output goes to a pipe).
template <class... Args>
void println(std::format_string<Args...> fmt, Args&&... args)
{
    std::cout << std::format(fmt, std::forward<Args>(args)...) << std::endl;
}

// The same on stderr.
template <class... Args>
void eprintln(std::format_string<Args...> fmt, Args&&... args)
{
    std::cerr << std::format(fmt, std::forward<Args>(args)...) << std::endl;
}

} // namespace smf2
