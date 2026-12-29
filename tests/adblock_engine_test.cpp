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
#include <vector>

#include <catch2/catch_test_macros.hpp>
#include <inja/json.hpp>

#include <selain/adblock/easylist.hpp>
#include <selain/adblock/engine.hpp>

using selain::adblock::Engine;
using selain::adblock::FilterList;
using selain::adblock::ListFormat;
using selain::adblock::looks_like_content_blocker_json;
using selain::adblock::looks_like_hosts_list;

namespace
{
  Engine
  engine_from(std::string text, ListFormat format = ListFormat::standard)
  {
    FilterList list;
    list.text = std::move(text);
    list.format = format;
    return Engine::from_lists({list});
  }
}

TEST_CASE("network rule blocks a matching third-party script")
{
  auto engine = engine_from("||ads.example^\n");

  REQUIRE(engine.valid());
  REQUIRE(engine.should_block(
    "https://ads.example/banner.js",
    "https://news.example/story",
    "script",
    "GET"
  ));
  REQUIRE_FALSE(engine.should_block(
    "https://cdn.news.example/app.js",
    "https://news.example/story",
    "script",
    "GET"
  ));
}

TEST_CASE("exception rule overrides a matching block")
{
  auto engine = engine_from(
    "||ads.example^\n"
    "@@||ads.example/allowed.js\n"
  );

  REQUIRE(engine.should_block(
    "https://ads.example/banner.js",
    "https://news.example/story",
    "script",
    "GET"
  ));
  REQUIRE_FALSE(engine.should_block(
    "https://ads.example/allowed.js",
    "https://news.example/story",
    "script",
    "GET"
  ));
}

TEST_CASE("third-party option does not block first-party requests")
{
  auto engine = engine_from("||tracker.example^$third-party\n");

  REQUIRE(engine.should_block(
    "https://tracker.example/pixel",
    "https://news.example/story",
    "image",
    "GET"
  ));
  REQUIRE_FALSE(engine.should_block(
    "https://tracker.example/pixel",
    "https://tracker.example/home",
    "image",
    "GET"
  ));
}

TEST_CASE("hosts list blocks the named host")
{
  auto engine = engine_from(
    "0.0.0.0 ads.example\n",
    ListFormat::hosts
  );

  REQUIRE(engine.should_block(
    "https://ads.example/banner.js",
    "https://news.example/story",
    "script",
    "GET"
  ));
}

TEST_CASE("cosmetic query returns a URL-specific hide selector")
{
  auto engine = engine_from("example.com##.ad-banner\n");
  const auto resources = inja::json::parse(
    engine.cosmetic_resources("https://example.com/page")
  );

  REQUIRE(resources.contains("hide_selectors"));
  bool found = false;
  for (const auto& selector : resources["hide_selectors"])
  {
    if (selector == ".ad-banner")
    {
      found = true;
    }
  }
  REQUIRE(found);
}

TEST_CASE("serialize and deserialize keep network blocking")
{
  auto engine = engine_from("||ads.example^\n");
  const auto bytes = engine.serialize();
  REQUIRE_FALSE(bytes.empty());

  auto restored = Engine::deserialize(bytes);
  REQUIRE(restored.valid());
  REQUIRE(restored.should_block(
    "https://ads.example/banner.js",
    "https://news.example/story",
    "script",
    "GET"
  ));
}

TEST_CASE("list format detectors distinguish JSON, hosts, and EasyList")
{
  REQUIRE(looks_like_content_blocker_json("[]"));
  REQUIRE(looks_like_content_blocker_json("[{\"trigger\":{}}]"));
  REQUIRE_FALSE(looks_like_content_blocker_json("[Adblock Plus 2.0]\n||ads.example^\n"));
  REQUIRE(looks_like_hosts_list("# comment\n0.0.0.0 ads.example\n127.0.0.1 tracker.example\n"));
  REQUIRE_FALSE(looks_like_hosts_list("[Adblock Plus 2.0]\n||ads.example^\n"));
  REQUIRE_FALSE(looks_like_hosts_list(
    "||127.0.0.1^*/ads.js\n"
    "127.0.0.1##.ad-banner\n"
  ));
}

TEST_CASE("generic class hide is returned after a class scan")
{
  auto engine = engine_from("##.ad-banner\n");
  const auto selectors = inja::json::parse(
    engine.hidden_class_id_selectors({"ad-banner"}, {}, {})
  );

  REQUIRE(selectors.is_array());
  bool found = false;
  for (const auto& selector : selectors)
  {
    if (selector == ".ad-banner")
    {
      found = true;
    }
  }
  REQUIRE(found);
}
