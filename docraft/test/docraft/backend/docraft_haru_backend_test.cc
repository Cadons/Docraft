#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>
#include <string>

#include "docraft/backend/pdf/docraft_haru_backend.h"
#include "docraft/backend/pdf/docraft_haru_page_backend.h"

#include "docraft/docraft_document_metadata.h"
#include "docraft/exception/docraft_exceptions.h"
#include "docraft/backend/docraft_page_format.h"
#include "docraft/utils/docraft_test_temp_file.h"

namespace docraft::test::backend {

class DocraftHaruBackendTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!std::filesystem::exists(std::filesystem::temp_directory_path())) {
            GTEST_SKIP() << "Temporary directory does not exist, cannot test file output";
        }
        backend_ = std::make_unique<docraft::backend::pdf::DocraftHaruBackend>();
    }

    docraft::backend::pdf::DocraftHaruBackend& backend() {
        return *backend_;
    }

    const docraft::backend::IDocraftPageRenderingBackend& page_backend() const {
        return *backend_->page_rendering();
    }

    docraft::backend::IDocraftPageRenderingBackend& edit_page_backend() {
        return *backend_->edit_page_rendering();
    }

    const docraft::backend::IDocraftTextRenderingBackend& text_backend() const {
        return *backend_->text_rendering();
    }

    docraft::backend::IDocraftTextRenderingBackend& edit_text_backend() {
        return *backend_->edit_text_rendering();
    }

private:
    std::unique_ptr<docraft::backend::pdf::DocraftHaruBackend> backend_;
};

TEST_F(DocraftHaruBackendTest, ExposesStableCapabilityAccessors) {
    const auto& const_backend = backend();

    ASSERT_NE(const_backend.line_rendering(), nullptr);
    ASSERT_NE(const_backend.text_rendering(), nullptr);
    ASSERT_NE(const_backend.shape_rendering(), nullptr);
    ASSERT_NE(const_backend.image_rendering(), nullptr);
    ASSERT_NE(const_backend.page_rendering(), nullptr);
    ASSERT_NE(const_backend.output_backend(), nullptr);
    ASSERT_NE(const_backend.font_backend(), nullptr);
    ASSERT_NE(const_backend.metadata_backend(), nullptr);

    EXPECT_EQ(const_backend.line_rendering(), backend().edit_line_rendering());
    EXPECT_EQ(const_backend.text_rendering(), backend().edit_text_rendering());
    EXPECT_EQ(const_backend.shape_rendering(), backend().edit_shape_rendering());
    EXPECT_EQ(const_backend.image_rendering(), backend().edit_image_rendering());
    EXPECT_EQ(const_backend.page_rendering(), backend().edit_page_rendering());
    EXPECT_EQ(const_backend.output_backend(), backend().edit_output_backend());
    EXPECT_EQ(const_backend.font_backend(), backend().edit_font_backend());
    EXPECT_EQ(const_backend.metadata_backend(), backend().edit_metadata_backend());
}

TEST_F(DocraftHaruBackendTest, StartsWithSinglePageAndValidDimensions) {
    EXPECT_EQ(page_backend().total_page_count(), 1U);
    EXPECT_EQ(page_backend().current_page_number(), 1U);
    EXPECT_GT(page_backend().page_width(), 0.0F);
    EXPECT_GT(page_backend().page_height(), 0.0F);
}
TEST_F(DocraftHaruBackendTest, MoveToNextPage) {
    edit_page_backend().add_new_page();
    EXPECT_EQ(page_backend().total_page_count(), 2U);
    EXPECT_EQ(page_backend().current_page_number(), 2U);
    edit_page_backend().go_to_page(0);// Go back to first page
    edit_page_backend().move_to_next_page();
    EXPECT_EQ(page_backend().current_page_number(), 2U);
}

TEST_F(DocraftHaruBackendTest, AddsAndNavigatesPages) {
    edit_page_backend().add_new_page();
    edit_page_backend().add_new_page();

    EXPECT_EQ(page_backend().total_page_count(), 3U);
    EXPECT_EQ(page_backend().current_page_number(), 3U);

    edit_page_backend().go_to_page(0);
    EXPECT_EQ(page_backend().current_page_number(), 1U);

    edit_page_backend().move_to_next_page();
    EXPECT_EQ(page_backend().current_page_number(), 2U);

    edit_page_backend().go_to_page(2);
    EXPECT_EQ(page_backend().current_page_number(), 3U);
}

TEST_F(DocraftHaruBackendTest, NavigatesFirstPreviousLastPages) {
    edit_page_backend().add_new_page();
    edit_page_backend().add_new_page();

    edit_page_backend().go_to_first_page();
    EXPECT_EQ(page_backend().current_page_number(), 1U);

    edit_page_backend().move_to_next_page();
    EXPECT_EQ(page_backend().current_page_number(), 2U);

    edit_page_backend().go_to_last_page();
    EXPECT_EQ(page_backend().current_page_number(), 3U);

    edit_page_backend().go_to_previous_page();
    EXPECT_EQ(page_backend().current_page_number(), 2U);
}

