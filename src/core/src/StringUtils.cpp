#include "lotus/core/StringUtils.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include <windows.h>

namespace lotus::str {

std::string narrow(std::wstring_view wide) {
    if (wide.empty()) {
        return {};
    }
    const int needed = ::WideCharToMultiByte(
        CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(needed), '\0');
    ::WideCharToMultiByte(CP_UTF8,
                          0,
                          wide.data(),
                          static_cast<int>(wide.size()),
                          out.data(),
                          needed,
                          nullptr,
                          nullptr);
    return out;
}

std::wstring widen(std::string_view narrow) {
    if (narrow.empty()) {
        return {};
    }
    const int needed = ::MultiByteToWideChar(
        CP_UTF8, 0, narrow.data(), static_cast<int>(narrow.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    ::MultiByteToWideChar(
        CP_UTF8, 0, narrow.data(), static_cast<int>(narrow.size()), out.data(), needed);
    return out;
}

bool iequals(std::string_view a, std::string_view b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
               return std::tolower(x) == std::tolower(y);
           });
}

bool icontains(std::string_view haystack, std::string_view needle) {
    if (needle.empty()) {
        return true;
    }
    if (needle.size() > haystack.size()) {
        return false;
    }
    const auto it = std::search(
        haystack.begin(),
        haystack.end(),
        needle.begin(),
        needle.end(),
        [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
    return it != haystack.end();
}

std::string formatSystemError(unsigned long code) {
    LPWSTR buffer = nullptr;
    const DWORD len = ::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                           FORMAT_MESSAGE_IGNORE_INSERTS,
                                       nullptr,
                                       code,
                                       MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
                                       reinterpret_cast<LPWSTR>(&buffer),
                                       0,
                                       nullptr);

    std::string message = len ? narrow({buffer, len}) : "unknown error";
    if (buffer) {
        ::LocalFree(buffer);
    }

    // Trim trailing CR/LF that FormatMessage appends.
    while (!message.empty() && (message.back() == '\n' || message.back() == '\r')) {
        message.pop_back();
    }

    char tail[16];
    std::snprintf(tail, sizeof(tail), " (0x%08lX)", code);
    message += tail;
    return message;
}

} // namespace lotus::str
