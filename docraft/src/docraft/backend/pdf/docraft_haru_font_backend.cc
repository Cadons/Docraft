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

#include "docraft/backend/pdf/docraft_haru_font_backend.h"

#include "docraft/utils/docraft_file_utils.h"

#include <stdexcept>
#include <vector>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <cstdlib>
#include <unistd.h>
#endif

#include <hpdf.h>

namespace docraft::backend::pdf {
    using exception::BackendStateException;

    DocraftHaruFontBackend::DocraftHaruFontBackend(const std::shared_ptr<DocraftHaruSharedState> &state)
        : state_(state) {
    }

    const char *DocraftHaruFontBackend::register_ttf_font_from_file(const std::string &path,
                                                                    bool embed) const {
        auto *const pdf = state_ ? state_->pdf : nullptr;
        if (!pdf) {
            return nullptr;
        }
        const char *result = HPDF_LoadTTFontFromFile(pdf,
                                                     path.c_str(),
                                                     embed ? HPDF_TRUE : HPDF_FALSE);
        if (!result) {
            HPDF_ResetError(pdf);
        }
        return result;
    }

    const char *DocraftHaruFontBackend::register_ttf_font_from_memory(const unsigned char *data,
                                                                       std::size_t size,
                                                                       bool embed) const {
        auto *const pdf = state_ ? state_->pdf : nullptr;
        if (!pdf || !data || size == 0) {
            return nullptr;
        }

        // HPDF_LoadTTFontFromMemory doesn't exist in the libharu version vcpkg
        // distributes (only Homebrew's is new enough) -- write to a temp file and go
        // through HPDF_LoadTTFontFromFile instead, so this works against any libharu
        // version. libharu copies the font bytes into its own internal structures at
        // load time, so the temp file can be removed right after the call.
        const auto tmp_path = docraft::utils::DocraftFileUtils::write_temp_file(data, size);
        if (!tmp_path) {
            return nullptr;
        }

        const char *result = HPDF_LoadTTFontFromFile(pdf,
                                                      tmp_path->string().c_str(),
                                                      embed ? HPDF_TRUE : HPDF_FALSE);
        docraft::utils::DocraftFileUtils::remove_file(*tmp_path);
        if (!result) {
            HPDF_ResetError(pdf);
        }
        return result;
    }

    void DocraftHaruFontBackend::register_font_alias(const std::string &alias,
                                                     const std::string &target_name) {
        if (state_) {
            state_->font_aliases[alias] = target_name;
        }
    }

    std::string DocraftHaruFontBackend::resolve_font_alias(const std::string &name) const {
        if (!state_) {
            return name;
        }
        const auto it = state_->font_aliases.find(name);
        return it != state_->font_aliases.end() ? it->second : name;
    }

    std::vector<std::string> DocraftHaruFontBackend::font_alias_names() const {
        std::vector<std::string> names;
        if (state_) {
            names.reserve(state_->font_aliases.size());
            for (const auto &pair : state_->font_aliases) {
                names.push_back(pair.first);
            }
        }
        return names;
    }

    bool DocraftHaruFontBackend::can_use_font(const std::string &internal_name,
                                              const char *encoder) const {
        auto *const pdf = state_ ? state_->pdf : nullptr;
        if (!pdf) {
            return false;
        }
        HPDF_Font font = HPDF_GetFont(pdf, internal_name.c_str(), encoder);
        if (!font || HPDF_GetError(pdf) != HPDF_OK) {
            HPDF_ResetError(pdf);
            return false;
        }
        return true;
    }

    void DocraftHaruFontBackend::set_font(const std::string &internal_name,
                                          float size,
                                          const char *encoder) const {
        auto *const pdf = state_ ? state_->pdf : nullptr;
        if (!pdf) {
            throw BackendStateException("Haru document is not initialized");
        }
        HPDF_Font font = HPDF_GetFont(pdf, internal_name.c_str(), encoder);
        if (!font) {
            throw BackendStateException("Failed to resolve font: " + internal_name);
        }
        const auto *provider = state_->ensure_page_provider();
        HPDF_Page_SetFontAndSize(provider->current_page(), font, size);
    }
} // namespace docraft::backend::pdf
