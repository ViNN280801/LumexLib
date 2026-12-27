/*
 * Copyright (c) 2026 Vladislav Semykin <vladislav.semykin@gmail.com>
 *
 *
 * SPDX-License-Identifier: MIT
 *
 * Permission is hereby granted, free of
 * charge, to any person obtaining a copy
 * of this software and associated
 * documentation files (the "Software"), to deal
 * in the Software without
 * restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 */

#ifndef LUMEX_TESTS_CORE_EXCEPTIONS_EXCEPTION_HPP
#define LUMEX_TESTS_CORE_EXCEPTIONS_EXCEPTION_HPP

#include <string>

#include <gtest/gtest.h>

// Fixture of the lumex_base_exception tests. The test sources of every
// standard (LumexException.cxx11.tests.cpp, .cxx17) add tests to the same
// GoogleTest suite, and every test of a suite must use one fixture class.

class LumexExceptionTest : public ::testing::Test
{
public:
  static void SetUpTestSuite ();
  static void TearDownTestSuite ();

protected:
  // Read only the text appended by this test.
  static void read_report (std::string const &message, std::string &appended);
};

#endif // !LUMEX_TESTS_CORE_EXCEPTIONS_EXCEPTION_HPP
