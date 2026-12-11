#include "lotus/core/pe/PeImage.hpp"

#include <cstring>
#include <gtest/gtest.h>
#include <vector>

#include <windows.h>

using namespace lotus;

namespace {

// Hand-build a minimal but well-formed 64-bit PE: DOS header, NT headers, and a
// single .text section. Enough to exercise the parser without shipping a binary.
std::vector<std::uint8_t> minimalPe64() {
    std::vector<std::uint8_t> buf(0x400, 0);

    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(buf.data());
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x40;

    *reinterpret_cast<DWORD*>(buf.data() + 0x40) = IMAGE_NT_SIGNATURE;

    auto* fh = reinterpret_cast<IMAGE_FILE_HEADER*>(buf.data() + 0x44);
    fh->Machine = IMAGE_FILE_MACHINE_AMD64;
    fh->NumberOfSections = 1;
    fh->SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    fh->Characteristics = IMAGE_FILE_DLL | IMAGE_FILE_EXECUTABLE_IMAGE;

    auto* oh =
        reinterpret_cast<IMAGE_OPTIONAL_HEADER64*>(buf.data() + 0x44 + sizeof(IMAGE_FILE_HEADER));
    oh->Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    oh->ImageBase = 0x180000000ULL;
    oh->SectionAlignment = 0x1000;
    oh->FileAlignment = 0x200;
    oh->SizeOfImage = 0x2000;
    oh->SizeOfHeaders = 0x200;
    oh->AddressOfEntryPoint = 0x1000;

    auto* sec = reinterpret_cast<IMAGE_SECTION_HEADER*>(
        buf.data() + 0x44 + sizeof(IMAGE_FILE_HEADER) + sizeof(IMAGE_OPTIONAL_HEADER64));
    std::memcpy(sec->Name, ".text", 5);
    sec->VirtualAddress = 0x1000;
    sec->Misc.VirtualSize = 0x100;
    sec->SizeOfRawData = 0x200;
    sec->PointerToRawData = 0x200;

    return buf;
}

} // namespace

TEST(PeImage, RejectsNonPe) {
    std::vector<std::uint8_t> garbage(128, 0x41);
    std::string error;
    EXPECT_FALSE(pe::PeImage::parse(garbage, error).has_value());
    EXPECT_FALSE(error.empty());
}

TEST(PeImage, ParsesMinimal64BitImage) {
    const auto bytes = minimalPe64();
    std::string error;
    auto image = pe::PeImage::parse(bytes, error);
    ASSERT_TRUE(image.has_value()) << error;

    EXPECT_TRUE(image->is64Bit());
    EXPECT_TRUE(image->isDll());
    EXPECT_EQ(image->sizeOfImage(), 0x2000u);
    EXPECT_EQ(image->sizeOfHeaders(), 0x200u);
    EXPECT_EQ(image->preferredBase(), 0x180000000ULL);
    EXPECT_EQ(image->entryPointRva(), 0x1000u);
    EXPECT_EQ(image->sections().size(), 1u);
}

TEST(PeImage, RvaToOffsetMapsHeaderAndSection) {
    const auto bytes = minimalPe64();
    std::string error;
    auto image = pe::PeImage::parse(bytes, error);
    ASSERT_TRUE(image.has_value());

    // Header region maps 1:1.
    EXPECT_EQ(image->rvaToOffset(0x80).value_or(0xFFFFFFFF), 0x80u);
    // Start of section .text at RVA 0x1000 -> file offset 0x200.
    EXPECT_EQ(image->rvaToOffset(0x1000).value_or(0xFFFFFFFF), 0x200u);
    EXPECT_EQ(image->rvaToOffset(0x10FF).value_or(0xFFFFFFFF), 0x2FFu);
    // Past the section's virtual size -> unmapped.
    EXPECT_FALSE(image->rvaToOffset(0x1100).has_value());
}

TEST(PeImage, ExportLookupMissesWhenNoExports) {
    const auto bytes = minimalPe64();
    std::string error;
    auto image = pe::PeImage::parse(bytes, error);
    ASSERT_TRUE(image.has_value());
    EXPECT_FALSE(image->exportRva("ReflectiveLoader").has_value());
}

TEST(PeImage, ImportsAndExportsEmptyWhenAbsent) {
    const auto bytes = minimalPe64();
    std::string error;
    auto image = pe::PeImage::parse(bytes, error);
    ASSERT_TRUE(image.has_value());
    // The minimal image declares no import/export directories.
    EXPECT_TRUE(image->imports().empty());
    EXPECT_TRUE(image->exports().empty());
}
