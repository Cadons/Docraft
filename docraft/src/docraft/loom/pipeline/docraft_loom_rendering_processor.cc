//
// Created by Matteo on 29/06/2026.
//

#include "docraft/loom/pipeline/docraft_loom_rendering_processor.h"

#include <algorithm>
#include <memory>
#include <sstream>

#include "docraft/backend/pdf/docraft_haru_text_backend.h"
#include "docraft/exception/docraft_input_exceptions.h"
#include "docraft/loom/nodes/docraft_loom_circle.h"
#include "docraft/loom/nodes/docraft_loom_curve_line.h"
#include "docraft/loom/nodes/docraft_loom_hstack.h"
#include "docraft/loom/nodes/docraft_loom_image.h"
#include "docraft/loom/nodes/docraft_loom_layout_box_access.h"
#include "docraft/loom/nodes/docraft_loom_line.h"
#include "docraft/loom/nodes/docraft_loom_list.h"
#include "docraft/loom/nodes/docraft_loom_new_page.h"
#include "docraft/loom/nodes/docraft_loom_page_number.h"
#include "docraft/loom/nodes/docraft_loom_paragraph.h"
#include "docraft/loom/nodes/docraft_loom_polygon.h"
#include "docraft/loom/nodes/docraft_loom_canvas.h"
#include "docraft/loom/nodes/docraft_loom_rectangle.h"
#include "docraft/loom/nodes/docraft_loom_subtitle.h"
#include "docraft/loom/nodes/docraft_loom_table.h"
#include "docraft/loom/nodes/docraft_loom_text.h"
#include "docraft/loom/nodes/docraft_loom_title.h"
#include "docraft/loom/nodes/docraft_loom_triangle.h"
#include "docraft/loom/nodes/docraft_loom_vstack.h"
#include "docraft/loom/pipeline/docraft_loom_shape_draw_utils.h"

namespace docraft::loom::pipeline {
    DocraftLoomRenderingProcessor::DocraftLoomRenderingProcessor(
        docraft::backend::IDocraftRenderingCapabilityProvider* backend)
        : text_backend_(backend ? backend->edit_text_rendering() : nullptr),
          shape_backend_(backend ? backend->edit_shape_rendering() : nullptr),
          line_backend_(backend ? backend->edit_line_rendering() : nullptr),
          image_backend_(backend ? backend->edit_image_rendering() : nullptr)
    {
    }

    void DocraftLoomRenderingProcessor::set_current_page(int page_index, int total_page_count)
    {
        current_page_index_ = page_index;
        total_page_count_ = total_page_count;
    }

    bool DocraftLoomRenderingProcessor::should_render(const nodes::DocraftLoomNode& node) const
    {
        const int page_index = node.layout_box().page_index_or_unpaginated();
        return page_index < 0 || page_index == current_page_index_;
    }

    DocraftLoomRenderingProcessor::LineExtent DocraftLoomRenderingProcessor::draw_aligned_line(
        const std::string& line, float x, float y, const TextLineStyle& style)
    {
        const float actual_width = text_backend_->measure_text_width(line, style.font_name, style.font_size);
        if (style.alignment == nodes::TextAlignment::kJustified)
        {
            const auto spaces = std::count(line.begin(), line.end(), ' ');
            if (spaces == 0 || style.box_width <= actual_width)
            {
                text_backend_->draw_text(line, x, y);
                return {x, x + actual_width};
            }
            const float extra_space = (style.box_width - actual_width) / static_cast<float>(spaces);
            const float space_width = text_backend_->measure_text_width(" ", style.font_name, style.font_size);
            float word_x = x;
            std::istringstream iss(line);
            std::string word;
            bool first = true;
            while (iss >> word)
            {
                if (!first)
                {
                    word_x += space_width + extra_space;
                }
                text_backend_->draw_text(word, word_x, y);
                word_x += text_backend_->measure_text_width(word, style.font_name, style.font_size);
                first = false;
            }
            return {x, word_x};
        }

        float draw_x = x;
        if (style.alignment == nodes::TextAlignment::kCenter)
        {
            draw_x = x + (style.box_width - actual_width) / 2.0F;
        }
        else if (style.alignment == nodes::TextAlignment::kRight)
        {
            draw_x = x + (style.box_width - actual_width);
        }
        text_backend_->draw_text(line, draw_x, y);
        return {draw_x, draw_x + actual_width};
    }

