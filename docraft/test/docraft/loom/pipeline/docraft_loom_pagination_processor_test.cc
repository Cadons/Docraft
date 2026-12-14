#include <gtest/gtest.h>

#include "docraft/loom/nodes/docraft_loom_new_page.h"
#include "docraft/loom/nodes/docraft_loom_table.h"
#include "docraft/loom/nodes/docraft_loom_table_cell.h"
#include "docraft/loom/nodes/docraft_loom_text.h"
#include "docraft/loom/nodes/docraft_loom_vstack.h"
#include "docraft/loom/pipeline/docraft_loom_pagination_processor.h"
#include "docraft/utils/docraft_mock_rendering_backend.h"
#include "docraft/utils/docraft_loom_layout_box_test_access.h"

namespace docraft::test {
    namespace {
        std::shared_ptr<loom::nodes::DocraftLoomTableCell> make_positioned_cell(float y, float height, bool is_title) {
            auto cell = std::make_shared<loom::nodes::DocraftLoomTableCell>();
            auto text = std::make_shared<loom::nodes::DocraftLoomText>("x");
            // set_content() makes text a real child (see DocraftLoomTableCell's class
            // doc), so shift_subtree_position's generic child recursion reaches it too
            // -- it needs its own sealed frame, not just the cell's.
            text->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
                .position = {.x = 0.0F, .y = y}, .size = {.width = 50.0F, .height = height}
            };
            cell->set_content(text);
            cell->set_is_title(is_title);
            cell->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
                .position = {.x = 0.0F, .y = y}, .size = {.width = 50.0F, .height = height}
            };
            return cell;
        }

        // 100x100 mock page, the size every test in this file lays its content out
        // against.
        utils::MockPageBackend make_standard_page_backend() {
            auto config = utils::MockBackendSharedState::Config{};
            config.page_width = 100.0F;
            config.page_height = 100.0F;
            return utils::MockPageBackend{std::make_shared<utils::MockBackendSharedState>(config)};
        }

        // Gives every settable style/identity property of a Text a non-default value, so
        // a clone that silently drops any of them is caught by expect_same_text_style.
        void apply_non_default_style(loom::nodes::DocraftLoomText &text) {
            text.set_font_family("Courier");
            text.set_font_size(17.5F);
            text.set_bold(true);
            text.set_italic(true);
            text.set_underline(true);
            text.set_strikeout(true);
            text.set_color(DocraftColor::fromRGB(0.25F, 0.5F, 0.75F, 1.0F));
            text.set_alignment(loom::nodes::TextAlignment::kRight);
            text.set_wrap_width(50.0F);
            text.set_ascent(8.5F);
            text.set_descent(-3.5F);
            text.set_name("styled");
            text.set_padding(1.5F);
            text.set_margin(1.0F, 2.0F, 3.0F, 4.0F);
            text.set_z_index(7);
            text.set_position_mode(loom::nodes::DocraftPositionType::kAbsolute);
            text.set_explicit_position({.x = 11.0F, .y = 12.0F});
        }

        // Compares every style getter (everything but the text content, wrapped lines
        // and layout box, which a split deliberately replaces per fragment).
        void expect_same_text_style(const loom::nodes::DocraftLoomText &expected,
                                    const loom::nodes::DocraftLoomText &actual) {
            EXPECT_EQ(actual.font_family(), expected.font_family());
            EXPECT_EQ(actual.font_size(), expected.font_size());
            EXPECT_EQ(actual.bold(), expected.bold());
            EXPECT_EQ(actual.italic(), expected.italic());
            EXPECT_EQ(actual.underline(), expected.underline());
            EXPECT_EQ(actual.strikeout(), expected.strikeout());
            EXPECT_EQ(actual.color().toRGB().r, expected.color().toRGB().r);
            EXPECT_EQ(actual.color().toRGB().g, expected.color().toRGB().g);
            EXPECT_EQ(actual.color().toRGB().b, expected.color().toRGB().b);
            EXPECT_EQ(actual.color().toRGB().a, expected.color().toRGB().a);
            EXPECT_EQ(actual.alignment(), expected.alignment());
            EXPECT_EQ(actual.wrap_width(), expected.wrap_width());
            EXPECT_EQ(actual.width(), expected.width());
            EXPECT_EQ(actual.ascent(), expected.ascent());
            EXPECT_EQ(actual.descent(), expected.descent());
            EXPECT_EQ(actual.name(), expected.name());
            EXPECT_EQ(actual.padding(), expected.padding());
            EXPECT_EQ(actual.margin().top, expected.margin().top);
            EXPECT_EQ(actual.margin().right, expected.margin().right);
            EXPECT_EQ(actual.margin().bottom, expected.margin().bottom);
            EXPECT_EQ(actual.margin().left, expected.margin().left);
            EXPECT_EQ(actual.z_index(), expected.z_index());
            EXPECT_EQ(actual.position_mode(), expected.position_mode());
            EXPECT_EQ(actual.explicit_position().x, expected.explicit_position().x);
            EXPECT_EQ(actual.explicit_position().y, expected.explicit_position().y);
        }

        // Runs a header row + one 12-line oversized row (whose text uses `body_text`) through
        // pagination on a 100x100 page and returns the two resulting tables.
        struct SplitResult {
            std::shared_ptr<loom::nodes::DocraftLoomVStack> body;
            std::shared_ptr<loom::nodes::DocraftLoomTable> page0;
            std::shared_ptr<loom::nodes::DocraftLoomTable> page1;
            int total_pages = 0;
        };

        SplitResult split_styled_row(const std::shared_ptr<loom::nodes::DocraftLoomText> &body_text,
                                     const std::shared_ptr<loom::nodes::DocraftLoomText> &header_text) {
            constexpr float kLineHeight = 10.0F;
            constexpr int kLineCount = 12;
            std::vector<std::string> lines;
            for (int i = 0; i < kLineCount; ++i) {
                lines.push_back("L" + std::to_string(i));
            }
            const auto proof = docraft::test::utils::LayoutBoxTestAccess::make_layout_proof();
            body_text->set_wrapped_lines(lines);
            body_text->edit_layout_box().measured_size = {.width = 50.0F, .height = kLineHeight * kLineCount};
            body_text->edit_layout_box().edit_frame(proof) = {
                .position = {.x = 0.0F, .y = 20.0F}, .size = {.width = 50.0F, .height = kLineHeight * kLineCount}
            };
            auto content_cell = std::make_shared<loom::nodes::DocraftLoomTableCell>();
            content_cell->set_content(body_text);
            const float natural = (kLineHeight * kLineCount) + (2.0F * loom::nodes::DocraftLoomTable::kCellPaddingY);
            content_cell->edit_layout_box().measured_size = {.width = 50.0F, .height = natural};
            content_cell->edit_layout_box().edit_frame(proof) = {
                .position = {.x = 0.0F, .y = 20.0F}, .size = {.width = 50.0F, .height = natural}
            };

            auto header_cell = make_positioned_cell(10.0F, 10.0F, true);
            if (header_text) {
                header_text->edit_layout_box().edit_frame(proof) = {
                    .position = {.x = 0.0F, .y = 10.0F}, .size = {.width = 50.0F, .height = 10.0F}
                };
                header_cell->set_content(header_text);
            }

            auto table = std::make_shared<loom::nodes::DocraftLoomTable>();
            table->add_row({header_cell});
            table->add_row({content_cell});
            table->edit_layout_box().edit_frame(proof) = {
                .position = {.x = 0.0F, .y = 10.0F}, .size = {.width = 50.0F, .height = 10.0F + natural}
            };

            SplitResult result;
            result.body = std::make_shared<loom::nodes::DocraftLoomVStack>();
            result.body->edit_layout_box().edit_frame(proof);
            result.body->add_child(table);

            auto page_backend = make_standard_page_backend();
            loom::pipeline::DocraftLoomPaginationProcessor processor;
            result.total_pages = processor.paginate_body(*result.body, 10.0F, 80.0F, &page_backend);
            if (result.body->children_count() == 2) {
                result.page0 = std::dynamic_pointer_cast<loom::nodes::DocraftLoomTable>(result.body->edit_child(0));
                result.page1 = std::dynamic_pointer_cast<loom::nodes::DocraftLoomTable>(result.body->edit_child(1));
            }
            return result;
        }

        // A VStack body with a single positioned DocraftLoomText child -- optionally
        // named, for tests that need to assert the overflow warning names the node.
        std::shared_ptr<loom::nodes::DocraftLoomVStack> make_single_text_body(
            const std::string& text, float y, float height, const std::string& name = "") {
            auto node = std::make_shared<loom::nodes::DocraftLoomText>(text);
            if (!name.empty()) {
                node->set_name(name);
            }
            node->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
                .position = {.x = 0.0F, .y = y}, .size = {.width = 50.0F, .height = height}
            };
            auto body = std::make_shared<loom::nodes::DocraftLoomVStack>();
            body->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof());
            body->add_child(node);
            return body;
        }
    } // namespace
    TEST(DocraftLoomPaginationProcessorTest, NewPageForcesBreakRegardlessOfRemainingSpace)
    {
        auto config = utils::MockBackendSharedState::Config{};
        config.page_width = 100.0F;
        config.page_height = 100.0F;
        auto state = std::make_shared<utils::MockBackendSharedState>(config);
        utils::MockPageBackend page_backend{state};

        auto body = std::make_shared<loom::nodes::DocraftLoomVStack>();
        body->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof());

        auto first = std::make_shared<loom::nodes::DocraftLoomText>("first");
        first->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
            .position = {.x = 0.0F, .y = 10.0F}, .size = {.width = 50.0F, .height = 10.0F}
        };
        body->add_child(first);

        // Plenty of room left on the current page -- without the forced-break special
        // case, `second` below would simply continue flowing right after `first`.
        auto new_page = std::make_shared<loom::nodes::DocraftLoomNewPage>();
        new_page->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof());
        body->add_child(new_page);

        auto second = std::make_shared<loom::nodes::DocraftLoomText>("second");
        second->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
            .position = {.x = 0.0F, .y = 20.0F}, .size = {.width = 50.0F, .height = 10.0F}
        };
        body->add_child(second);

        loom::pipeline::DocraftLoomPaginationProcessor processor;
        const int total_pages =
            processor.paginate_body(*body, /*body_top_y=*/10.0F, /*body_height=*/80.0F, &page_backend);

        EXPECT_EQ(total_pages, 2);
        ASSERT_EQ(body->children_count(), 3);
        EXPECT_EQ(body->child(0)->layout_box().page_index(docraft::test::utils::LayoutBoxTestAccess::make_page_index_proof()), 0);
        EXPECT_EQ(body->child(2)->layout_box().page_index(docraft::test::utils::LayoutBoxTestAccess::make_page_index_proof()), 1);
        EXPECT_EQ(page_backend.total_page_count(), 2U);
    }

    TEST(DocraftLoomPaginationProcessorTest, NoNewPageStaysOnOnePage)
    {
        auto config = utils::MockBackendSharedState::Config{};
        config.page_width = 100.0F;
        config.page_height = 100.0F;
        auto state = std::make_shared<utils::MockBackendSharedState>(config);
        utils::MockPageBackend page_backend{state};

        auto body = std::make_shared<loom::nodes::DocraftLoomVStack>();
        body->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof());
        auto only = std::make_shared<loom::nodes::DocraftLoomText>("only");
        only->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
            .position = {.x = 0.0F, .y = 10.0F}, .size = {.width = 50.0F, .height = 10.0F}
        };
        body->add_child(only);

        loom::pipeline::DocraftLoomPaginationProcessor processor;
        const int total_pages =
            processor.paginate_body(*body, /*body_top_y=*/10.0F, /*body_height=*/80.0F, &page_backend);

        EXPECT_EQ(total_pages, 1);
    }



    // Regression test for a table shaped [title row, oversized row]: before the fix,
    // try_split_table kept re-cloning the title row onto every remainder (fit_rows
    // pinned at 1, never reaching the fit_rows == 0 bail-out), so paginate_body never
    // terminated. This test must simply complete.
    TEST(DocraftLoomPaginationProcessorTest, OversizedRowAfterHeaderIsAcceptedAsOverflowInsteadOfLooping) {
        auto config = utils::MockBackendSharedState::Config{};
        config.page_width = 100.0F;
        config.page_height = 100.0F;
        auto state = std::make_shared<utils::MockBackendSharedState>(config);
        utils::MockPageBackend page_backend{state};

        auto table = std::make_shared<loom::nodes::DocraftLoomTable>();
        table->add_row({make_positioned_cell(10.0F, 10.0F, true), make_positioned_cell(10.0F, 10.0F, true)});
        table->add_row({make_positioned_cell(20.0F, 200.0F, false), make_positioned_cell(20.0F, 200.0F, false)});
        table->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
            .position = {.x = 0.0F, .y = 10.0F}, .size = {.width = 100.0F, .height = 210.0F}
        };

        auto body = std::make_shared<loom::nodes::DocraftLoomVStack>();
        body->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof());
        body->add_child(table);

        loom::pipeline::DocraftLoomPaginationProcessor processor;
        const int total_pages =
                processor.paginate_body(*body, /*body_top_y=*/10.0F, /*body_height=*/80.0F, &page_backend);

        EXPECT_EQ(total_pages, 1);
        ASSERT_EQ(body->children_count(), 1);
        EXPECT_EQ(body->child(0)->layout_box().page_index(docraft::test::utils::LayoutBoxTestAccess::make_page_index_proof()), 0);
    }

    // Non-regression: a table with a header row that genuinely needs to split across
    // pages (one full data row fits alongside the header, the next doesn't) must still
    // split correctly, with the header cloned onto the continuation.
    TEST(DocraftLoomPaginationProcessorTest, TableWithHeaderStillSplitsAcrossPagesWhenRowsIndividuallyFit) {
        auto config = utils::MockBackendSharedState::Config{};
        config.page_width = 100.0F;
        config.page_height = 100.0F;
        auto state = std::make_shared<utils::MockBackendSharedState>(config);
        utils::MockPageBackend page_backend{state};

        auto table = std::make_shared<loom::nodes::DocraftLoomTable>();
        table->add_row({make_positioned_cell(10.0F, 10.0F, true), make_positioned_cell(10.0F, 10.0F, true)});
        table->add_row({make_positioned_cell(20.0F, 40.0F, false), make_positioned_cell(20.0F, 40.0F, false)});
        table->add_row({make_positioned_cell(60.0F, 40.0F, false), make_positioned_cell(60.0F, 40.0F, false)});
        table->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
            .position = {.x = 0.0F, .y = 10.0F}, .size = {.width = 100.0F, .height = 90.0F}
        };

        auto body = std::make_shared<loom::nodes::DocraftLoomVStack>();
        body->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof());
        body->add_child(table);

        loom::pipeline::DocraftLoomPaginationProcessor processor;
        const int total_pages =
                processor.paginate_body(*body, /*body_top_y=*/10.0F, /*body_height=*/80.0F, &page_backend);

        EXPECT_EQ(total_pages, 2);
        ASSERT_EQ(body->children_count(), 2);
        EXPECT_EQ(body->child(0)->layout_box().page_index(docraft::test::utils::LayoutBoxTestAccess::make_page_index_proof()), 0);
        EXPECT_EQ(body->child(1)->layout_box().page_index(docraft::test::utils::LayoutBoxTestAccess::make_page_index_proof()), 1);

        auto continuation = std::dynamic_pointer_cast<const loom::nodes::DocraftLoomTable>(body->child(1));
        ASSERT_NE(continuation, nullptr);
        ASSERT_EQ(continuation->row_count(), 2);
        EXPECT_TRUE(continuation->cell(0, 0)->is_title());
        EXPECT_FALSE(continuation->cell(1, 0)->is_title());
    }

    // A cell whose content was actually wrapped into multiple lines (unlike the plain,
    // never-wrapped cells above) must have its text split across as many pages as
    // needed, instead of just overflowing whole on one page.
    TEST(DocraftLoomPaginationProcessorTest, OversizedWrappedCellContentSplitsAcrossPages) {
        auto config = utils::MockBackendSharedState::Config{};
        config.page_width = 100.0F;
        config.page_height = 100.0F;
        auto state = std::make_shared<utils::MockBackendSharedState>(config);
        utils::MockPageBackend page_backend{state};

        constexpr float kLineHeight = 10.0F;
        constexpr int kLineCount = 12;
        std::vector<std::string> lines;
        for (int i = 0; i < kLineCount; ++i) {
            lines.push_back("L" + std::to_string(i));
        }

        auto wrapped_text = std::make_shared<loom::nodes::DocraftLoomText>("irrelevant -- wrapped_lines wins");
        wrapped_text->set_wrap_width(50.0F);
        wrapped_text->set_wrapped_lines(lines);
        wrapped_text->edit_layout_box().measured_size = {.width = 50.0F, .height = kLineHeight * kLineCount};
        // set_content() below makes wrapped_text a real child of content_cell, so
        // shift_subtree_position's generic child recursion reaches it too.
        wrapped_text->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
            .position = {.x = 0.0F, .y = 20.0F}, .size = {.width = 50.0F, .height = kLineHeight * kLineCount}
        };

        auto content_cell = std::make_shared<loom::nodes::DocraftLoomTableCell>();
        content_cell->set_content(wrapped_text);
        const float content_natural_height =
                (kLineHeight * kLineCount) + (2.0F * loom::nodes::DocraftLoomTable::kCellPaddingY);
        content_cell->edit_layout_box().measured_size = {.width = 50.0F, .height = content_natural_height};
        content_cell->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
            .position = {.x = 0.0F, .y = 20.0F}, .size = {.width = 50.0F, .height = content_natural_height}
        };

        auto table = std::make_shared<loom::nodes::DocraftLoomTable>();
        table->add_row({make_positioned_cell(10.0F, 10.0F, true), make_positioned_cell(10.0F, 10.0F, true)});
        table->add_row({content_cell, make_positioned_cell(20.0F, 10.0F, false)});
        table->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof()) = {
            .position = {.x = 0.0F, .y = 10.0F}, .size = {.width = 100.0F, .height = 10.0F + content_natural_height}
        };

        auto body = std::make_shared<loom::nodes::DocraftLoomVStack>();
        body->edit_layout_box().edit_frame(docraft::test::utils::LayoutBoxTestAccess::make_layout_proof());
        body->add_child(table);

        loom::pipeline::DocraftLoomPaginationProcessor processor;
        const int total_pages =
                processor.paginate_body(*body, /*body_top_y=*/10.0F, /*body_height=*/80.0F, &page_backend);

        // available_height per page = page_bottom_y(90) - row_top(20) = 70; minus cell
        // padding (2*2.5) leaves 65, which fits floor(65/10) = 6 lines per page ->
        // 12 lines split into two pages of 6.
        EXPECT_EQ(total_pages, 2);
        ASSERT_EQ(body->children_count(), 2);

        auto page0 = std::dynamic_pointer_cast<const loom::nodes::DocraftLoomTable>(body->child(0));
        auto page1 = std::dynamic_pointer_cast<const loom::nodes::DocraftLoomTable>(body->child(1));
        ASSERT_NE(page0, nullptr);
        ASSERT_NE(page1, nullptr);
        EXPECT_EQ(page0->layout_box().page_index(docraft::test::utils::LayoutBoxTestAccess::make_page_index_proof()), 0);
        EXPECT_EQ(page1->layout_box().page_index(docraft::test::utils::LayoutBoxTestAccess::make_page_index_proof()), 1);

        auto page0_text = std::dynamic_pointer_cast<const loom::nodes::DocraftLoomText>(page0->cell(1, 0)->content());
        auto page1_text = std::dynamic_pointer_cast<const loom::nodes::DocraftLoomText>(page1->cell(1, 0)->content());
        ASSERT_NE(page0_text, nullptr);
        ASSERT_NE(page1_text, nullptr);

        std::vector<std::string> reconstructed = page0_text->wrapped_lines();
        reconstructed.insert(reconstructed.end(), page1_text->wrapped_lines().begin(),
                             page1_text->wrapped_lines().end());
        EXPECT_EQ(reconstructed, lines);

        EXPECT_TRUE(page1->cell(0, 0)->is_title()); // header repeated onto the continuation
    }

    // Regression test for #110: split_row_content() clones the cell through clone_cell(),
    // which used to copy Text style field by field and skipped strikeout (and anything
    // else not listed). Every fragment -- kept, remainder, and the header repeated onto
    // the continuation -- must carry every style property of the original.
    TEST(DocraftLoomPaginationProcessorTest, SplitCellFragmentsKeepEveryTextStyleProperty) {
        auto body_text = std::make_shared<loom::nodes::DocraftLoomText>("irrelevant");
        apply_non_default_style(*body_text);
        auto header_text = std::make_shared<loom::nodes::DocraftLoomText>("H");
        apply_non_default_style(*header_text);
        header_text->set_font_size(9.0F);
        header_text->set_name("header");

        const auto result = split_styled_row(body_text, header_text);
        ASSERT_EQ(result.total_pages, 2);
        ASSERT_NE(result.page0, nullptr);
        ASSERT_NE(result.page1, nullptr);

        const auto kept = std::dynamic_pointer_cast<loom::nodes::DocraftLoomText>(result.page0->cell(1, 0)->content());
        const auto remainder =
                std::dynamic_pointer_cast<loom::nodes::DocraftLoomText>(result.page1->cell(1, 0)->content());
        const auto repeated_header =
                std::dynamic_pointer_cast<loom::nodes::DocraftLoomText>(result.page1->cell(0, 0)->content());
        ASSERT_NE(kept, nullptr);
        ASSERT_NE(remainder, nullptr);
        ASSERT_NE(repeated_header, nullptr);

        expect_same_text_style(*body_text, *kept);
        expect_same_text_style(*body_text, *remainder);
        expect_same_text_style(*header_text, *repeated_header);
        EXPECT_NE(kept.get(), body_text.get());
        EXPECT_NE(remainder.get(), kept.get());
    }

    TEST(DocraftLoomPaginationProcessorTest, SplitStruckOutCellKeepsStrikeoutOnAllFragments) {
        auto body_text = std::make_shared<loom::nodes::DocraftLoomText>("irrelevant");
        body_text->set_strikeout(true);
        body_text->set_wrap_width(50.0F);

        const auto result = split_styled_row(body_text, nullptr);
        ASSERT_EQ(result.total_pages, 2);
        ASSERT_NE(result.page0, nullptr);
        ASSERT_NE(result.page1, nullptr);
        for (const auto &page: {result.page0, result.page1}) {
            const auto text = std::dynamic_pointer_cast<loom::nodes::DocraftLoomText>(page->cell(1, 0)->content());
            ASSERT_NE(text, nullptr);
            EXPECT_TRUE(text->strikeout());
        }
    }

    // Regression test for #58: a non-table node taller than the available page height
    // used to overflow the page bottom with no diagnostic at all (exit code 0, no
    // warning). It's still accepted as overflow -- the layout behavior is unchanged --
    // but it must now be logged so the mistake is visible in tool/CI output.
    TEST(DocraftLoomPaginationProcessorTest, OversizedNonTableNodeLogsWarning) {
        auto page_backend = make_standard_page_backend();
        auto body = make_single_text_body("way too tall", /*y=*/10.0F, /*height=*/200.0F, "overflowing_text");

        loom::pipeline::DocraftLoomPaginationProcessor processor;

        testing::internal::CaptureStdout();
        const int total_pages =
                processor.paginate_body(*body, /*body_top_y=*/10.0F, /*body_height=*/80.0F, &page_backend);
        const std::string stdout_log = testing::internal::GetCapturedStdout();

        EXPECT_EQ(total_pages, 1);
        ASSERT_EQ(body->children_count(), 1);
        EXPECT_EQ(body->child(0)->layout_box().page_index(docraft::test::utils::LayoutBoxTestAccess::make_page_index_proof()), 0);
        EXPECT_NE(stdout_log.find("[WARNING]"), std::string::npos);
        EXPECT_NE(stdout_log.find("overflowing_text"), std::string::npos);
    }

    // A node that fits within the available page height must not trigger the overflow
    // warning.
    TEST(DocraftLoomPaginationProcessorTest, FittingNodeLogsNoWarning) {
        auto page_backend = make_standard_page_backend();
        auto body = make_single_text_body("only", /*y=*/10.0F, /*height=*/10.0F);

        loom::pipeline::DocraftLoomPaginationProcessor processor;

        testing::internal::CaptureStdout();
        processor.paginate_body(*body, /*body_top_y=*/10.0F, /*body_height=*/80.0F, &page_backend);
        const std::string stdout_log = testing::internal::GetCapturedStdout();

        EXPECT_EQ(stdout_log.find("[WARNING]"), std::string::npos);
    }
} // namespace docraft::test