TEST_F(DocraftHaruBackendTest, ThrowsOnPreviousAtFirstPage) {
    edit_page_backend().go_to_first_page();
    EXPECT_THROW(edit_page_backend().go_to_previous_page(), docraft::exception::PageStateException);
}

TEST_F(DocraftHaruBackendTest, SetsPageFormat) {
    EXPECT_NO_THROW(edit_page_backend().set_page_format(docraft::backend::DocraftPageSize::kA3,
                                                        docraft::backend::DocraftPageOrientation::kLandscape));
    EXPECT_GT(page_backend().page_width(), 0.0F);
    EXPECT_GT(page_backend().page_height(), 0.0F);
}

TEST_F(DocraftHaruBackendTest, ThrowsWhenMovingPastLastPage) {
    EXPECT_THROW(edit_page_backend().move_to_next_page(), docraft::exception::PageStateException);
}

TEST_F(DocraftHaruBackendTest, ThrowsOnInvalidPageNavigation) {
    EXPECT_THROW(edit_page_backend().go_to_page(1U), docraft::exception::PageStateException);
    EXPECT_THROW(edit_page_backend().go_to_page(2U), docraft::exception::PageStateException);
}

TEST_F(DocraftHaruBackendTest, SupportsBuiltInFontAndTextMeasure) {
    ASSERT_NE(backend().font_backend(), nullptr);
    EXPECT_TRUE(backend().font_backend()->can_use_font("Helvetica", nullptr));
    EXPECT_NO_THROW(backend().font_backend()->set_font("Helvetica", 12.0F, nullptr));

    edit_text_backend().begin_text();
    edit_text_backend().draw_text("Hello backend", 20.0F, 20.0F);
    edit_text_backend().end_text();

    EXPECT_GT(text_backend().measure_text_width("Hello backend", "Helvetica", 12.0F), 0.0F);
}

TEST_F(DocraftHaruBackendTest, TranscodesUtf8AccentedCharactersForBuiltInFontMeasurement) {
    // Helvetica (a base-14 built-in) only ever resolves to WinAnsiEncoding, which
    // interprets each byte of the string as its own glyph -- if raw UTF-8 bytes for an
    // accented letter (e.g. "\xC3\xA0" for "a") leaked through untranscoded, "a" would
    // measure as two mojibake glyphs (roughly double the width of a single letter)
    // instead of the one accented glyph WinAnsiEncoding actually has for it.
    const float plain_width = text_backend().measure_text_width("a", "Helvetica", 12.0F);
    const float accented_width = text_backend().measure_text_width("\xC3\xA0", "Helvetica", 12.0F);
    EXPECT_GT(accented_width, 0.0F);
    EXPECT_NEAR(accented_width, plain_width, plain_width * 0.5F);
}

TEST_F(DocraftHaruBackendTest, DrawsUtf8AccentedTextWithBuiltInFontWithoutThrowing) {
    edit_text_backend().set_font("Helvetica", 12.0F);
    edit_text_backend().begin_text();
    EXPECT_NO_THROW(edit_text_backend().draw_text("Validit\xC3\xA0, citt\xC3\xA0, perch\xC3\xA9", 20.0F, 20.0F));
    edit_text_backend().end_text();
}

TEST_F(DocraftHaruBackendTest, ReportsPdfFileExtension) {
    ASSERT_NE(backend().output_backend(), nullptr);
    EXPECT_EQ(backend().output_backend()->file_extension(), ".pdf");
}

TEST_F(DocraftHaruBackendTest, ThrowsWhenSettingUnknownFont) {
    ASSERT_NE(backend().font_backend(), nullptr);
    EXPECT_THROW(backend().font_backend()->set_font("__missing_font__", 12.0F, nullptr),
                 docraft::exception::BackendStateException);
    EXPECT_FALSE(backend().font_backend()->can_use_font("__missing_font__", nullptr));
}

TEST_F(DocraftHaruBackendTest, SavesPdfToFile) {
    const auto output_path = docraft::test::utils::make_unique_temp_path(".pdf");

    ASSERT_NE(backend().output_backend(), nullptr);
    backend().output_backend()->save_to_file(output_path.string());

    ASSERT_TRUE(std::filesystem::exists(output_path));
    EXPECT_GT(std::filesystem::file_size(output_path), 0U);

    std::filesystem::remove(output_path);
}

