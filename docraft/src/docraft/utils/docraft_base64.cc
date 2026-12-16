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

#include "docraft/utils/docraft_base64.h"

#include <array>
#include <cstddef>
#include <stdexcept>

#include "docraft/exception/docraft_exceptions.h"

namespace docraft::utils {
    namespace {
        constexpr std::byte kInvalid{0xFF};

        // Build a lookup table for decoding base64 characters. Non-base64 characters are marked as kInvalid.
        constexpr std::array<std::byte, 256> build_decode_table() {
            std::array<std::byte, 256> table{};
            table.fill(kInvalid);//mark all as invalid by default
            for (unsigned char c = 'A'; c <= 'Z'; ++c) {//A-Z maps to 0-25
                table[c] = static_cast<std::byte>(c - 'A');
            }
            for (unsigned char c = 'a'; c <= 'z'; ++c) {//a-z maps to 26-51
                table[c] = static_cast<std::byte>(c - 'a' + 26);
            }
            for (unsigned char c = '0'; c <= '9'; ++c) {//0-9 maps to 52-61
                table[c] = static_cast<std::byte>(c - '0' + 52);
            }
            table[static_cast<unsigned char>('+')] = std::byte{62};//+ maps to 62
            table[static_cast<unsigned char>('/')] = std::byte{63};// / maps to 63
            return table;
        }

        constexpr auto kDecodeTable = build_decode_table();//global constant lookup table for decoding base64 characters

        constexpr bool is_base64_whitespace(char ch) {
            return ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t';
        }

        // Maps one base64 data character to its 6-bit value, rejecting anything outside the alphabet.
        std::byte decode_symbol(char ch) {
            const std::byte value = kDecodeTable[static_cast<unsigned char>(ch)];
            if (value == kInvalid) {
                throw docraft::exception::InvalidInputException("Invalid base64 character.");
            }
            return value;
        }

        // Appends the bytes encoded by a complete quartet; each padding symbol drops one output byte.
        void append_quartet(std::vector<unsigned char>& out, const std::array<std::byte, 4>& quartet,
                            std::size_t padding) {
            out.push_back(std::to_integer<unsigned char>((quartet[0] << 2) | (quartet[1] >> 4)));
            if (padding < 2) {
                out.push_back(std::to_integer<unsigned char>((quartet[1] << 4) | (quartet[2] >> 2)));
            }
            if (padding == 0) {
                out.push_back(std::to_integer<unsigned char>((quartet[2] << 6) | quartet[3]));
            }
        }
    } // namespace

    // Decodes base64 into bytes. Ignores whitespace and enforces valid padding/length.
    std::vector<unsigned char> decode_base64(std::string_view input) {
        std::vector<unsigned char> out;
        out.reserve((input.size() * 3) / 4);//base64 encodes 3 bytes into 4 characters,
        //so the output will be at most 3/4 the size of the input (ignoring whitespace and padding)

        std::array<std::byte, 4> quartet{};//the 6-bit values of the current base64 quartet
        std::size_t quartet_len = 0;//number of symbols (data or padding) currently in the quartet
        std::size_t padding = 0;//number of padding characters encountered in the current quartet
        bool finished = false;//true once a padded (final) quartet has been completed

        for (const char ch : input) {
            if (is_base64_whitespace(ch)) {
                continue;
            }
            if (finished) {//a padded quartet is always the last one, nothing may follow it
                throw docraft::exception::InvalidInputException("Invalid base64: data after final padding.");
            }
            if (ch == '=') {
                if (quartet_len < 2) {//padding is only valid in the last two positions of a quartet
                    throw docraft::exception::InvalidInputException("Invalid base64: misplaced padding.");
                }
                ++padding;
                quartet[quartet_len++] = std::byte{0};//treated as zero for decoding; the padding count drives the output
            } else if (padding != 0) {//data symbols cannot follow padding inside a quartet
                throw docraft::exception::InvalidInputException("Invalid base64: data after padding.");
            } else {
                quartet[quartet_len++] = decode_symbol(ch);
            }
            if (quartet_len == 4) {//a full quartet is decoded into up to 3 bytes
                append_quartet(out, quartet, padding);
                finished = padding != 0;
                quartet_len = 0;
                padding = 0;
            }
        }

        // Any trailing, incomplete quartet indicates invalid base64 length.
        if (quartet_len != 0) {
            throw docraft::exception::InvalidInputException("Invalid base64 length.");
        }

        return out;
    }
} // namespace docraft::utils