    void DocraftLoomRenderingProcessor::draw_text_underline(float x_start, float x_end, float y_baseline,
                                                             float font_size, float descent, const RGB& color)
    {
        // No dedicated underline-position metric is exposed by the text backend, so the
        // offset below the baseline is derived from the font's own descent()
        // (populated by DocraftLoomMeasureProcessor) rather than a font_size guess --
        // descent is negative, so -descent is the magnitude of space below the
        // baseline, and the underline sits a third of the way into it.
        const float offset = -descent * kUnderlineDescentFraction;
        const float thickness = std::max(kTextRuleMinThickness, font_size * kTextRuleThicknessFontSizeFraction);
        draw_horizontal_text_rule(x_start, x_end, y_baseline + offset, thickness, color);
    }

    void DocraftLoomRenderingProcessor::draw_text_strikeout(float x_start, float x_end, float y_baseline,
                                                             float font_size, float ascent, const RGB& color)
    {
        // Mirrors draw_text_underline's reasoning: no x-height/strikeout-position
        // metric is exposed, so the offset above the baseline is a third of ascent()
        // (populated by DocraftLoomMeasureProcessor), which lands roughly through the
        // middle of lowercase glyphs for typical fonts.
        const float offset = ascent * kStrikeoutAscentFraction;
        const float thickness = std::max(kTextRuleMinThickness, font_size * kTextRuleThicknessFontSizeFraction);
        draw_horizontal_text_rule(x_start, x_end, y_baseline - offset, thickness, color);
    }

