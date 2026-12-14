#include <string>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <memory>

#include <gtest/gtest.h>

#include "docraft/craft/docraft_loom_craft_language_parser.h"
#include "docraft/exception/docraft_exceptions.h"
#include "docraft/loom/nodes/docraft_loom_image.h"
#include "docraft/loom/nodes/docraft_loom_text.h"
#include "docraft/templating/docraft_template_engine.h"
#include "docraft/loom/nodes/docraft_loom_vstack.h"
#include "docraft/templating/docraft_template_engine.h"
#include "docraft/utils/docraft_font_registry.h"
#include "docraft/utils/docraft_test_temp_file.h"
#include "docraft/utils/docraft_loom_layout_box_test_access.h"

TEST(DocraftLoomCraftLanguageParserTest, ParsesFullDocumentWithHeaderBodyFooter)
{
  const char* xml = R"XML(
<Document>
  <Header margin_left="30" margin_right="30" border_width="0.5">
    <Text>Header text</Text>
  </Header>
  <Body margin_left="20" margin_top="15">
    <Title>Hello</Title>
    <Text>Body copy</Text>
  </Body>
  <Footer margin_bottom="5">
    <PageNumber />
  </Footer>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(xml));

  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);

  ASSERT_TRUE(creator->root_node());
  ASSERT_TRUE(creator->header());
  ASSERT_TRUE(creator->footer());

  const auto header_vstack = std::dynamic_pointer_cast<docraft::loom::nodes::DocraftLoomVStack>(creator->header());
  ASSERT_TRUE(header_vstack);
  EXPECT_FLOAT_EQ(header_vstack->style().border_width, 0.5F);

  EXPECT_FLOAT_EQ(creator->header_margins().left, 30.0F);
  EXPECT_FLOAT_EQ(creator->header_margins().right, 30.0F);
  EXPECT_FLOAT_EQ(creator->body_margins().left, 20.0F);
  EXPECT_FLOAT_EQ(creator->body_margins().top, 15.0F);
  EXPECT_FLOAT_EQ(creator->footer_margins().bottom, 5.0F);
}

TEST(DocraftLoomCraftLanguageParserTest, HeaderBodyFooterFallBackToDefaultMarginWhenUnspecified)
{
  const char* xml = R"XML(
<Document>
  <Header>
    <Text>Header text</Text>
  </Header>
  <Body>
    <Text>Body copy</Text>
  </Body>
  <Footer>
    <PageNumber />
  </Footer>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(xml));

  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);

  // No margin_* attribute given anywhere -- every edge must fall back to
  // DocraftLoomPdfCreator::Margins::kDefaultMarginPt, so content never sits flush
  // against its region's own edge.
  constexpr float kExpectedDefaultMargin = docraft::loom::DocraftLoomPdfCreator::Margins::kDefaultMarginPt;
  EXPECT_FLOAT_EQ(creator->header_margins().top, kExpectedDefaultMargin);
  EXPECT_FLOAT_EQ(creator->header_margins().left, kExpectedDefaultMargin);
  EXPECT_FLOAT_EQ(creator->body_margins().top, kExpectedDefaultMargin);
  EXPECT_FLOAT_EQ(creator->body_margins().left, kExpectedDefaultMargin);
  EXPECT_FLOAT_EQ(creator->footer_margins().bottom, kExpectedDefaultMargin);
  EXPECT_FLOAT_EQ(creator->footer_margins().left, kExpectedDefaultMargin);
}

TEST(DocraftLoomCraftLanguageParserTest, ParsesDocumentWithOnlyRequiredBody)
{
  const char* xml = R"XML(
<Document>
  <Body>
    <Text>Just body</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(xml));

  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);
  ASSERT_TRUE(creator->root_node());
  EXPECT_FALSE(creator->header());
  EXPECT_FALSE(creator->footer());
}

