#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <windows.h>

namespace lotus::pe {

/// A parsed PE image held in memory as raw (on-disk) bytes.
///
/// This is the read model behind manual mapping: it validates the headers and
/// exposes everything the mapper needs — section table, data directories,
/// preferred base, entry point — plus an export lookup used to find a DLL's
/// ReflectiveLoader. It owns a copy of the bytes so callers needn't keep theirs.
class PeImage {
public:
    /// Parse raw DLL/EXE bytes. Returns std::nullopt and fills `error` if the
    /// buffer is not a well-formed PE.
    [[nodiscard]] static std::optional<PeImage> parse(std::span<const std::uint8_t> bytes,
                                                      std::string& error);

    [[nodiscard]] bool is64Bit() const noexcept { return is64_; }
    [[nodiscard]] bool isDll() const noexcept { return isDll_; }
    [[nodiscard]] std::uint32_t sizeOfImage() const noexcept { return sizeOfImage_; }
    [[nodiscard]] std::uint32_t sizeOfHeaders() const noexcept { return sizeOfHeaders_; }
    [[nodiscard]] std::uintptr_t preferredBase() const noexcept { return preferredBase_; }
    [[nodiscard]] std::uint32_t entryPointRva() const noexcept { return entryPointRva_; }

    [[nodiscard]] std::span<const IMAGE_SECTION_HEADER> sections() const noexcept {
        return {sections_.data(), sections_.size()};
    }

    /// One of the IMAGE_DIRECTORY_ENTRY_* directories (returns a zeroed entry
    /// for out-of-range indices).
    [[nodiscard]] const IMAGE_DATA_DIRECTORY& directory(int entry) const noexcept;

    [[nodiscard]] const std::uint8_t* data() const noexcept { return bytes_.data(); }
    [[nodiscard]] std::size_t rawSize() const noexcept { return bytes_.size(); }

    /// Translate an RVA to an offset within the raw bytes. std::nullopt if the
    /// RVA falls outside every section and the header region.
    [[nodiscard]] std::optional<std::uint32_t> rvaToOffset(std::uint32_t rva) const;

    /// Find an exported function's RVA by name. Used to locate ReflectiveLoader.
    [[nodiscard]] std::optional<std::uint32_t> exportRva(std::string_view name) const;

    /// One imported symbol, flattened to (module, function) for easy display.
    /// Ordinal-only imports appear as function "#<ordinal>".
    struct ImportEntry {
        std::string module;
        std::string function;
    };

    /// The import table, flattened. Empty if the image imports nothing.
    [[nodiscard]] std::vector<ImportEntry> imports() const;

    /// Exported symbol names (named exports only).
    [[nodiscard]] std::vector<std::string> exports() const;

private:
    PeImage() = default;

    std::vector<std::uint8_t> bytes_;
    std::vector<IMAGE_SECTION_HEADER> sections_;
    IMAGE_DATA_DIRECTORY directories_[IMAGE_NUMBEROF_DIRECTORY_ENTRIES]{};

    bool is64_ = false;
    bool isDll_ = false;
    std::uint32_t sizeOfImage_ = 0;
    std::uint32_t sizeOfHeaders_ = 0;
    std::uintptr_t preferredBase_ = 0;
    std::uint32_t entryPointRva_ = 0;
};

} // namespace lotus::pe
