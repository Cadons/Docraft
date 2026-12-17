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
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace docraft::utils {
    /**
     * @brief Raw font data container.
     */
    struct DocraftFontData
    {
        const unsigned char* data;
        size_t size;
    };

    /**
     * @brief Singleton registry for in-memory and file-based font bytes.
     *
     * Stores raw font data so backends can register fonts without re-reading files.
     * It holds only font bytes; name aliases are per document (see
     * IDocraftFontBackend::register_font_alias()). All members are thread-safe. Note that
     * find_font() returns a pointer to an entry that stays valid for the process lifetime.
     */
    class DOCRAFT_LIB DocraftFontRegistry
    {
    public:
        /**
         * @brief Returns the singleton instance.
         * @return Reference to the registry singleton.
         */
        static DocraftFontRegistry& instance();

        /**
         * @brief Registers a font from memory.
         * @param name Font family or variant name.
         * @param data Raw font data.
         * @param size Size of the data in bytes.
         * @return true if the font was registered.
         */
        bool register_font(const std::string& name, const unsigned char* data, size_t size);
        /**
         * @brief Registers a font by loading it from a file path.
         * @param name Font family or variant name.
         * @param file_path Path to the font file.
         * @return true on success, false on failure.
         */
        bool register_font(const std::string& name, const std::string& file_path);

        /**
         * @brief Returns font data for a registered name, or nullptr if missing.
         * @param name Font family or variant name.
         * @return Pointer to font data, or nullptr if not found.
         */
        const DocraftFontData* find_font(const std::string& name) const;

        /**
         * @brief Returns the names of all registered fonts (raw bytes only).
         * @return Vector of font names.
         */
        std::vector<std::string> registered_font_names() const;

        /**
         * @brief Returns the names of fonts registered from raw bytes (e.g. bundled fonts
         * embedded at build time).
         * @return Vector of raw font names.
         */
        std::vector<std::string> raw_font_names() const;

    private:
        mutable std::mutex mutex_;
        std::unordered_map<std::string, DocraftFontData> registry_;
        // Owns the buffers of fonts registered from file paths; DocraftFontData::data points
        // into these for the lifetime of the registry (the process).
        std::vector<std::unique_ptr<unsigned char[]>> owned_buffers_;
        DocraftFontRegistry() = default;
    };
}