TEST(DocraftLoomCraftLanguageParserTest, AppliesSettingsPageAndRatios)
{
  const char* xml = R"XML(
<Document>
  <Settings>
    <Page size="A3" orientation="landscape" />
    <SectionRatios header_ratio="0.1" body_ratio="0.8" footer_ratio="0.1" />
    <Fonts />
  </Settings>
  <Metadata>
    <DocumentTitle>Quarterly Report</DocumentTitle>
  </Metadata>
  <Body>
    <Text>Body</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(xml));

  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);
  EXPECT_FLOAT_EQ(creator->header_ratio(), 0.1F);
  EXPECT_FLOAT_EQ(creator->body_ratio(), 0.8F);
  EXPECT_FLOAT_EQ(creator->footer_ratio(), 0.1F);
}

TEST(DocraftLoomCraftLanguageParserTest, HeaderTallerThanRatioPushesBodyDownInsteadOfOverlapping)
{
  const char* xml = R"XML(
<Document>
  <Settings>
    <SectionRatios header_ratio="0.01" body_ratio="0.9" footer_ratio="0.01" />
  </Settings>
  <Header>
    <Text font_size="20">A tall header that needs more than 1 percent of the page</Text>
  </Header>
  <Body>
    <Text>Body</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(xml));

  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);
  EXPECT_NO_THROW(creator->create());

  ASSERT_TRUE(creator->header());
  const auto& header_frame = creator->header()->layout_box().frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof());
  const float header_bottom = header_frame.position.y + header_frame.size.height;

  const auto body_vstack = std::dynamic_pointer_cast<docraft::loom::nodes::DocraftLoomVStack>(creator->root_node());
  ASSERT_TRUE(body_vstack);
  // Body must start below the header's actual bottom edge -- not at the tiny
  // header_ratio-allocated position, which would overlap this header's real content.
  EXPECT_GT(body_vstack->layout_box().frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()).position.y, header_bottom);
}

TEST(DocraftLoomCraftLanguageParserTest, FooterTallerThanRatioStaysFullyOnThePage)
{
  const char* xml = R"XML(
<Document>
  <Settings>
    <Page size="A4" orientation="portrait" />
    <SectionRatios header_ratio="0.06" body_ratio="0.9" footer_ratio="0.01" />
  </Settings>
  <Body>
    <Text>Body</Text>
  </Body>
  <Footer>
    <Text font_size="20">A tall footer that needs more than 1 percent of the page</Text>
  </Footer>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(xml));

  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);
  EXPECT_NO_THROW(creator->create());

  ASSERT_TRUE(creator->footer());
  const auto& footer_frame = creator->footer()->layout_box().frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof());
  // The footer's whole box must still fit on the (portrait A4, ~841.89pt-tall) page --
  // not overflow past the bottom edge just because footer_ratio's allocation was too
  // small for its real content.
  EXPECT_LE(footer_frame.position.y + footer_frame.size.height, 842.0F);
}

TEST(DocraftLoomCraftLanguageParserTest, AppliesMetadataAndRenders)
{
  const char* xml = R"XML(
<Document>
  <Metadata>
    <DocumentTitle>Quarterly Report</DocumentTitle>
    <Author>Mario Rossi</Author>
    <Keywords>report, q1</Keywords>
  </Metadata>
  <Body>
    <Text>Body</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(xml));

  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);
  EXPECT_NO_THROW(creator->create());

  const auto output_path = docraft::test::utils::make_unique_temp_path(".pdf");
  EXPECT_NO_THROW(creator->render(output_path));
  ASSERT_TRUE(std::filesystem::exists(output_path));
  EXPECT_GT(std::filesystem::file_size(output_path), 0U);
  std::filesystem::remove(output_path);
}

namespace {
// libharu writes info-dict strings as UTF-16BE hex (e.g. "Ann" -> 0041006E006E), so the helper
// searches for that encoding.
std::string utf16be_hex(const std::string& text)
{
  static constexpr char kDigits[] = "0123456789ABCDEF";
  std::string out = "0000";
  out.clear();
  for (const char c : text)
  {
    const auto b = static_cast<unsigned char>(c);
    out += "00";
    out += kDigits[b >> 4];
    out += kDigits[b & 0xF];
  }
  return out;
}

std::string render_to_string(docraft::craft::DocraftLoomCraftLanguageParser& parser)
{
  const auto creator = parser.edit_creator();
  creator->create();
  const auto output_path = docraft::test::utils::make_unique_temp_path(".pdf");
  creator->render(output_path);
  std::ifstream in(output_path, std::ios::binary);
  const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  in.close();
  std::filesystem::remove(output_path);
  return bytes;
}

std::string metadata_document(const std::string& metadata_body)
{
  return "<Document><Metadata>" + metadata_body + "</Metadata><Body><Text>x</Text></Body></Document>";
}
} // namespace

