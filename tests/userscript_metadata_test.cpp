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
#include <algorithm>

#include <catch2/catch_test_macros.hpp>

#include <selain/userscript/metadata.hpp>
#include <selain/userscript/prelude.hpp>

using selain::userscript::Grant;
using selain::userscript::RunAt;
using selain::userscript::build_injection_source;
using selain::userscript::convert_include_pattern;
using selain::userscript::convert_match_pattern;
using selain::userscript::make_script_id;
using selain::userscript::parse;

TEST_CASE("convert_match_pattern", "[userscript::metadata]")
{
  REQUIRE(convert_match_pattern("https://example.com/*") == "https://example.com/*");
  REQUIRE(convert_match_pattern("*://*.example.com/*") == "*://*.example.com/*");
  REQUIRE(convert_match_pattern("<all_urls>") == "*://*/*");
  REQUIRE(convert_match_pattern("*") == "*://*/*");
  REQUIRE_FALSE(convert_match_pattern("example.com/*").has_value());
  REQUIRE_FALSE(convert_match_pattern("").has_value());
}

TEST_CASE("convert_include_pattern", "[userscript::metadata]")
{
  REQUIRE(convert_include_pattern("https://example.com/*") == "https://example.com/*");
  REQUIRE(convert_include_pattern("*://*.example.com/*") == "*://*.example.com/*");
  REQUIRE(convert_include_pattern("*") == "*://*/*");
  REQUIRE_FALSE(convert_include_pattern("/^https:\\/\\/example\\.com\\//").has_value());
  REQUIRE_FALSE(convert_include_pattern("*.example.com/*").has_value());
}

TEST_CASE("parse full userscript metadata", "[userscript::metadata]")
{
  constexpr auto source = R"(// ==UserScript==
// @name Example Script
// @match https://example.com/*
// @include *://*.example.org/*
// @exclude https://example.com/admin/*
// @run-at document-start
// @noframes
// ==/UserScript==
console.log('hi');
)";

  const auto parsed = parse(source);

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->name == "Example Script");
  REQUIRE(parsed->allow_list.size() == 2);
  REQUIRE(parsed->allow_list[0] == "https://example.com/*");
  REQUIRE(parsed->allow_list[1] == "*://*.example.org/*");
  REQUIRE(parsed->block_list == std::vector<std::string>{"https://example.com/admin/*"});
  REQUIRE(parsed->run_at == RunAt::DocumentStart);
  REQUIRE(parsed->noframes);
  REQUIRE(parsed->is_installable());
  REQUIRE(parsed->source.find("==UserScript==") == std::string::npos);
  REQUIRE(parsed->source.find("console.log('hi');") != std::string::npos);
}

TEST_CASE("parse document-idle", "[userscript::metadata]")
{
  constexpr auto source = R"(// ==UserScript==
// @name Idle
// @match https://a.test/*
// @run-at document-idle
// ==/UserScript==
)";

  const auto parsed = parse(source);

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->run_at == RunAt::DocumentIdle);
  REQUIRE(parsed->grant_none);
}

TEST_CASE("parse rejects missing include patterns", "[userscript::metadata]")
{
  constexpr auto source = R"(// ==UserScript==
// @name No Patterns
// ==/UserScript==
1;
)";

  const auto parsed = parse(source);

  REQUIRE(parsed.has_value());
  REQUIRE_FALSE(parsed->is_installable());
  REQUIRE_FALSE(parsed->warnings.empty());
}

TEST_CASE("parse warns on regex include", "[userscript::metadata]")
{
  constexpr auto source = R"(// ==UserScript==
// @name Regex
// @include /^https:\/\/example\.com\//
// @match https://ok.test/*
// ==/UserScript==
)";

  const auto parsed = parse(source);

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->is_installable());
  REQUIRE(parsed->allow_list == std::vector<std::string>{"https://ok.test/*"});
  REQUIRE(
    std::any_of(
      parsed->warnings.begin(),
      parsed->warnings.end(),
      [](const std::string& warning) {
        return warning.find("regex") != std::string::npos;
      }
    )
  );
}

TEST_CASE("parse returns nullopt without metadata block", "[userscript::metadata]")
{
  REQUIRE_FALSE(parse("console.log(1);").has_value());
}

