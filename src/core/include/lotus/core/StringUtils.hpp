#pragma once

#include <string>
#include <string_view>

namespace lotus::str {

/// Convert a UTF-16 (Windows wide) string to UTF-8.
std::string narrow(std::wstring_view wide);

/// Convert a UTF-8 string to UTF-16 (Windows wide).
std::wstring widen(std::string_view narrow);

/// Case-insensitive equality for ASCII/Win32 identifiers (process names, etc.).
bool iequals(std::string_view a, std::string_view b);

/// Case-insensitive substring test (used for "contains" process matching).
bool icontains(std::string_view haystack, std::string_view needle);

/// Format a GetLastError()-style code as "<message> (0x........)".
std::string formatSystemError(unsigned long code);

} // namespace lotus::str