TEST(DocraftLoomCraftLanguageParserTest, MetadataValuesAreTemplated)
{
  auto engine = std::make_shared<docraft::templating::DocraftTemplateEngine>();
  engine->add_template_variable("author", "Ann");
  engine->add_template_variable("title", "Invoice42");
  engine->set_strict(true);

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  parser.set_template_engine(engine);
  ASSERT_NO_THROW(parser.parse(
      metadata_document("<Author>${author}</Author><DocumentTitle>${title}</DocumentTitle>")));
  const std::string pdf = render_to_string(parser);
  EXPECT_NE(pdf.find(utf16be_hex("Ann")), std::string::npos);
  EXPECT_NE(pdf.find(utf16be_hex("Invoice42")), std::string::npos);
  EXPECT_EQ(pdf.find(utf16be_hex("${author}")), std::string::npos);
}

TEST(DocraftLoomCraftLanguageParserTest, MetadataMissingVariableThrowsInStrictMode)
{
  auto engine = std::make_shared<docraft::templating::DocraftTemplateEngine>();
  engine->set_strict(true);

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  parser.set_template_engine(engine);
  EXPECT_THROW(parser.parse(metadata_document("<Author>${missing}</Author>")),
               docraft::exception::TemplateVariableNotFoundException);
}

TEST(DocraftLoomCraftLanguageParserTest, MetadataMissingVariableIsLeftAsIsWhenNotStrict)
{
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  ASSERT_NO_THROW(parser.parse(metadata_document("<Author>${missing}</Author>")));
  EXPECT_NE(render_to_string(parser).find(utf16be_hex("${missing}")), std::string::npos);
}

TEST(DocraftLoomCraftLanguageParserTest, MetadataUnknownTagThrows)
{
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_THROW(parser.parse(metadata_document("<Title>Oops</Title>")),
               docraft::exception::InvalidInputException);
  docraft::craft::DocraftLoomCraftLanguageParser parser2;
  EXPECT_THROW(parser2.parse(metadata_document("<Authors>Oops</Authors>")),
               docraft::exception::InvalidInputException);
}

TEST(DocraftLoomCraftLanguageParserTest, MetadataKnownButUnsupportedTagsAreAccepted)
{
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(metadata_document(
      "<CreationDate/><ModificationDate/><Trapped>True</Trapped><GtsPdfx/><AutoKeywords/>"
      "<Author>Ann</Author>")));
}

TEST(DocraftLoomCraftLanguageParserTest, ThrowsOnInvalidPageSize)
{
  const char* xml = R"XML(
<Document>
  <Settings>
    <Page size="Tabloid" />
  </Settings>
  <Body>
    <Text>Body</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_THROW(parser.parse(xml), docraft::exception::InvalidInputException);
}

TEST(DocraftLoomCraftLanguageParserTest, ThrowsOnAttributeDirectlyOnSettings)
{
  const char* xml = R"XML(
<Document>
  <Settings page_size="A4" />
  <Body>
    <Text>Body</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_THROW(parser.parse(xml), docraft::exception::InvalidInputException);
}

TEST(DocraftLoomCraftLanguageParserTest, ParsesAndRendersWithCustomFontFamily)
{
  const std::string fonts_dir = DOCRAFT_TEST_FONTS_DIR;
  const std::string xml = R"XML(
<Document>
  <Settings>
    <Fonts>
      <Font name="TestOpenSans">
        <FontNormal src=")XML" + fonts_dir + R"XML(/OpenSans/OpenSans.ttf" />
        <FontBold src=")XML" + fonts_dir + R"XML(/OpenSans/OpenSans-Bold.ttf" />
      </Font>
    </Fonts>
  </Settings>
  <Body>
    <Text font_name="TestOpenSans">Regular</Text>
    <Text font_name="TestOpenSans" style="bold">Bold</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(xml));

  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);
  EXPECT_NO_THROW(creator->create());

  const auto output_path = docraft::test::utils::make_unique_temp_path(".pdf");
  EXPECT_NO_THROW(creator->render(output_path));
  ASSERT_TRUE(std::filesystem::exists(output_path));
  EXPECT_GT(std::filesystem::file_size(output_path), 0U);
  std::filesystem::remove(output_path);
}

