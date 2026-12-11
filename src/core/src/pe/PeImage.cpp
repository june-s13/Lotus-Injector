#include "lotus/core/pe/PeImage.hpp"

#include "lotus/core/StringUtils.hpp"

#include <cstring>

namespace lotus::pe {
namespace {

/// Bounds-checked pointer into a byte buffer.
template <typename T>
const T* at(std::span<const std::uint8_t> bytes, std::size_t offset) {
    if (offset + sizeof(T) > bytes.size()) {
        return nullptr;
    }
    return reinterpret_cast<const T*>(bytes.data() + offset);
}

} // namespace

std::optional<PeImage> PeImage::parse(std::span<const std::uint8_t> bytes, std::string& error) {
    const auto* dos = at<IMAGE_DOS_HEADER>(bytes, 0);
    if (!dos || dos->e_magic != IMAGE_DOS_SIGNATURE) {
        error = "Not a PE file: missing 'MZ' signature";
        return std::nullopt;
    }

    const auto ntOffset = static_cast<std::size_t>(dos->e_lfanew);
    const auto* signature = at<DWORD>(bytes, ntOffset);
    if (!signature || *signature != IMAGE_NT_SIGNATURE) {
        error = "Not a PE file: missing 'PE\\0\\0' signature";
        return std::nullopt;
    }

    const std::size_t fileHeaderOffset = ntOffset + sizeof(DWORD);
    const auto* fileHeader = at<IMAGE_FILE_HEADER>(bytes, fileHeaderOffset);
    if (!fileHeader) {
        error = "Truncated PE: file header out of range";
        return std::nullopt;
    }

    const std::size_t optOffset = fileHeaderOffset + sizeof(IMAGE_FILE_HEADER);
    const auto* magic = at<WORD>(bytes, optOffset);
    if (!magic) {
        error = "Truncated PE: optional header out of range";
        return std::nullopt;
    }

    PeImage image;
    image.isDll_ = (fileHeader->Characteristics & IMAGE_FILE_DLL) != 0;

    if (*magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        const auto* opt = at<IMAGE_OPTIONAL_HEADER64>(bytes, optOffset);
        if (!opt) {
            error = "Truncated PE: 64-bit optional header out of range";
            return std::nullopt;
        }
        image.is64_ = true;
        image.sizeOfImage_ = opt->SizeOfImage;
        image.sizeOfHeaders_ = opt->SizeOfHeaders;
        image.preferredBase_ = static_cast<std::uintptr_t>(opt->ImageBase);
        image.entryPointRva_ = opt->AddressOfEntryPoint;
        std::memcpy(image.directories_, opt->DataDirectory, sizeof(image.directories_));
    } else if (*magic == IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        const auto* opt = at<IMAGE_OPTIONAL_HEADER32>(bytes, optOffset);
        if (!opt) {
            error = "Truncated PE: 32-bit optional header out of range";
            return std::nullopt;
        }
        image.is64_ = false;
        image.sizeOfImage_ = opt->SizeOfImage;
        image.sizeOfHeaders_ = opt->SizeOfHeaders;
        image.preferredBase_ = static_cast<std::uintptr_t>(opt->ImageBase);
        image.entryPointRva_ = opt->AddressOfEntryPoint;
        std::memcpy(image.directories_, opt->DataDirectory, sizeof(image.directories_));
    } else {
        error = "Unsupported optional header magic (not PE32 or PE32+)";
        return std::nullopt;
    }

    // Section table follows the optional header.
    const std::size_t sectionOffset = optOffset + fileHeader->SizeOfOptionalHeader;
    const auto* first = at<IMAGE_SECTION_HEADER>(bytes, sectionOffset);
    if (!first && fileHeader->NumberOfSections > 0) {
        error = "Truncated PE: section table out of range";
        return std::nullopt;
    }
    for (WORD i = 0; i < fileHeader->NumberOfSections; ++i) {
        const auto* section =
            at<IMAGE_SECTION_HEADER>(bytes, sectionOffset + i * sizeof(IMAGE_SECTION_HEADER));
        if (!section) {
            error = "Truncated PE: section header " + std::to_string(i) + " out of range";
            return std::nullopt;
        }
        image.sections_.push_back(*section);
    }

    if (image.sizeOfImage_ == 0) {
        error = "Invalid PE: SizeOfImage is zero";
        return std::nullopt;
    }

    image.bytes_.assign(bytes.begin(), bytes.end());
    return image;
}

const IMAGE_DATA_DIRECTORY& PeImage::directory(int entry) const noexcept {
    static const IMAGE_DATA_DIRECTORY empty{};
    if (entry < 0 || entry >= IMAGE_NUMBEROF_DIRECTORY_ENTRIES) {
        return empty;
    }
    return directories_[entry];
}

std::optional<std::uint32_t> PeImage::rvaToOffset(std::uint32_t rva) const {
    // Anything inside the headers maps 1:1.
    if (rva < sizeOfHeaders_) {
        return rva;
    }
    for (const auto& section : sections_) {
        const std::uint32_t start = section.VirtualAddress;
        const std::uint32_t virtualSize =
            section.Misc.VirtualSize ? section.Misc.VirtualSize : section.SizeOfRawData;
        if (rva >= start && rva < start + virtualSize) {
            const std::uint32_t delta = rva - start;
            if (delta >= section.SizeOfRawData) {
                return std::nullopt; // In uninitialised (.bss-style) space.
            }
            return section.PointerToRawData + delta;
        }
    }
    return std::nullopt;
}

std::optional<std::uint32_t> PeImage::exportRva(std::string_view name) const {
    const auto& dir = directory(IMAGE_DIRECTORY_ENTRY_EXPORT);
    if (dir.VirtualAddress == 0 || dir.Size == 0) {
        return std::nullopt;
    }
    const auto exportOffset = rvaToOffset(dir.VirtualAddress);
    if (!exportOffset) {
        return std::nullopt;
    }
    const auto* exports = at<IMAGE_EXPORT_DIRECTORY>({bytes_.data(), bytes_.size()}, *exportOffset);
    if (!exports) {
        return std::nullopt;
    }

    const auto namesOffset = rvaToOffset(exports->AddressOfNames);
    const auto ordinalsOffset = rvaToOffset(exports->AddressOfNameOrdinals);
    const auto functionsOffset = rvaToOffset(exports->AddressOfFunctions);
    if (!namesOffset || !ordinalsOffset || !functionsOffset) {
        return std::nullopt;
    }

    const auto* nameRvas = reinterpret_cast<const std::uint32_t*>(bytes_.data() + *namesOffset);
    const auto* ordinals = reinterpret_cast<const std::uint16_t*>(bytes_.data() + *ordinalsOffset);
    const auto* functions =
        reinterpret_cast<const std::uint32_t*>(bytes_.data() + *functionsOffset);

    for (std::uint32_t i = 0; i < exports->NumberOfNames; ++i) {
        const auto nameStrOffset = rvaToOffset(nameRvas[i]);
        if (!nameStrOffset) {
            continue;
        }
        const char* exportName = reinterpret_cast<const char*>(bytes_.data() + *nameStrOffset);
        if (str::iequals(exportName, name)) {
            const std::uint16_t ordinal = ordinals[i];
            return functions[ordinal];
        }
    }
    return std::nullopt;
}

namespace {

/// Read a NUL-terminated ASCII string living at a file offset, bounded by the
/// buffer end.
std::string readCString(const std::vector<std::uint8_t>& bytes, std::uint32_t offset) {
    std::string out;
    for (std::size_t i = offset; i < bytes.size() && bytes[i] != 0; ++i) {
        out.push_back(static_cast<char>(bytes[i]));
    }
    return out;
}

} // namespace

std::vector<PeImage::ImportEntry> PeImage::imports() const {
    std::vector<ImportEntry> result;

    const auto& dir = directory(IMAGE_DIRECTORY_ENTRY_IMPORT);
    if (dir.VirtualAddress == 0 || dir.Size == 0) {
        return result;
    }
    auto descOffset = rvaToOffset(dir.VirtualAddress);
    if (!descOffset) {
        return result;
    }

    const std::span<const std::uint8_t> span{bytes_.data(), bytes_.size()};
    const std::uint64_t ordinalFlag =
        is64_ ? IMAGE_ORDINAL_FLAG64 : static_cast<std::uint64_t>(IMAGE_ORDINAL_FLAG32);
    const std::uint32_t thunkSize = is64_ ? 8u : 4u;

    for (std::uint32_t index = 0;; ++index) {
        const auto* desc = at<IMAGE_IMPORT_DESCRIPTOR>(
            span, *descOffset + index * sizeof(IMAGE_IMPORT_DESCRIPTOR));
        if (!desc || desc->Name == 0) {
            break;
        }
        const auto moduleOffset = rvaToOffset(desc->Name);
        if (!moduleOffset) {
            continue;
        }
        const std::string moduleName = readCString(bytes_, *moduleOffset);

        // Prefer the import-name table (OriginalFirstThunk); fall back to the IAT.
        const std::uint32_t thunkRva =
            desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk;
        auto thunkOffset = rvaToOffset(thunkRva);
        if (!thunkOffset) {
            continue;
        }

        for (std::uint32_t t = 0;; ++t) {
            std::uint64_t thunk = 0;
            if (*thunkOffset + t * thunkSize + thunkSize > bytes_.size()) {
                break;
            }
            std::memcpy(&thunk, bytes_.data() + *thunkOffset + t * thunkSize, thunkSize);
            if (thunk == 0) {
                break;
            }
            if (thunk & ordinalFlag) {
                result.push_back({moduleName, "#" + std::to_string(thunk & 0xFFFF)});
            } else {
                const auto nameOffset = rvaToOffset(static_cast<std::uint32_t>(thunk));
                if (nameOffset) {
                    // IMAGE_IMPORT_BY_NAME: WORD Hint; then the name string.
                    result.push_back({moduleName, readCString(bytes_, *nameOffset + 2)});
                }
            }
        }
    }
    return result;
}

std::vector<std::string> PeImage::exports() const {
    std::vector<std::string> result;

    const auto& dir = directory(IMAGE_DIRECTORY_ENTRY_EXPORT);
    if (dir.VirtualAddress == 0 || dir.Size == 0) {
        return result;
    }
    const auto exportOffset = rvaToOffset(dir.VirtualAddress);
    if (!exportOffset) {
        return result;
    }
    const std::span<const std::uint8_t> span{bytes_.data(), bytes_.size()};
    const auto* exports = at<IMAGE_EXPORT_DIRECTORY>(span, *exportOffset);
    if (!exports) {
        return result;
    }
    const auto namesOffset = rvaToOffset(exports->AddressOfNames);
    if (!namesOffset) {
        return result;
    }
    const auto* nameRvas = reinterpret_cast<const std::uint32_t*>(bytes_.data() + *namesOffset);
    for (std::uint32_t i = 0; i < exports->NumberOfNames; ++i) {
        const auto nameOffset = rvaToOffset(nameRvas[i]);
        if (nameOffset) {
            result.push_back(readCString(bytes_, *nameOffset));
        }
    }
    return result;
}

} // namespace lotus::pe
