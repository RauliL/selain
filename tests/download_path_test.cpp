/*
 * Copyright (c) 2026, Rauli Laine
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#include <filesystem>
#include <fstream>

#include <catch2/catch_test_macros.hpp>
#include <glibmm.h>

#include <selain/core/download-path.hpp>

using selain::download::expand_user_path;
using selain::download::format_bytes;
using selain::download::resolve_destination;
using selain::download::sanitize_filename;
using selain::download::unique_path;

TEST_CASE("sanitize_filename strips paths and empty names", "[download]")
{
  REQUIRE(sanitize_filename("report.pdf") == "report.pdf");
  REQUIRE(sanitize_filename("../etc/passwd") == "passwd");
  REQUIRE(sanitize_filename("foo/bar\\baz.txt") == "baz.txt");
  REQUIRE(sanitize_filename("") == "download");
  REQUIRE(sanitize_filename("..") == "download");
  REQUIRE(sanitize_filename("a\nb.txt") == "a_b.txt");
}

TEST_CASE("expand_user_path expands home", "[download]")
{
  const auto home = std::filesystem::path(Glib::get_home_dir());

  REQUIRE(expand_user_path("~") == home);
  REQUIRE(expand_user_path("~/Downloads/a.bin") == home / "Downloads" / "a.bin");
  REQUIRE(expand_user_path("/tmp/file") == std::filesystem::path("/tmp/file"));
}

TEST_CASE("unique_path appends a counter when the file exists", "[download]")
{
  const auto dir = std::filesystem::temp_directory_path() /
    "selain-download-path-test";
  std::filesystem::create_directories(dir);
  const auto original = dir / "file.txt";
  {
    std::ofstream out(original);
    out << "x";
  }

  const auto unique = unique_path(original);

  REQUIRE(unique == dir / "file (1).txt");
  std::filesystem::remove_all(dir);
}

TEST_CASE("resolve_destination uses directory and default folder", "[download]")
{
  const auto dir = std::filesystem::temp_directory_path() /
    "selain-download-resolve-test";
  std::filesystem::create_directories(dir);

  const auto from_dir = resolve_destination(dir.string(), "notes.txt", dir);
  REQUIRE(from_dir);
  REQUIRE(*from_dir == dir / "notes.txt");

  const auto relative = resolve_destination("out.bin", "ignored.bin", dir);
  REQUIRE(relative);
  REQUIRE(*relative == dir / "out.bin");

  REQUIRE_FALSE(resolve_destination("   ", "a.bin", dir));
  std::filesystem::remove_all(dir);
}

TEST_CASE("format_bytes uses binary units", "[download]")
{
  REQUIRE(format_bytes(512) == "512 B");
  REQUIRE(format_bytes(2048) == "2.0 KiB");
}