    void DocraftLoomRenderingProcessor::draw_horizontal_text_rule(float x_start, float x_end, float y,
                                                                   float thickness, const RGB& color)
    {
        if (x_end <= x_start)
        {
            return;
        }
        shape_backend_->save_state();
        if (color.a < 1.0F)
        {
            shape_backend_->set_stroke_alpha(color.a);
        }
        line_backend_->set_line_width(thickness);
        line_backend_->set_stroke_color(color.r, color.g, color.b);
        line_backend_->draw_line(x_start, y, x_end, y);
        shape_backend_->restore_state();
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomText* text)
    {
        if (!text || !should_render(*text))
            return;
        text_backend_->set_font(text->resolved_font_name(text_backend_->registered_font_names()), text->font_size());
        const auto& lines = text->wrapped_lines();
        const float ascent = text->ascent();
        const auto rgba = text->color().toRGB();
        if (lines.empty())
        {
            const float y = nodes::sealed_frame(*text).position.y + ascent;
            text_backend_->begin_text();
            text_backend_->set_text_color(rgba.r, rgba.g, rgba.b);
            text_backend_->draw_text(text->text(), nodes::sealed_frame(*text).position.x, y);
            text_backend_->end_text();
            // Path painting is not valid inside a BT/ET text object, so the
            // underline/strikeout strokes are issued after end_text().
            if (text->underline() || text->strikeout())
            {
                const float width = text_backend_->measure_text_width(text->text(), text->resolved_font_name(text_backend_->registered_font_names()),
                                                                       text->font_size());
                const float x_start = nodes::sealed_frame(*text).position.x;
                const float x_end = x_start + width;
                if (text->underline())
                {
                    draw_text_underline(x_start, x_end, y, text->font_size(), text->descent(), rgba);
                }
                if (text->strikeout())
                {
                    draw_text_strikeout(x_start, x_end, y, text->font_size(), ascent, rgba);
                }
            }
            return;
        }

        const float line_height = text->layout_box().measured_size.height / static_cast<float>(lines.size());
        const float box_x = nodes::sealed_frame(*text).position.x;
        const float box_top = nodes::sealed_frame(*text).position.y;
        TextLineStyle style{
            .box_width = text->wrap_width(),
            .alignment = text->alignment(),
            .font_name = text->resolved_font_name(text_backend_->registered_font_names()),
            .font_size = text->font_size(),
            .underline = text->underline(),
            .strikeout = text->strikeout(),
            .color = rgba
        };
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            const bool is_last_line = (i + 1 == lines.size());
            // Justified text stretches every line except the last, matching the
            // conventional look (a fully-justified last line reads as stretched-looking
            // gappy text instead of a natural paragraph end).
            style.alignment = (text->alignment() == nodes::TextAlignment::kJustified && is_last_line)
                                  ? nodes::TextAlignment::kLeft
                                  : text->alignment();
            if (lines[i].empty())
            {
                continue; // empty line: advances by a line height, draws nothing
            }
            const float y = box_top + ascent + line_height * static_cast<float>(i);
            text_backend_->begin_text();
            // Unlike the single-line branch above, this loop never went through
            // set_text_color() -- wrapped text silently kept whatever color the
            // backend's graphics state last had (e.g. white from a preceding table
            // header cell), regardless of this node's own color().
            text_backend_->set_text_color(rgba.r, rgba.g, rgba.b);
            const auto extent = draw_aligned_line(lines[i], box_x, y, style);
            text_backend_->end_text();
            if (style.underline)
            {
                draw_text_underline(extent.x_start, extent.x_end, y, style.font_size, text->descent(), style.color);
            }
            if (style.strikeout)
            {
                draw_text_strikeout(extent.x_start, extent.x_end, y, style.font_size, ascent, style.color);
            }
        }
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomTitle* node)
    {
        visit(static_cast<docraft::loom::nodes::DocraftLoomText*>(node));
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomSubtitle* node)
    {
        visit(static_cast<docraft::loom::nodes::DocraftLoomText*>(node));
    }

    void DocraftLoomRenderingProcessor::draw_container_background(const nodes::DocraftLoomShapeStyle& style,
                                                                   const nodes::Position& position,
                                                                   const nodes::Size& size)
    {
        const auto flags = DocraftLoomShapeDrawUtils::resolve_shape_draw_flags(style);
        if (!(flags.has_fill || flags.has_stroke))
        {
            return;
        }
        const DocraftLoomShapeDrawUtils::ShapeRenderTarget target{
            .shape_backend = shape_backend_,
            .line_backend = line_backend_
        };
        shape_backend_->save_state();
        DocraftLoomShapeDrawUtils::apply_shape_paint_state(target, style, flags);
        shape_backend_->draw_rectangle(position.x, position.y, size.width, size.height);
        DocraftLoomShapeDrawUtils::finish_shape_path(shape_backend_, flags);
        shape_backend_->restore_state();
    }

    void DocraftLoomRenderingProcessor::paint_children_clipped_to_frame(nodes::DocraftLoomNode& node,
                                                                         const nodes::Rect& frame)
    {
        shape_backend_->save_state();
        shape_backend_->clip_rectangle(frame.position.x, frame.position.y, frame.size.width, frame.size.height);
        for (int i: node.paint_order_indices())
            if (auto child = node.edit_child(i))
                child->accept(*this);
        shape_backend_->restore_state();
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomRectangle* node)
    {
        if (!node || !should_render(*node))
            return;
        const auto& frame = nodes::sealed_frame(*node);
        draw_container_background(node->style(), frame.position, frame.size);
        // Without this clip, a child whose computed size exceeds the rectangle's own
        // frame (e.g. a Text node whose own explicit wrap_width overrides the width
        // relayed by this rectangle) would paint past the rectangle's edges instead of
        // being contained by it.
        paint_children_clipped_to_frame(*node, frame);
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomCanvas* node)
    {
        if (!node || !should_render(*node))
            return;
        const auto& frame = nodes::sealed_frame(*node);
        draw_container_background(node->style(), frame.position, frame.size);
        // Trims anything that overflows the canvas bounds -- see visit(DocraftLoomCanvas*)
        // in the layout processor for how children are positioned relative to this
        // origin in the first place.
        paint_children_clipped_to_frame(*node, frame);
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomParagraph* paragraph)
    {
        if (!paragraph || !should_render(*paragraph))
            return;
        for (int i: paragraph->paint_order_indices()) {
            if (paragraph->edit_child(i))
                paragraph->edit_child(i)->accept(*this);
        }
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomVStack* node)
    {
        if (!node || !should_render(*node)) return;
        draw_container_background(node->style(), nodes::sealed_frame(*node).position, nodes::sealed_frame(*node).size);
        for (int i: node->paint_order_indices())
            if (auto child = node->edit_child(i))
                child->accept(*this);
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomHStack* node)
    {
        if (!node || !should_render(*node)) return;
        draw_container_background(node->style(), nodes::sealed_frame(*node).position, nodes::sealed_frame(*node).size);
        for (int i: node->paint_order_indices())
            if (auto child = node->edit_child(i))
                child->accept(*this);
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomBlankLine*)
    {
        // A blank line is a pure spacer -- it advances layout but draws nothing.
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomImage* image)
    {
        if (!image || !should_render(*image))
            return;
        // frame.position is already engine-space top-left, matching what these backend
        // calls expect internally -- do not subtract height() here (see coordinate note).
        const auto& pos = nodes::sealed_frame(*image).position;
        const auto& size = nodes::sealed_frame(*image).size;
        switch (image->format())
        {
        case nodes::ImageFormat::kPng:
            image_backend_->draw_png_image(image->path(), pos.x, pos.y, size.width, size.height);
            break;
        case nodes::ImageFormat::kJpeg:
            image_backend_->draw_jpeg_image(image->path(), pos.x, pos.y, size.width, size.height);
            break;
        case nodes::ImageFormat::kRaw:
            if (image->raw_data().empty())
            {
                throw exception::InvalidInputException("Raw image data is empty");
            }
            image_backend_->draw_raw_rgb_image_from_memory(image->raw_data().data(), image->raw_pixel_width(),
                                                           image->raw_pixel_height(), pos.x, pos.y, size.width,
                                                           size.height);
            break;
        }
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomLine* line)
    {
        if (!line || !should_render(*line))
            return;
        const auto rgba = line->border_color().toRGB();
        if (line->border_width() <= 0.0F || rgba.a <= 0.0F)
        {
            return;
        }

        const auto& pos = nodes::sealed_frame(*line).position;
        // start()/end() are plain offsets from the node's anchor, exactly like the local
        // points of a Polygon/Triangle: inside a Canvas that anchor is the canvas origin
        // (plus the line's own x/y, both defaulting to 0), so x1/y1/x2/y2 read as
        // canvas-local coordinates; in block flow it is the cursor. They are deliberately
        // NOT re-based onto their own bounding box first -- doing so used to collapse a
        // shared offset (e.g. `y1="100" y2="100"`, a horizontal line halfway down a
        // canvas) to zero and pin the line to the top of its container.
        const nodes::Position p1 = {.x = pos.x + line->start().x, .y = pos.y + line->start().y};
        const nodes::Position p2 = {.x = pos.x + line->end().x, .y = pos.y + line->end().y};

        shape_backend_->save_state();
        if (rgba.a < 1.0F)
        {
            shape_backend_->set_stroke_alpha(rgba.a);
        }
        line_backend_->set_line_width(line->border_width());
        line_backend_->set_stroke_color(rgba.r, rgba.g, rgba.b);
        line_backend_->set_line_dash_pattern(DocraftLoomShapeDrawUtils::resolve_dash_pattern(line->border_style()));
        line_backend_->draw_line(p1.x, p1.y, p2.x, p2.y);
        shape_backend_->restore_state();
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomCircle* node)
    {
        if (!node || !should_render(*node))
            return;
        const float radius_x = node->radius_x();
        const float radius_y = node->radius_y();
        const auto flags = DocraftLoomShapeDrawUtils::resolve_shape_draw_flags(node->style());
        if (radius_x <= 0.0F || radius_y <= 0.0F || !(flags.has_fill || flags.has_stroke))
        {
            return;
        }
        // frame.position is the bounding box's top-left corner, so the center sits one
        // semi-axis in on each side -- for a width/height-sized oval that is exactly the
        // middle of the box its four extreme points touch.
        const auto& pos = nodes::sealed_frame(*node).position;
        const nodes::Position center = {.x = pos.x + radius_x, .y = pos.y + radius_y};

        if (node->has_arc())
        {
            // An arc is an open path: it is stroked and never filled, so it takes the
            // border color/width directly rather than going through the fill/stroke
            // flags the closed outline uses.
            const auto rgba = node->style().border_color.toRGB();
            if (node->style().border_width <= 0.0F || rgba.a <= 0.0F)
            {
                return;
            }
            shape_backend_->save_state();
            if (rgba.a < 1.0F)
            {
                shape_backend_->set_stroke_alpha(rgba.a);
            }
            line_backend_->set_line_width(node->style().border_width);
            line_backend_->set_stroke_color(rgba.r, rgba.g, rgba.b);
            line_backend_->set_line_dash_pattern(
                DocraftLoomShapeDrawUtils::resolve_dash_pattern(node->style().border_style));
            shape_backend_->draw_arc(center.x, center.y, radius_x, node->arc_start_angle(), node->arc_end_angle());
            shape_backend_->stroke();
            shape_backend_->restore_state();
            return;
        }

        const DocraftLoomShapeDrawUtils::ShapeRenderTarget target{
            .shape_backend = shape_backend_,
            .line_backend = line_backend_
        };
        shape_backend_->save_state();
        DocraftLoomShapeDrawUtils::apply_shape_paint_state(target, node->style(), flags);
        if (node->is_circle())
        {
            shape_backend_->draw_circle(center.x, center.y, radius_x);
        }
        else
        {
            shape_backend_->draw_ellipse(center.x, center.y, radius_x, radius_y);
        }
        DocraftLoomShapeDrawUtils::finish_shape_path(shape_backend_, flags);
        shape_backend_->restore_state();
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomTriangle* node)
    {
        if (!node || !should_render(*node))
            return;
        DocraftLoomShapeDrawUtils::draw_shape_polygon({
            .target = {.shape_backend = shape_backend_, .line_backend = line_backend_},
            .style = node->style(),
            .origin = nodes::sealed_frame(*node).position,
            .points = node->points(),
        });
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomPolygon* node)
    {
        if (!node || !should_render(*node))
            return;
        DocraftLoomShapeDrawUtils::draw_shape_polygon({
            .target = {.shape_backend = shape_backend_, .line_backend = line_backend_},
            .style = node->style(),
            .origin = nodes::sealed_frame(*node).position,
            .points = node->points(),
        });
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomCurveLine* node)
    {
        if (!node || !should_render(*node))
            return;
        // An open curve is stroked, never filled or closed -- hence border_color/
        // border_width read off the node itself rather than a composed shape style.
        DocraftLoomShapeDrawUtils::draw_shape_curve({
            .target = {.shape_backend = shape_backend_, .line_backend = line_backend_},
            .border_color = node->border_color(),
            .border_width = node->border_width(),
            .border_style = node->border_style(),
            .origin = nodes::sealed_frame(*node).position,
            .points = node->points(),
        });
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomList* node)
    {
        if (!node || !should_render(*node))
            return;
        const auto& markers = node->markers();
        for (int i: node->paint_order_indices()) {
            auto text_child = std::dynamic_pointer_cast<nodes::DocraftLoomText>(node->edit_child(i));
            if (!text_child)
            {
                continue;
            }
            const auto& marker = markers[static_cast<std::size_t>(i)];
            if (marker.kind == nodes::DocraftLoomList::Marker::Kind::kBox)
            {
                const auto rgba = text_child->color().toRGB();
                shape_backend_->save_state();
                line_backend_->set_stroke_color(rgba.r, rgba.g, rgba.b);
                line_backend_->set_line_width(1.0F);
                shape_backend_->draw_rectangle(marker.position.x, marker.position.y, marker.width, marker.width);
                shape_backend_->stroke();
                shape_backend_->restore_state();
            }
            else if (!marker.text.empty())
            {
                text_backend_->set_font(text_child->resolved_font_name(text_backend_->registered_font_names()), text_child->font_size());
                text_backend_->begin_text();
                const auto marker_rgba = text_child->color().toRGB();
                text_backend_->set_text_color(marker_rgba.r, marker_rgba.g, marker_rgba.b);
                // Same baseline adjustment as DocraftLoomText's own visit(): marker.position
                // is the top of the marker's line box, not the baseline -- the baseline
                // sits `ascent` below that top, not a full line height below it.
                // ascent() was populated for text_child by the measure step.
                text_backend_->draw_text(marker.text, marker.position.x,
                                         marker.position.y + text_child->ascent());
                text_backend_->end_text();
            }
            text_child->accept(*this);
        }
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomTableCell* cell)
    {
        if (!cell)
            return;
        // Own explicit background, if set -- the table draws the default fallback for
        // cells that don't set one (see Table's visit()), so there's no precedence logic
        // to duplicate here.
        if (cell->background().has_value())
        {
            const auto rgba = cell->background()->toRGB();
            if (rgba.a > 0.0F)
            {
                const auto& pos = nodes::sealed_frame(*cell).position;
                const auto& size = nodes::sealed_frame(*cell).size;
                shape_backend_->save_state();
                if (rgba.a < 1.0F)
                {
                    shape_backend_->set_fill_alpha(rgba.a);
                }
                shape_backend_->set_fill_color(rgba.r, rgba.g, rgba.b);
                shape_backend_->draw_rectangle(pos.x, pos.y, size.width, size.height);
                shape_backend_->fill();
                shape_backend_->restore_state();
            }
        }
        if (auto content = cell->content())
        {
            content->accept(*this);
        }
    }

    // Default background: only for cells that don't already have their own explicit
    // background (which each cell draws itself in its own visit()).
    void DocraftLoomRenderingProcessor::draw_table_default_backgrounds(nodes::DocraftLoomTable& table)
    {
        if (!table.default_cell_background().has_value())
        {
            return;
        }
        const auto rgba = table.default_cell_background()->toRGB();
        if (rgba.a <= 0.0F)
        {
            return;
        }
        shape_backend_->save_state();
        if (rgba.a < 1.0F)
        {
            shape_backend_->set_fill_alpha(rgba.a);
        }
        shape_backend_->set_fill_color(rgba.r, rgba.g, rgba.b);
        for (int r = 0; r < table.row_count(); ++r)
        {
            for (int c = 0; c < table.column_count(); ++c)
            {
                auto cell = table.cell(r, c);
                if (!cell->background().has_value())
                {
                    const auto& pos = nodes::sealed_frame(*cell).position;
                    const auto& size = nodes::sealed_frame(*cell).size;
                    shape_backend_->draw_rectangle(pos.x, pos.y, size.width, size.height);
                    shape_backend_->fill();
                }
            }
        }
        shape_backend_->restore_state();
    }

    // Outer border + row/column dividers, derived directly from each cell's own resolved
    // frame (set by LayoutProcessor) -- the table itself caches no width/left geometry,
    // see the class docs on DocraftLoomTable for why.
    void DocraftLoomRenderingProcessor::draw_table_borders_and_dividers(nodes::DocraftLoomTable& table)
    {
        // Derived from the cells' own resolved frames -- not table.layout_box() directly
        // -- because that frame's position/size describe the outer padding() footprint
        // (see LayoutProcessor::visit(DocraftLoomTable*)), while the border must wrap
        // only the actual grid, inset by that padding from the footprint's edges.
        const auto table_pos = nodes::sealed_frame(*table.cell(0, 0)).position;
        nodes::Size table_size{};
        for (int c = 0; c < table.column_count(); ++c)
        {
            table_size.width += nodes::sealed_frame(*table.cell(0, c)).size.width;
        }
        for (int r = 0; r < table.row_count(); ++r)
        {
            table_size.height += table.row_height(r);
        }
        shape_backend_->save_state();
        line_backend_->set_stroke_color(0.0F, 0.0F, 0.0F);
        line_backend_->set_line_width(1.0F);
        // Outer border is a single closed rectangle path, not four independent line
        // segments -- with butt-cap line ends (libharu's default), four disjoint strokes
        // leave a gap at each corner where the segments only meet at a point rather than
        // overlapping in the corner square.
        shape_backend_->draw_rectangle(table_pos.x, table_pos.y, table_size.width, table_size.height);
        shape_backend_->stroke();
        for (int c = 1; c < table.column_count(); ++c)
        {
            const float x = nodes::sealed_frame(*table.cell(0, c)).position.x;
            line_backend_->draw_line(x, table_pos.y, x, table_pos.y + table_size.height);
        }
        for (int r = 1; r < table.row_count(); ++r)
        {
            const float y = nodes::sealed_frame(*table.cell(r, 0)).position.y;
            line_backend_->draw_line(table_pos.x, y, table_pos.x + table_size.width, y);
        }
        shape_backend_->restore_state();
    }

    // Non-title cells first, title cells last, so title text paints over any divider
    // beneath it -- generalizes legacy's "titles drawn last" ordering to a grid where
    // any cell may be marked as title, not just row/column 0.
    void DocraftLoomRenderingProcessor::draw_table_content(nodes::DocraftLoomTable& table)
    {
        for (int pass = 0; pass < 2; ++pass)
        {
            const bool draw_titles = pass == 1;
            for (int r = 0; r < table.row_count(); ++r)
            {
                for (int c = 0; c < table.column_count(); ++c)
                {
                    auto cell = table.cell(r, c);
                    if (cell->is_title() == draw_titles)
                    {
                        cell->accept(*this);
                    }
                }
            }
        }
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomTable* table)
    {
        if (!table || !should_render(*table) || table->row_count() == 0 || table->column_count() == 0)
        {
            return;
        }
        draw_table_default_backgrounds(*table);
        draw_table_borders_and_dividers(*table);
        draw_table_content(*table);
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomPageNumber* node)
    {
        if (!node || !should_render(*node))
            return;
        // The only aspect DocraftLoomText's own visit() can't already handle: Measure
        // reserved space/wrap_width using the placeholder text ("99999", see the class
        // doc), so the real string is substituted here before delegating -- alignment,
        // underline/strikeout and the ascent-based baseline all then come from the
        // shared Text paint path for free.
        std::string display = node->format();
        const auto replace_all = [&display](const std::string& token, const std::string& value) {
            std::size_t pos = 0;
            while ((pos = display.find(token, pos)) != std::string::npos)
            {
                display.replace(pos, token.size(), value);
                pos += value.size();
            }
        };
        replace_all("{page}", std::to_string(current_page_index_ + 1));
        replace_all("{total}", std::to_string(total_page_count_));
        node->set_text(display);
        if (node->wrap_width() > 0.0F)
        {
            node->set_wrapped_lines({display});
        }
        visit(static_cast<docraft::loom::nodes::DocraftLoomText*>(node));
    }

    void DocraftLoomRenderingProcessor::visit(docraft::loom::nodes::DocraftLoomNewPage*)
    {
        // A forced page break carries no visible content -- see
        // DocraftLoomPaginationProcessor::paginate_body() for the actual break logic.
    }
} // docraft