// Regression test: font_name="Roboto"/"OpenSans" (bundled via docraft/fonts.json) must
// resolve to a real embedded font with no <Settings><Fonts> registration -- previously
// this silently fell back to Helvetica (see DocraftLoomPdfCreator::register_bundled_fonts()).
TEST(DocraftLoomCraftLanguageParserTest, ParsesAndRendersWithBundledFontFamily)
{
  const char* xml = R"XML(
<Document>
  <Body>
    <Text font_name="Roboto">Roboto text</Text>
    <Text font_name="OpenSans">OpenSans text</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(xml));

  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);

  const auto* font_backend = creator->font_backend();
  ASSERT_NE(font_backend, nullptr);
  EXPECT_NE(font_backend->resolve_font_alias("Roboto"), "Roboto");
  EXPECT_NE(font_backend->resolve_font_alias("OpenSans"), "OpenSans");

  EXPECT_NO_THROW(creator->create());

  const auto output_path = docraft::test::utils::make_unique_temp_path(".pdf");
  EXPECT_NO_THROW(creator->render(output_path));
  ASSERT_TRUE(std::filesystem::exists(output_path));
  EXPECT_GT(std::filesystem::file_size(output_path), 0U);
  std::filesystem::remove(output_path);
}

TEST(DocraftLoomCraftLanguageParserTest, ThrowsWhenFontHasNoVariants)
{
  const char* xml = R"XML(
<Document>
  <Settings>
    <Fonts>
      <Font name="Empty" />
    </Fonts>
  </Settings>
  <Body>
    <Text>Body</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_THROW(parser.parse(xml), docraft::exception::InvalidInputException);
}

TEST(DocraftLoomCraftLanguageParserTest, FontsDefaultAttributeAppliesToNodesWithoutFontName)
{
  const std::string fonts_dir = DOCRAFT_TEST_FONTS_DIR;
  const std::string xml = R"XML(
<Document>
  <Settings>
    <Fonts default="TestOpenSans">
      <Font name="TestOpenSans">
        <FontNormal src=")XML" + fonts_dir + R"XML(/OpenSans/OpenSans.ttf" />
      </Font>
    </Fonts>
  </Settings>
  <Body>
    <Text>Uses the default</Text>
    <Text font_name="Times-Roman">Uses its own font</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(xml));

  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);

  const auto body_vstack = std::dynamic_pointer_cast<docraft::loom::nodes::DocraftLoomVStack>(creator->root_node());
  ASSERT_TRUE(body_vstack);
  ASSERT_EQ(body_vstack->children_count(), 2);

  const auto default_text = std::dynamic_pointer_cast<const docraft::loom::nodes::DocraftLoomText>(
      body_vstack->child(0));
  ASSERT_TRUE(default_text);
  EXPECT_EQ(default_text->font_family(), "TestOpenSans");

  const auto explicit_text = std::dynamic_pointer_cast<const docraft::loom::nodes::DocraftLoomText>(
      body_vstack->child(1));
  ASSERT_TRUE(explicit_text);
  EXPECT_EQ(explicit_text->font_family(), "Times-Roman");
}

TEST(DocraftLoomCraftLanguageParserTest, ThrowsWhenFontsDefaultAttributeIsEmpty)
{
  const char* xml = R"XML(
<Document>
  <Settings>
    <Fonts default="" />
  </Settings>
  <Body>
    <Text>Body</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_THROW(parser.parse(xml), docraft::exception::InvalidInputException);
}

