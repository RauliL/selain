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
#include <string>
#include <unistd.h>

#include <catch2/catch_test_macros.hpp>

#include <selain/userscript/connect.hpp>
#include <selain/userscript/gm-store.hpp>
#include <selain/userscript/metadata.hpp>

using selain::userscript::GmValueStore;
using selain::userscript::connect_allowed;
using selain::userscript::make_script_id;

namespace
{
  std::filesystem::path
  temporary_root()
  {
    return std::filesystem::temp_directory_path() /
      ("selain-gm-store-" + std::to_string(static_cast<long>(getpid())));
  }
}

TEST_CASE("connect patterns", "[userscript::connect]")
{
  REQUIRE_FALSE(connect_allowed({}, "https://a.test/x", "https://a.test/"));
  REQUIRE(connect_allowed({ "*" }, "https://a.test/x", ""));
  REQUIRE_FALSE(connect_allowed({ "*" }, "file:///etc/passwd", ""));
  REQUIRE(connect_allowed(
    { "example.com" },
    "https://example.com/a",
    ""
  ));
  REQUIRE_FALSE(connect_allowed(
    { "example.com" },
    "https://www.example.com/",
    ""
  ));
  REQUIRE(connect_allowed(
    { ".example.com" },
    "https://www.example.com/",
    ""
  ));
  REQUIRE(connect_allowed(
    { ".example.com" },
    "https://example.com/",
    ""
  ));
  REQUIRE(connect_allowed(
    { "*.example.com" },
    "https://a.b.example.com/x",
    ""
  ));
  REQUIRE_FALSE(connect_allowed(
    { ".example.com" },
    "https://notexample.com/",
    ""
  ));
  REQUIRE(connect_allowed(
    { "self" },
    "https://page.test/a",
    "https://page.test/b"
  ));
  REQUIRE_FALSE(connect_allowed(
    { "self" },
    "https://other.test/",
    "https://page.test/"
  ));
  REQUIRE(connect_allowed({ "localhost" }, "http://127.0.0.1:9/", ""));
  REQUIRE(connect_allowed({ "localhost" }, "http://localhost/", ""));
  REQUIRE(connect_allowed({ "Example.COM" }, "https://example.com/a", ""));
}

TEST_CASE("value store isolates scripts and persists", "[userscript::store]")
{
  const auto root = temporary_root();
  const auto first = make_script_id("/tmp/one.js", "ns", "One");
  const auto second = make_script_id("/tmp/two.js", "ns", "Two");

  std::filesystem::remove_all(root);
  {
    GmValueStore store(root);

    REQUIRE(store.set(first, "visits", 2));
    REQUIRE(store.set(first, "name", "ada"));
    REQUIRE(store.set(first, "payload", inja::json{ { "ok", true } }));
    REQUIRE(store.set(second, "visits", 9));
    REQUIRE_FALSE(store.set("../etc", "x", 1));
    REQUIRE_FALSE(store.get(first, "missing").has_value());
    REQUIRE(*store.get(first, "visits") == 2);
    REQUIRE(*store.get(first, "name") == "ada");
    REQUIRE(store.list(first) == std::vector<std::string>{ "name", "payload", "visits" });
    REQUIRE(store.list(second) == std::vector<std::string>{ "visits" });
    REQUIRE(store.erase(first, "name"));
    REQUIRE_FALSE(store.get(first, "name").has_value());
  }
  {
    GmValueStore store(root);
    const auto payload = store.get(first, "payload");

    REQUIRE(payload.has_value());
    REQUIRE((*payload)["ok"] == true);
    REQUIRE(*store.get(second, "visits") == 9);
    REQUIRE(store.clear_script(first));
    REQUIRE_FALSE(store.has_values(first));
    REQUIRE(store.has_values(second));
    store.clear_all();
    REQUIRE_FALSE(store.has_values(second));
  }
  std::filesystem::remove_all(root);
}
