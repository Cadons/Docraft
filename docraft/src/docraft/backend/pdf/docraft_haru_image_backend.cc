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

#include "docraft/backend/pdf/docraft_haru_image_backend.h"

#include <hpdf.h>

#include <string>
#include <utility>

#include "docraft/exception/docraft_exceptions.h"

namespace docraft::backend::pdf {
    namespace {
        // Builds a cache key for in-memory data. The key holds the full content, so equal keys
        // imply identical bytes (no hash-collision risk).
        std::string memory_key(const char *kind, const unsigned char *data, std::size_t size,
                               int pixel_width = 0, int pixel_height = 0) {
            std::string key = kind;
            key += ':';
            key += std::to_string(pixel_width);
            key += 'x';
            key += std::to_string(pixel_height);
            key += ':';
            key += std::to_string(size);
            key += ':';
            if (data && size > 0) {
                key.append(reinterpret_cast<const char *>(data), size);
            }
            return key;
        }

        std::string file_key(const char *kind, const std::string &path, int pixel_width = 0,
                             int pixel_height = 0) {
            return std::string(kind) + ':' + std::to_string(pixel_width) + 'x' +
                   std::to_string(pixel_height) + ':' + path;
        }

        // Returns the cached image for `key`, or loads it once with `loader` and caches it.
        // Returns nullptr (not cached) when loading fails.
        template<typename Loader>
        HPDF_Image get_or_load(DocraftHaruSharedState *state, std::string key, Loader &&loader) {
            if (!state) {
                return loader();
            }
            if (const auto it = state->image_cache.find(key); it != state->image_cache.end()) {
                return it->second;
            }
            HPDF_Image image = loader();
            if (image) {
                state->image_cache.emplace(std::move(key), image);
            }
            return image;
        }
    } // namespace

    DocraftHaruImageBackend::DocraftHaruImageBackend(const std::shared_ptr<DocraftHaruSharedState> &state)
        : state_(state) {
    }

    void DocraftHaruImageBackend::draw_png_image(const std::string &path,
                                                 float x,
                                                 float y,
                                                 float width,
                                                 float height) const {
        auto *image = get_or_load(state_.get(), file_key("png", path), [&] {
            return HPDF_LoadPngImageFromFile(state_ ? state_->pdf : nullptr, path.c_str());
        });
        if (!image) {
            throw docraft::exception::RenderingFailedException("Failed to load PNG image: " + path);
        }
        auto *provider = state_->ensure_page_provider();
        float px, py;
        provider->compute_coordinate_system(x, y + height, px, py);
        HPDF_Page_DrawImage(provider->current_page(), image, px, py, width, height);
    }

    void DocraftHaruImageBackend::draw_png_image_from_memory(const unsigned char *data,
                                                             std::size_t size,
                                                             float x,
                                                             float y,
                                                             float width,
                                                             float height) const {
        auto *image = get_or_load(state_.get(), memory_key("png", data, size), [&] {
            return HPDF_LoadPngImageFromMem(
                state_ ? state_->pdf : nullptr,
                reinterpret_cast<const HPDF_BYTE *>(data),
                static_cast<HPDF_UINT>(size));
        });
        if (!image) {
            throw docraft::exception::RenderingFailedException("Failed to load PNG image from memory");
        }
        auto *provider = state_->ensure_page_provider();
        float px, py;
        provider->compute_coordinate_system(x, y + height, px, py);
        HPDF_Page_DrawImage(provider->current_page(), image, px, py, width, height);
    }

    void DocraftHaruImageBackend::draw_jpeg_image(const std::string &path,
                                                  float x,
                                                  float y,
                                                  float width,
                                                  float height) const {
        auto *image = get_or_load(state_.get(), file_key("jpeg", path), [&] {
            return HPDF_LoadJpegImageFromFile(state_ ? state_->pdf : nullptr, path.c_str());
        });
        if (!image) {
            throw docraft::exception::RenderingFailedException("Failed to load JPEG image: " + path);
        }
        auto *provider = state_->ensure_page_provider();
        float px, py;
        provider->compute_coordinate_system(x, y + height, px, py);
        HPDF_Page_DrawImage(provider->current_page(), image, px, py, width, height);
    }

    void DocraftHaruImageBackend::draw_jpeg_image_from_memory(const unsigned char *data,
                                                              std::size_t size,
                                                              float x,
                                                              float y,
                                                              float width,
                                                              float height) const {
        auto *image = get_or_load(state_.get(), memory_key("jpeg", data, size), [&] {
            return HPDF_LoadJpegImageFromMem(
                state_ ? state_->pdf : nullptr,
                data,
                static_cast<HPDF_UINT>(size));
        });
        if (!image) {
            throw docraft::exception::RenderingFailedException("Failed to load JPEG image from memory");
        }
        auto *provider = state_->ensure_page_provider();
        float px, py;
        provider->compute_coordinate_system(x, y + height, px, py);
        HPDF_Page_DrawImage(provider->current_page(), image, px, py, width, height);
    }

    void DocraftHaruImageBackend::draw_raw_rgb_image(const std::string &path,
                                                     int pixel_width,
                                                     int pixel_height,
                                                     float x,
                                                     float y,
                                                     float width,
                                                     float height) const {
        auto *image = get_or_load(state_.get(), file_key("rawfile", path, pixel_width, pixel_height), [&] {
            return HPDF_LoadRawImageFromFile(
                state_ ? state_->pdf : nullptr,
                path.c_str(),
                static_cast<HPDF_UINT>(pixel_width),
                static_cast<HPDF_UINT>(pixel_height),
                HPDF_CS_DEVICE_RGB);
        });
        if (!image) {
            throw docraft::exception::RenderingFailedException("Failed to load raw RGB image: " + path);
        }
        auto *provider = state_->ensure_page_provider();
        float px, py;
        provider->compute_coordinate_system(x, y + height, px, py);
        HPDF_Page_DrawImage(provider->current_page(), image, px, py, width, height);
    }

    void DocraftHaruImageBackend::draw_raw_rgb_image_from_memory(const unsigned char *data,
                                                                 int pixel_width,
                                                                 int pixel_height,
                                                                 float x,
                                                                 float y,
                                                                 float width,
                                                                 float height) const {
        constexpr HPDF_UINT kBitsPerComponent = 8;
        const auto byte_count = static_cast<std::size_t>(pixel_width > 0 ? pixel_width : 0) *
                                static_cast<std::size_t>(pixel_height > 0 ? pixel_height : 0) * 3U;
        auto *image = get_or_load(state_.get(), memory_key("rawmem", data, byte_count, pixel_width, pixel_height), [&] {
            return HPDF_LoadRawImageFromMem(
                state_ ? state_->pdf : nullptr,
                data,
                static_cast<HPDF_UINT>(pixel_width),
                static_cast<HPDF_UINT>(pixel_height),
                HPDF_CS_DEVICE_RGB,
                kBitsPerComponent);
        });
        if (!image) {
            throw docraft::exception::RenderingFailedException("Failed to load raw RGB image from memory");
        }
        auto *provider = state_->ensure_page_provider();
        float px, py;
        provider->compute_coordinate_system(x, y + height, px, py);
        HPDF_Page_DrawImage(provider->current_page(), image, px, py, width, height);
    }
} // namespace docraft::backend::pdf