TEST(DocraftLoomCraftLanguageParserTest, ThrowsWhenFontMissingName)
{
  const std::string fonts_dir = DOCRAFT_TEST_FONTS_DIR;
  const std::string xml = R"XML(
<Document>
  <Settings>
    <Fonts>
      <Font>
        <FontNormal src=")XML" + fonts_dir + R"XML(/OpenSans/OpenSans.ttf" />
      </Font>
    </Fonts>
  </Settings>
  <Body>
    <Text>Body</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_THROW(parser.parse(xml), docraft::exception::InvalidInputException);
}

TEST(DocraftLoomCraftLanguageParserTest, ThrowsWhenFontsAppearsTwiceInSettings)
{
  const char* xml = R"XML(
<Document>
  <Settings>
    <Fonts />
    <Fonts />
  </Settings>
  <Body>
    <Text>Body</Text>
  </Body>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_THROW(parser.parse(xml), docraft::exception::InvalidInputException);
}

TEST(DocraftLoomCraftLanguageParserTest, ThrowsWhenBodyIsMissing)
{
  const char* xml = R"XML(
<Document>
  <Header><Text>Header only</Text></Header>
</Document>
)XML";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_THROW(parser.parse(xml), docraft::exception::InvalidInputException);
}
TEST(DocraftCraftLanguageParserTest, TypoTopLevelElement)
{
  const char* xml = R"XML(<Document><Body></Body><Boddy></Boddy></Document>)XML";
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_THROW(parser.parse(xml), docraft::exception::InvalidInputException);
}
TEST(DocraftCraftLanguageParserTest, DuplicatedTopLevelElements)
{
  const char* xml = R"XML(<Document><Body></Body><Body></Body></Document>)XML";
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_THROW(parser.parse(xml), docraft::exception::InvalidInputException);
}

namespace {
void expect_no_room_for_body(const char* xml)
{
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  ASSERT_NO_THROW(parser.parse(xml));
  const auto creator = parser.edit_creator();
  ASSERT_TRUE(creator);
  try
  {
    creator->create();
    FAIL() << "expected LayoutConfigurationException";
  }
  catch (const docraft::exception::LayoutConfigurationException& ex)
  {
    EXPECT_NE(std::string(ex.what()).find("page height"), std::string::npos) << ex.what();
  }
}
} // namespace

TEST(DocraftLoomCraftLanguageParserTest, TallHeaderLeavingNoBodyRoomThrows)
{
  expect_no_room_for_body(R"XML(
<Document>
  <Settings><Page size="A4" /></Settings>
  <Header><Rectangle height="900" background_color="red" /></Header>
  <Body><Text>a</Text></Body>
</Document>
)XML");
}

TEST(DocraftLoomCraftLanguageParserTest, TallFooterLeavingNoBodyRoomThrows)
{
  expect_no_room_for_body(R"XML(
<Document>
  <Settings><Page size="A4" /></Settings>
  <Body><Text>a</Text></Body>
  <Footer><Rectangle height="900" background_color="red" /></Footer>
</Document>
)XML");
}

TEST(DocraftLoomCraftLanguageParserTest, LargeBodyMarginsLeavingNoBodyRoomThrows)
{
  expect_no_room_for_body(R"XML(
<Document>
  <Settings><Page size="A4" /></Settings>
  <Body margin_top="500" margin_bottom="500"><Text>a</Text></Body>
</Document>
)XML");
}

TEST(DocraftLoomCraftLanguageParserTest, NormalDocumentStillCreates)
{
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  ASSERT_NO_THROW(parser.parse("<Document><Body><Text>a</Text></Body></Document>"));
  EXPECT_NO_THROW(parser.edit_creator()->create());
}