// Bug #97: HPDF_SaveToFile's HPDF_STATUS was discarded, so a failed write (e.g.
// the output path is unwritable) still logged success and returned normally --
// docraft_tool exited 0 with the old file on disk untouched. save_to_file() must
// now surface that failure instead of swallowing it.
TEST_F(DocraftHaruBackendTest, ThrowsWhenOutputPathCannotBeWritten) {
    ASSERT_NE(backend().output_backend(), nullptr);
    // A path inside a directory that doesn't exist -- libharu's own file open
    // fails the same way it does for a locked/inaccessible file (HPDF_FILE_OPEN_ERROR).
    const std::string unwritable_path =
        "/__docraft_nonexistent_directory__/out.pdf";
    EXPECT_THROW(backend().output_backend()->save_to_file(unwritable_path),
                 docraft::exception::RenderingFailedException);
}

TEST_F(DocraftHaruBackendTest, SavesPdfWithMetadataInfo) {
    DocraftDocumentMetadata metadata;
    metadata.set_title("Docraft Metadata Title");
    metadata.set_author("Docraft Metadata Author");
    metadata.set_creator("Docraft Metadata Creator");
    metadata.set_producer("Docraft Metadata Producer");
    metadata.set_subject("Docraft Metadata Subject");
    metadata.set_keywords("docraft,metadata,test");
    metadata.set_trapped("False");
    metadata.set_gts_pdfx("PDF/X-3:2002");
    metadata.set_creation_date({2026, 2, 20, 8, 30, 15, '+', 0, 0});
    metadata.set_modification_date({2026, 2, 20, 9, 45, 10, '+', 0, 0});

    ASSERT_NE(backend().edit_metadata_backend(), nullptr);
    EXPECT_NO_THROW(backend().edit_metadata_backend()->set_document_metadata(metadata));

    const auto output_path = docraft::test::utils::make_unique_temp_path(".pdf");
    ASSERT_NE(backend().output_backend(), nullptr);
    backend().output_backend()->save_to_file(output_path.string());

    ASSERT_TRUE(std::filesystem::exists(output_path));
    EXPECT_GT(std::filesystem::file_size(output_path), 0U);

    std::filesystem::remove(output_path);
}

TEST(DocraftHaruPageBackendLifetimeTest, ClearsProviderRegistrationOnDestruction) {
    auto state = std::make_shared<docraft::backend::pdf::DocraftHaruSharedState>();

    {
        auto page_backend = std::make_unique<docraft::backend::pdf::DocraftHaruPageBackend>(state);
        ASSERT_EQ(state->page_operations_provider, page_backend.get());
    }

    EXPECT_EQ(state->page_operations_provider, nullptr);
    EXPECT_THROW(state->ensure_page_provider(), docraft::exception::BackendStateException);
}
} // namespace docraft::test::backend

namespace docraft::test::backend {
namespace {
std::uint32_t crc32_of(const std::vector<unsigned char>& bytes) {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const auto b : bytes) {
        crc ^= b;
        for (int i = 0; i < 8; ++i) {
            crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
        }
    }
    return ~crc;
}

void put32(std::vector<unsigned char>& out, std::uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<unsigned char>((v >> shift) & 0xFFU));
    }
}

void put_chunk(std::vector<unsigned char>& png, const std::string& type,
               const std::vector<unsigned char>& payload) {
    put32(png, static_cast<std::uint32_t>(payload.size()));
    std::vector<unsigned char> body(type.begin(), type.end());
    body.insert(body.end(), payload.begin(), payload.end());
    png.insert(png.end(), body.begin(), body.end());
    put32(png, crc32_of(body));
}

// Builds a valid 8-bit RGB PNG (stored deflate blocks) filled with a single colour.
std::vector<unsigned char> make_png(unsigned char r, unsigned char g, unsigned char b,
                                    std::uint32_t size = 4) {
    std::vector<unsigned char> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<unsigned char> ihdr;
    put32(ihdr, size);
    put32(ihdr, size);
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
    put_chunk(png, "IHDR", ihdr);

    std::vector<unsigned char> raw;
    for (std::uint32_t y = 0; y < size; ++y) {
        raw.push_back(0);  // filter: none
        for (std::uint32_t x = 0; x < size; ++x) {
            raw.insert(raw.end(), {r, g, b});
        }
    }
    std::uint32_t a = 1;
    std::uint32_t bsum = 0;
    for (const auto v : raw) {
        a = (a + v) % 65521U;
        bsum = (bsum + a) % 65521U;
    }
    std::vector<unsigned char> z = {0x78, 0x01, 0x01};
    const auto len = static_cast<std::uint16_t>(raw.size());
    z.push_back(static_cast<unsigned char>(len & 0xFFU));
    z.push_back(static_cast<unsigned char>(len >> 8));
    z.push_back(static_cast<unsigned char>(~len & 0xFFU));
    z.push_back(static_cast<unsigned char>((~len >> 8) & 0xFFU));
    z.insert(z.end(), raw.begin(), raw.end());
    put32(z, (bsum << 16) | a);
    put_chunk(png, "IDAT", z);
    put_chunk(png, "IEND", {});
    return png;
}

