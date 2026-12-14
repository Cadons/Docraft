/*
 * Copyright 2026 Matteo Cadoni (https://github.com/cadons)
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "docraft/craft/parser/docraft_parser.h"

#include "docraft/craft/parser/docraft_parser_helpers.h"
#include "docraft/exception/docraft_exceptions.h"

namespace docraft::craft::parser {
    std::any DocraftTextParser::parse(const pugi::xml_node& craft_language_source)
    {
        // Tag-agnostic: `<Text>`, `<Title>`, and `<Subtitle>` all share this parser
        // (registered per-tag in DocraftCraftLanguageParser) and produce the same
        // ParsedTextData shape -- their differing heading-like defaults (font
        // size/style/margin) live on DocraftLoomTitle/DocraftLoomSubtitle's own
        // constructors instead (see DocraftLoomTreeBuilder::build_title/build_subtitle),
        // not here, so this layer stays engine-agnostic (see docraft::craft's own docs).
        ParsedTextData data;

        data.text = craft_language_source.child_value();
        data.text = detail::trim_whitespace(data.text);
        if (auto font_size_attr = craft_language_source.attribute(elements::text::attribute::kFontSize.data())) {
            data.font_size = detail::parse_float_attribute(craft_language_source, elements::text::attribute::kFontSize, detail::NumberConstraint::kPositive);
        }
        if (auto font_name_attr = craft_language_source.attribute(elements::text::attribute::kFontName.data())) {
            data.font_name = font_name_attr.as_string();
        }
        if (auto color_attr = craft_language_source.attribute(basic::attribute::kColor.data())) {
            data.color = detail::get_color_attribute_raw(color_attr);
        }
        if (auto style_attr = craft_language_source.attribute(elements::text::attribute::kStyle.data())) {
            data.style = detail::parse_text_style(style_attr.as_string());
        }
        if (auto alignment_attr = craft_language_source.attribute(elements::text::attribute::kAlignment.data())) {
            data.alignment = detail::parse_text_alignment(alignment_attr.as_string());
        }
        if (auto underline_attr = craft_language_source.attribute(elements::text::attribute::kUnderline.data()))
        {
            data.underline = detail::parse_bool_attribute(craft_language_source, elements::text::attribute::kUnderline);
        }
        if (auto strikeout_attr = craft_language_source.attribute(elements::text::attribute::kStrikeout.data()))
        {
            data.strikeout = detail::parse_bool_attribute(craft_language_source, elements::text::attribute::kStrikeout);
        }

        return data;
    }

    std::vector<std::string_view> DocraftTextParser::accepted_attributes() const
    {
        return {
            elements::text::attribute::kFontSize,
            elements::text::attribute::kFontName,
            elements::text::attribute::kStyle,
            elements::text::attribute::kAlignment,
            elements::text::attribute::kUnderline,
            elements::text::attribute::kStrikeout,
            basic::attribute::kColor
        };
    }
} // namespace docraft::craft::parser