namespace {
std::string brand_document_xml(bool declare_brand)
{
  const std::string font_path = std::string(DOCRAFT_TEST_FONTS_DIR) + "/OpenSans/OpenSans.ttf";
  std::string xml = "<Document>";
  if (declare_brand)
  {
    xml += "<Settings><Fonts><Font name=\"Brand\"><FontNormal src=\"" + font_path +
      "\"/></Font></Fonts></Settings>";
  }
  xml += "<Body><Text font_name=\"Brand\">Brand text</Text></Body></Document>";
  return xml;
}

std::string read_file(const std::filesystem::path& path)
{
  std::ifstream in(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
}  // namespace

// Regression test (#111): <Font> declarations are per document and must not leak into a
// later document rendered in the same process.
TEST(DocraftLoomCraftLanguageParserTest, DeclaredFontAliasDoesNotLeakIntoLaterDocument)
{
  const auto path_a = docraft::test::utils::make_unique_temp_path(".pdf");
  const auto path_b = docraft::test::utils::make_unique_temp_path(".pdf");

  {
    docraft::craft::DocraftLoomCraftLanguageParser parser;
    parser.parse(brand_document_xml(true));
    const auto creator = parser.edit_creator();
    ASSERT_TRUE(creator);
    EXPECT_NE(creator->font_backend()->resolve_font_alias("Brand"), "Brand");
    creator->create();
    creator->render(path_a);
  }
  {
    docraft::craft::DocraftLoomCraftLanguageParser parser;
    parser.parse(brand_document_xml(false));
    const auto creator = parser.edit_creator();
    ASSERT_TRUE(creator);
    EXPECT_EQ(creator->font_backend()->resolve_font_alias("Brand"), "Brand");
    // Bundled families stay available in every document.
    EXPECT_NE(creator->font_backend()->resolve_font_alias("OpenSans"), "OpenSans");
    creator->create();
    creator->render(path_b);
  }

  // A embeds the declared font; B falls back to Helvetica and never embeds OpenSans.
  EXPECT_NE(read_file(path_a).find("OpenSans"), std::string::npos);
  EXPECT_EQ(read_file(path_b).find("OpenSans"), std::string::npos);
  EXPECT_NE(read_file(path_b).find("Helvetica"), std::string::npos);

  std::filesystem::remove(path_a);
  std::filesystem::remove(path_b);
}

// Regression test (#111): creators built concurrently must not race on font state
// (meaningful under TSan; under ASan it still checks both documents get their own aliases).
TEST(DocraftLoomCraftLanguageParserTest, ConcurrentCreatorsHaveIndependentFontAliases)
{
  constexpr int kThreads = 2;
  std::array<std::filesystem::path, kThreads> outputs;
  for (auto& out : outputs)
  {
    out = docraft::test::utils::make_unique_temp_path(".pdf");
  }
  std::array<bool, kThreads> declared_ok{};
  std::array<bool, kThreads> undeclared_ok{};

  auto work = [&](int index)
  {
    for (int iteration = 0; iteration < 3; ++iteration)
    {
      const bool declare = index == 0;
      docraft::craft::DocraftLoomCraftLanguageParser parser;
      parser.parse(brand_document_xml(declare));
      const auto creator = parser.edit_creator();
      const bool resolved = creator->font_backend()->resolve_font_alias("Brand") != "Brand";
      (declare ? declared_ok : undeclared_ok)[static_cast<std::size_t>(index)] = (resolved == declare);
      creator->create();
      creator->render(outputs[static_cast<std::size_t>(index)]);
    }
  };

  std::thread t0(work, 0);
  std::thread t1(work, 1);
  t0.join();
  t1.join();

  EXPECT_TRUE(declared_ok[0]);
  EXPECT_TRUE(undeclared_ok[1]);
  for (const auto& out : outputs)
  {
    EXPECT_GT(std::filesystem::file_size(out), 0U);
    std::filesystem::remove(out);
  }
}

namespace {
  // Temp project dir holding a .craft plus sibling assets, removed on destruction.
  struct TempProject {
    std::filesystem::path dir;
    TempProject() {
      dir = docraft::test::utils::make_unique_temp_path("_proj");
      std::filesystem::remove(dir);
      std::filesystem::create_directories(dir);
    }
    ~TempProject() {
      std::error_code ec;
      std::filesystem::remove_all(dir, ec);
    }
    void write(const std::string& name, const std::string& content) const {
      std::ofstream(dir / name, std::ios::binary) << content;
    }
  };

  const char* kRelativeDoc = R"XML(
<Document>
  <Settings><Fonts><Font name="Brand"><FontNormal src="Custom.ttf"/></Font></Fonts></Settings>
  <Body>
    <Image src="logo.png" width="50" height="50" />
    <Text font_name="Brand">x</Text>
  </Body>
</Document>)XML";

  std::shared_ptr<docraft::loom::nodes::DocraftLoomImage> first_image(
      const std::shared_ptr<docraft::loom::DocraftLoomPdfCreator>& creator) {
    const auto root = std::dynamic_pointer_cast<docraft::loom::nodes::DocraftLoomNode>(creator->root_node());
    for (int i = 0; root && i < root->children_count(); ++i) {
      if (auto image = std::dynamic_pointer_cast<docraft::loom::nodes::DocraftLoomImage>(root->edit_child(i))) {
        return image;
      }
    }
    return nullptr;
  }
} // namespace

TEST(DocraftLoomCraftLanguageParserTest, RelativeImageAndFontResolveAgainstCraftFileDirectory)
{
  const TempProject project;
  project.write("logo.png", "not-really-a-png");
  std::filesystem::copy_file(std::filesystem::path(DOCRAFT_TEST_FONTS_DIR) / "OpenSans" / "OpenSans.ttf",
                             project.dir / "Custom.ttf");
  project.write("rel.craft", kRelativeDoc);

  // CWD is wherever the test runs from, not the project dir.
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  ASSERT_NO_THROW(parser.load_from_file(project.dir / "rel.craft"));
  const auto image = first_image(parser.edit_creator());
  ASSERT_TRUE(image);
  EXPECT_EQ(std::filesystem::path(image->path()), (project.dir / "logo.png").lexically_normal());
}

TEST(DocraftLoomCraftLanguageParserTest, AbsoluteImagePathIsLeftUntouched)
{
  const TempProject project;
  project.write("logo.png", "x");
  const auto absolute = (project.dir / "logo.png").string();
  const std::string xml = "<Document><Body><Image src=\"" + absolute + "\" width=\"5\" height=\"5\"/></Body></Document>";
  project.write("abs.craft", xml);

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  parser.set_base_directory(std::filesystem::temp_directory_path() / "elsewhere");
  ASSERT_NO_THROW(parser.load_from_file(project.dir / "abs.craft"));
  EXPECT_EQ(first_image(parser.edit_creator())->path(), absolute);
}

TEST(DocraftLoomCraftLanguageParserTest, ParseStringUsesExplicitBaseDirectory)
{
  const TempProject project;
  project.write("logo.png", "x");
  const std::string xml = "<Document><Body><Image src=\"logo.png\" width=\"5\" height=\"5\"/></Body></Document>";

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  parser.set_base_directory(project.dir);
  ASSERT_NO_THROW(parser.parse(xml));
  EXPECT_EQ(std::filesystem::path(first_image(parser.edit_creator())->path()),
            (project.dir / "logo.png").lexically_normal());
}

TEST(DocraftLoomCraftLanguageParserTest, TemplatedImageSrcIsResolvedBeforePathResolution)
{
  const TempProject project;
  project.write("logo.png", "x");
  project.write("t.craft", "<Document><Body><Image src=\"${logo}\" width=\"5\" height=\"5\"/></Body></Document>");

  auto engine = std::make_shared<docraft::templating::DocraftTemplateEngine>();
  engine->add_template_variable("logo", "logo.png");
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  parser.set_template_engine(engine);
  ASSERT_NO_THROW(parser.load_from_file(project.dir / "t.craft"));
  EXPECT_EQ(std::filesystem::path(first_image(parser.edit_creator())->path()),
            (project.dir / "logo.png").lexically_normal());
}

TEST(DocraftLoomCraftLanguageParserTest, MissingImageReportsResolvedPath)
{
  const TempProject project;
  project.write("m.craft", "<Document><Body><Image src=\"nope.png\" width=\"5\" height=\"5\"/></Body></Document>");

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  try {
    parser.load_from_file(project.dir / "m.craft");
    FAIL() << "expected InvalidInputException";
  } catch (const docraft::exception::InvalidInputException& ex) {
    const std::string message = ex.what();
    EXPECT_NE(message.find("Image file not found"), std::string::npos) << message;
    EXPECT_NE(message.find((project.dir / "nope.png").string()), std::string::npos) << message;
    EXPECT_NE(message.find("src=\"nope.png\""), std::string::npos) << message;
  }
}

TEST(DocraftLoomCraftLanguageParserTest, MissingFontReportsResolvedPath)
{
  const TempProject project;
  project.write("logo.png", "x");
  project.write("f.craft", kRelativeDoc);

  docraft::craft::DocraftLoomCraftLanguageParser parser;
  try {
    parser.load_from_file(project.dir / "f.craft");
    FAIL() << "expected InvalidInputException";
  } catch (const docraft::exception::InvalidInputException& ex) {
    const std::string message = ex.what();
    EXPECT_NE(message.find("Font file not found"), std::string::npos) << message;
    EXPECT_NE(message.find((project.dir / "Custom.ttf").string()), std::string::npos) << message;
  }
}

namespace {
  std::string new_page_doc(const std::string& header, const std::string& body, const std::string& footer = "")
  {
    return "<Document>" + (header.empty() ? "" : "<Header>" + header + "</Header>") +
           "<Body>" + body + "</Body>" + (footer.empty() ? "" : "<Footer>" + footer + "</Footer>") +
           "</Document>";
  }

