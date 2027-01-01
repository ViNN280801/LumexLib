/*
 * MIT License
 *
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#ifndef LUMEX_BENCHMARKS_PROTOCOL_DECODE_READING_HPP
#define LUMEX_BENCHMARKS_PROTOCOL_DECODE_READING_HPP

#include <cstdint>
#include <vector>

#include "lumex/core/protocol/LumexProtocol"

namespace bench
{
namespace field = lumex::core::protocol::field;
namespace layout = lumex::core::protocol::layout;

LUMEX_PROTOCOL_LAYOUT (reading_t, (u32_le_<>, u16_be_<>), (ticks, level));

inline layout::decode_result_t<field::layout_value_t<reading_t>>
decode_reading (std::vector<std::uint8_t> const &input)
{
  return layout::decode<layout::binary_layout<>, reading_t> (
      layout::bytes_view_t (input.data (), input.size ()));
}
} // namespace bench

#endif
