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
#include <string>

#include <catch2/catch_test_macros.hpp>

#include <selain/format/json.hpp>
#include <selain/format/mime.hpp>

using selain::format::json::highlight;
using selain::format::json::is_mime_type;
using selain::format::json::pretty_print;

TEST_CASE("is_mime_type", "[format::json]")
{
  REQUIRE(is_mime_type("application/json"));
  REQUIRE(is_mime_type("Application/JSON"));
  REQUIRE(is_mime_type("application/json; charset=utf-8"));
  REQUIRE(is_mime_type(" text/json "));
  REQUIRE(is_mime_type("application/ld+json"));
  REQUIRE(is_mime_type("application/vnd.api+json; charset=UTF-8"));
  REQUIRE_FALSE(is_mime_type("text/plain"));
  REQUIRE_FALSE(is_mime_type("text/html"));
  REQUIRE_FALSE(is_mime_type("application/javascript"));
  REQUIRE_FALSE(is_mime_type("application/jsonp"));
  REQUIRE_FALSE(is_mime_type(""));
}

TEST_CASE("mime renderer lookup", "[format::mime]")
{
  const auto* json = selain::format::mime::find("application/json");

  REQUIRE(json != nullptr);
  REQUIRE(json->matches("application/ld+json"));
  REQUIRE_FALSE(json->matches("text/gemini"));

  const auto* gemtext = selain::format::mime::find("text/gemini");

  REQUIRE(gemtext != nullptr);
  REQUIRE(gemtext->matches("text/gemini; charset=utf-8"));
  REQUIRE(gemtext->matches(" Text/Gemini "));
  REQUIRE_FALSE(gemtext->matches("text/plain"));
  REQUIRE(selain::format::mime::find("text/html") == nullptr);
  REQUIRE(selain::format::mime::find("text/plain") == nullptr);
}

TEST_CASE("pretty_print", "[format::json]")
{
  const auto pretty = pretty_print("{\"z\":1,\"a\":{\"b\":[true,null,\"<x>\"]}}");

  REQUIRE(pretty.has_value());
  REQUIRE(*pretty ==
    "{\n"
    "  \"z\": 1,\n"
    "  \"a\": {\n"
    "    \"b\": [\n"
    "      true,\n"
    "      null,\n"
    "      \"<x>\"\n"
    "    ]\n"
    "  }\n"
    "}\n"
  );

  const auto with_bom = pretty_print("\xef\xbb\xbf{\"a\":1}");

  REQUIRE(with_bom.has_value());
  REQUIRE(*with_bom == "{\n  \"a\": 1\n}\n");

  REQUIRE_FALSE(pretty_print("").has_value());
  REQUIRE_FALSE(pretty_print("{not json").has_value());
  REQUIRE_FALSE(pretty_print("{\"a\":1} trailing").has_value());
}

TEST_CASE("highlight", "[format::json]")
{
  const auto pretty = pretty_print(
    "{\"z\":1,\"true\":\"yes\",\"a\":{\"b\":[true,null,\"<x>\"]}}"
  );

  REQUIRE(pretty.has_value());

  const auto html = highlight(*pretty);

  REQUIRE(html.find("<span class=\"key\">&quot;z&quot;</span>") != std::string::npos);
  REQUIRE(html.find("<span class=\"key\">&quot;true&quot;</span>") != std::string::npos);
  REQUIRE(html.find("<span class=\"number\">1</span>") != std::string::npos);
  REQUIRE(html.find("<span class=\"string\">&quot;yes&quot;</span>") != std::string::npos);
  REQUIRE(html.find("<span class=\"keyword\">true</span>") != std::string::npos);
  REQUIRE(html.find("<span class=\"keyword\">null</span>") != std::string::npos);
  REQUIRE(html.find("<span class=\"string\">&quot;&lt;x&gt;&quot;</span>") != std::string::npos);
  REQUIRE(html.find("<x>") == std::string::npos);

  const auto escaped = highlight("\"a\\\"b\"");

  REQUIRE(escaped == "<span class=\"string\">&quot;a\\&quot;b&quot;</span>");
}