  void expect_new_page_rejected(const std::string& xml, const std::string& container)
  {
    docraft::craft::DocraftLoomCraftLanguageParser parser;
    try
    {
      parser.parse(xml);
      FAIL() << "expected InvalidInputException";
    }
    catch (const docraft::exception::InvalidInputException& e)
    {
      const std::string message = e.what();
      EXPECT_NE(message.find("only allowed directly inside <Body>"), std::string::npos) << message;
      EXPECT_NE(message.find("found inside <" + container + ">"), std::string::npos) << message;
    }
  }
}

TEST(DocraftLoomCraftLanguageParserTest, NewPageDirectlyInBodyIsAccepted)
{
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(new_page_doc("", "<Text>a</Text><NewPage/><Text>b</Text>")));
}

TEST(DocraftLoomCraftLanguageParserTest, NewPageFromBodyLevelForeachIsAccepted)
{
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  EXPECT_NO_THROW(parser.parse(new_page_doc("", R"(<Foreach n="2"><Text>a</Text><NewPage/></Foreach>)")));
  EXPECT_NO_THROW(parser.parse(new_page_doc(
      "", R"(<Foreach n="2"><Foreach n="2"><Text>a</Text><NewPage/></Foreach></Foreach>)")));
}

TEST(DocraftLoomCraftLanguageParserTest, NewPageInsideLayoutIsRejected)
{
  expect_new_page_rejected(new_page_doc("", R"(<Layout orientation="vertical"><NewPage/></Layout>)"), "Layout");
}