std::size_t count_image_objects(const std::filesystem::path& pdf_path) {
    std::ifstream in(pdf_path, std::ios::binary);
    const std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::size_t count = 0;
    for (auto pos = content.find("/Subtype /Image"); pos != std::string::npos;
         pos = content.find("/Subtype /Image", pos + 1)) {
        ++count;
    }
    return count;
}

class DocraftHaruImageCacheTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!std::filesystem::exists(std::filesystem::temp_directory_path())) {
            GTEST_SKIP() << "Temporary directory does not exist, cannot test file output";
        }
    }

    // Draws on several pages through `draw`, saves, and returns the image object count.
    template<typename DrawFn>
    std::size_t render(DrawFn&& draw, int pages = 5) {
        docraft::backend::pdf::DocraftHaruBackend backend;
        for (int i = 0; i < pages; ++i) {
            if (i > 0) {
                backend.edit_page_rendering()->add_new_page();
            }
            draw(*backend.edit_image_rendering(), i);
        }
        const auto out = docraft::test::utils::make_unique_temp_path(".pdf");
        backend.output_backend()->save_to_file(out.string());
        const auto n = count_image_objects(out);
        std::filesystem::remove(out);
        return n;
    }
};
}  // namespace

TEST_F(DocraftHaruImageCacheTest, FilePngDrawnOnEveryPageIsEmbeddedOnce) {
    const auto path = docraft::test::utils::make_unique_temp_path(".png");
    {
        const auto png = make_png(255, 0, 0);
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(png.data()),
                                                    static_cast<std::streamsize>(png.size()));
    }
    EXPECT_EQ(render([&](auto& img, int) { img.draw_png_image(path.string(), 10, 10, 50, 50); }), 1U);
    std::filesystem::remove(path);
}

TEST_F(DocraftHaruImageCacheTest, InMemoryPngDrawnOnEveryPageIsEmbeddedOnce) {
    const auto png = make_png(0, 255, 0);
    EXPECT_EQ(render([&](auto& img, int) {
        img.draw_png_image_from_memory(png.data(), png.size(), 10, 10, 50, 50);
    }), 1U);
}

TEST_F(DocraftHaruImageCacheTest, SameInMemoryContentInDifferentBuffersIsEmbeddedOnce) {
    EXPECT_EQ(render([&](auto& img, int) {
        const auto png = make_png(0, 255, 0);  // fresh buffer each draw
        img.draw_png_image_from_memory(png.data(), png.size(), 10, 10, 50, 50);
    }), 1U);
}

TEST_F(DocraftHaruImageCacheTest, DifferentImagesAreEmbeddedSeparately) {
    const auto red = make_png(255, 0, 0);
    const auto blue = make_png(0, 0, 255);
    EXPECT_EQ(render([&](auto& img, int) {
        img.draw_png_image_from_memory(red.data(), red.size(), 10, 10, 50, 50);
        img.draw_png_image_from_memory(blue.data(), blue.size(), 80, 10, 50, 50);
    }), 2U);
}

TEST_F(DocraftHaruImageCacheTest, RawRgbIsCachedByContentAndDimensions) {
    const std::vector<unsigned char> a(4 * 4 * 3, 10);
    const std::vector<unsigned char> b(4 * 4 * 3, 200);
    EXPECT_EQ(render([&](auto& img, int) {
        img.draw_raw_rgb_image_from_memory(a.data(), 4, 4, 10, 10, 50, 50);
    }), 1U);
    EXPECT_EQ(render([&](auto& img, int) {
        img.draw_raw_rgb_image_from_memory(a.data(), 4, 4, 10, 10, 50, 50);
        img.draw_raw_rgb_image_from_memory(b.data(), 4, 4, 70, 10, 50, 50);
        img.draw_raw_rgb_image_from_memory(a.data(), 2, 8, 130, 10, 50, 50);
    }), 3U);
}

TEST_F(DocraftHaruImageCacheTest, FailedLoadIsNotCachedAndStillThrows) {
    docraft::backend::pdf::DocraftHaruBackend backend;
    EXPECT_THROW(backend.edit_image_rendering()->draw_png_image("/nonexistent/x.png", 0, 0, 10, 10),
                 docraft::exception::RenderingFailedException);
    EXPECT_THROW(backend.edit_image_rendering()->draw_png_image("/nonexistent/x.png", 0, 0, 10, 10),
                 docraft::exception::RenderingFailedException);
}

}  // namespace docraft::test::backend