TEST_CASE("parse grants and metadata fields", "[userscript::metadata]")
{
  constexpr auto source = R"(// ==UserScript==
// @name Counter
// @namespace https://example.com/ns
// @description Counts visits
// @version 1.2.3
// @author Ada
// @homepageURL https://example.com
// @supportURL https://example.com/support
// @match https://example.com/*
// @grant GM_getValue
// @grant GM.getValue
// @grant GM.setValue
// @require https://cdn.example/lib.js
// @resource logo https://cdn.example/logo.png
// @connect .example.com
// @connect *
// ==/UserScript==
count();
)";

  const auto parsed = parse(source);

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->script_namespace == "https://example.com/ns");
  REQUIRE(parsed->description == "Counts visits");
  REQUIRE(parsed->version == "1.2.3");
  REQUIRE(parsed->author == "Ada");
  REQUIRE(parsed->homepage == "https://example.com");
  REQUIRE(parsed->support_url == "https://example.com/support");
  REQUIRE(parsed->require_urls == std::vector<std::string>{"https://cdn.example/lib.js"});
  REQUIRE(parsed->resources.size() == 1);
  REQUIRE(parsed->resources[0].name == "logo");
  REQUIRE(parsed->resources[0].url == "https://cdn.example/logo.png");
  REQUIRE(parsed->connect.size() == 2);
  REQUIRE(parsed->is_sandboxed());
  REQUIRE(parsed->has_grant(Grant::GetValue));
  REQUIRE(parsed->has_grant(Grant::SetValue));
  REQUIRE_FALSE(parsed->has_grant(Grant::ListValues));
  REQUIRE(parsed->grants.size() == 2);
  REQUIRE(parsed->script_meta_str.find("@name Counter") != std::string::npos);
  REQUIRE(parsed->script_meta_str.find("==UserScript==") != std::string::npos);
}

TEST_CASE("grant none overrides other grants", "[userscript::metadata]")
{
  constexpr auto source = R"(// ==UserScript==
// @name Mixed
// @match https://example.com/*
// @grant GM.getValue
// @grant none
// ==/UserScript==
1;
)";

  const auto parsed = parse(source);

  REQUIRE(parsed.has_value());
  REQUIRE(parsed->grant_none);
  REQUIRE(parsed->grants.empty());
  REQUIRE(parsed->grant_names == std::vector<std::string>{"none"});
  REQUIRE(
    std::any_of(
      parsed->warnings.begin(),
      parsed->warnings.end(),
      [](const std::string& warning) {
        return warning.find("overrides") != std::string::npos;
      }
    )
  );
}

TEST_CASE("make_script_id is stable", "[userscript::metadata]")
{
  const auto first = make_script_id("/tmp/a.js", "ns", "Name");
  const auto second = make_script_id("/tmp/a.js", "ns", "Name");
  const auto renamed = make_script_id("/tmp/a.js", "ns", "Other");

  REQUIRE(first.size() == 64);
  REQUIRE(first == second);
  REQUIRE(first != renamed);
}

TEST_CASE("sandboxed prelude exposes only granted APIs", "[userscript::prelude]")
{
  constexpr auto source = R"(// ==UserScript==
// @name Granted
// @match https://example.com/*
// @grant GM.getValue
// @run-at document-idle
// ==/UserScript==
USER_BODY
)";
  const auto parsed = parse(source);
  const auto id = make_script_id("/tmp/granted.js", "", "Granted");
  const auto injected = build_injection_source(
    *parsed,
    id,
    "0.13",
    { "REQUIRE_MARKER\n" },
    {}
  );

  REQUIRE(injected.find("scriptHandler") != std::string::npos);
  REQUIRE(injected.find("Selain") != std::string::npos);
  REQUIRE(injected.find("GM.getValue") != std::string::npos);
  REQUIRE(injected.find("GM_getValue") != std::string::npos);
  REQUIRE(injected.find("unsafeWindow") != std::string::npos);
  REQUIRE(injected.find("GM.setValue") == std::string::npos);
  REQUIRE(injected.find("GM.xmlHttpRequest") == std::string::npos);
  REQUIRE(injected.find("__selainRunUserScript") != std::string::npos);
  REQUIRE(injected.find("REQUIRE_MARKER") < injected.find("USER_BODY"));
  REQUIRE(injected.find("GM.getValue") < injected.find("REQUIRE_MARKER"));
}

TEST_CASE("page world scripts stay unwrapped", "[userscript::prelude]")
{
  constexpr auto source = R"(// ==UserScript==
// @name Plain
// @match https://example.com/*
// ==/UserScript==
plain();
)";
  const auto parsed = parse(source);
  const auto injected = build_injection_source(
    *parsed,
    "ignored",
    "0.13",
    { "library();\n" },
    {}
  );

  REQUIRE(injected == "library();\nplain();\n");
  REQUIRE(injected.find("__selainCall") == std::string::npos);
}
