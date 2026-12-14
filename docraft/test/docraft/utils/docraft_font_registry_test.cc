#include <algorithm>

#include <gtest/gtest.h>

#include "docraft/utils/docraft_font_registry.h"

TEST(DocraftFontRegistryTest, RegisterFontFromFileKeepsFirstEntryAndOwnsBuffer)
{
    auto& registry = docraft::utils::DocraftFontRegistry::instance();
    const std::string path = std::string(DOCRAFT_TEST_FONTS_DIR) + "/Roboto/Roboto.ttf";
    EXPECT_TRUE(registry.register_font("RegistryFileFont-Test", path));
    const auto* first = registry.find_font("RegistryFileFont-Test");
    ASSERT_NE(first, nullptr);
    const auto* first_data = first->data;
    // Re-registering the same name must not replace the entry (and must not leak).
    EXPECT_TRUE(registry.register_font("RegistryFileFont-Test", path));
    EXPECT_EQ(registry.find_font("RegistryFileFont-Test")->data, first_data);
    EXPECT_GT(registry.find_font("RegistryFileFont-Test")->size, 0U);
}

TEST(DocraftFontRegistryTest, RegisteredFontNamesListsRawFontsOnly)
{
    auto& registry = docraft::utils::DocraftFontRegistry::instance();
    EXPECT_EQ(registry.registered_font_names().size(), registry.raw_font_names().size());
}

// Regression test: fonts.h's static registrars for the bundled fonts (docraft/fonts.json)
// only run if fonts.h's translation unit actually gets linked into the final binary --
// a static library linker drops it otherwise, since nothing else in it is referenced. This
// links against the real static archive (unlike a mock-backed unit test), so it is the
// only test that would have caught that regression.
TEST(DocraftFontRegistryTest, BundledFontsAreRegisteredAtStartup)
{
    const auto names = docraft::utils::DocraftFontRegistry::instance().raw_font_names();
    EXPECT_NE(std::find(names.begin(), names.end(), "Roboto"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "OpenSans"), names.end());
}
