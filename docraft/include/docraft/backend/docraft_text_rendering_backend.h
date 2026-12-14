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

#pragma once

#include "docraft/docraft_lib.h"
#include <string>
#include <vector>

namespace docraft::backend {
    /**
     * @brief Interface for text rendering backends used by Docraft.
     */
    class DOCRAFT_LIB IDocraftTextRenderingBackend
    {
    public:
        /**
         * @brief Virtual destructor.
         */
        virtual ~IDocraftTextRenderingBackend() = default;

        /**
         * @brief Initializes the text rendering context. Must be called before any text drawing operations.
         */
        virtual void begin_text() const = 0;

        /**
         * @brief Finalizes the text rendering context. Must be called after all text drawing operations are completed.
         */
        virtual void end_text() const = 0;

        /**
         * @brief Draws the specified text at the given coordinates on the PDF page.
         * @param text The text to be drawn.
         * @param x The x-coordinate where the text should start.
         * @param y The y-coordinate where the text should start.
         */
        virtual void draw_text(const std::string& text, float x, float y) const = 0;

        /**
         * @brief Sets the fill color used for subsequent text drawing.
         * @param r Red component in [0,1].
         * @param g Green component in [0,1].
         * @param b Blue component in [0,1].
         */
        virtual void set_text_color(float r, float g, float b) const = 0;

        /**
         * @brief Draws the specified text using a custom transformation matrix.
         * @param text The text to be drawn.
         * @param scale_x The horizontal scaling factor.
         * @param skew_x The horizontal skewing factor.(skew=tan(angle),represents the tangent of the skew angle)
         * @param skew_y The vertical skewing factor.(skew=tan(angle),represents the tangent of the skew angle)
         * @param scale_y The vertical scaling factor.
         * @param translate_x The horizontal translation (movement) in points.
         * @param translate_y The vertical translation (movement) in points.
         */
        virtual void draw_text_matrix(
            const std::string& text,
            float scale_x,
            float skew_x,
            float skew_y,
            float scale_y,
            float translate_x,
            float translate_y) const = 0;

        /**
         * @brief Sets the active font and size for subsequent text drawing on the current page.
         * @param font_name Backend-registered font name (from IDocraftFontBackend).
         * @param font_size Font size in points.
         */
        virtual void set_font(const std::string& font_name, float font_size) const = 0;

        /**
         * @brief Measures the width of the specified text using the given font.
         * @param text The text to be measured.
         * @param font_name Backend-registered font name (from IDocraftFontBackend).
         * @param font_size Font size in points.
         * @return The width of the text in points.
         */
        virtual float measure_text_width(const std::string& text, const std::string& font_name, float font_size) const =
        0;

        /**
         * @brief Measures the line height (ascent − descent) for the given font.
         * @param font_name Backend-registered font name.
         * @param font_size Font size in points.
         * @return Line height in points.
         */
        virtual float measure_text_height(const std::string& font_name, float font_size) const = 0;

        /**
         * @brief Measures the ascent (distance from the baseline to the top of the line box) for the given font.
         * @param font_name Backend-registered font name.
         * @param font_size Font size in points.
         * @return Ascent in points.
         */
        virtual float measure_text_ascent(const std::string& font_name, float font_size) const = 0;
        virtual float measure_text_descent(const std::string& font_name, float font_size) const = 0;

        /**
         * @brief Font family names registered for this document (aliases), used to resolve
         * family + bold/italic style into a concrete variant. Default: none.
         */
        virtual std::vector<std::string> registered_font_names() const { return {}; }
    };
} // docraft::backend