TEST(DocraftLoomCraftLanguageParserTest, NewPageInsideRectangleIsRejected)
{
  expect_new_page_rejected(new_page_doc("", R"(<Rectangle><Text>a</Text><NewPage/></Rectangle>)"), "Rectangle");
}

TEST(DocraftLoomCraftLanguageParserTest, NewPageInsideForeachInsideLayoutIsRejected)
{
  expect_new_page_rejected(
      new_page_doc("", R"(<Layout orientation="vertical"><Foreach n="2"><NewPage/></Foreach></Layout>)"), "Layout");
}

TEST(DocraftLoomCraftLanguageParserTest, NewPageInsideNestedContainerIsRejected)
{
  expect_new_page_rejected(
      new_page_doc("", R"(<Layout orientation="vertical"><Rectangle><NewPage/></Rectangle></Layout>)"), "Rectangle");
}

TEST(DocraftLoomCraftLanguageParserTest, NewPageInsideHeaderOrFooterIsRejected)
{
  expect_new_page_rejected(new_page_doc("<NewPage/>", "<Text>a</Text>"), "Header");
  expect_new_page_rejected(new_page_doc("", "<Text>a</Text>", "<NewPage/>"), "Footer");
}

TEST(DocraftLoomCraftLanguageParserTest, NewPageInsideTableCellIsRejected)
{
  docraft::craft::DocraftLoomCraftLanguageParser parser;
  const std::string xml = new_page_doc(
      "", R"(<Table><Row><Cell><NewPage/></Cell></Row></Table>)");
  EXPECT_THROW(parser.parse(xml), docraft::exception::InvalidInputException);
}
