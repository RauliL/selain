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
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace selain::userscript
{
  enum class RunAt
  {
    DocumentStart,
    DocumentEnd,
    DocumentIdle,
  };

  /**
   * Privileged API named by @grant. Info and UnsafeWindow only select the
   * sandbox; they do not add a bridge method.
   */
  enum class Grant
  {
    GetValue,
    SetValue,
    DeleteValue,
    ListValues,
    XmlHttpRequest,
    GetResourceUrl,
    Notification,
    OpenInTab,
    RegisterMenuCommand,
    SetClipboard,
    Info,
    UnsafeWindow,
  };

  struct Resource
  {
    std::string name;
    std::string url;
  };

  /**
   * Parsed GreaseMonkey-style userscript after metadata processing.
   * Patterns in allow_list / block_list are WebKit URL patterns.
   */
  struct ParsedScript
  {
    std::string name;
    std::string script_namespace;
    std::string description;
    std::string version;
    std::string author;
    std::string homepage;
    std::string support_url;
    std::vector<std::string> allow_list;
    std::vector<std::string> block_list;
    /** @grant values as written, before none-wins resolution. */
    std::vector<std::string> grants_raw;
    std::vector<Grant> grants;
    /**
     * Names exposed in GM.info.script.grants. Canonical GM.* names, plus
     * any unrecognized grant strings. `none` when @grant none wins.
     */
    std::vector<std::string> grant_names;
    /** True when the script stays in the page world with no GM bridge. */
    bool grant_none = true;
    std::vector<std::string> require_urls;
    std::vector<Resource> resources;
    std::vector<std::string> connect;
    /** Metadata block including the ==UserScript== markers. */
    std::string script_meta_str;
    RunAt run_at = RunAt::DocumentEnd;
    bool noframes = false;
    /** Script source with the ==UserScript== block removed. */
    std::string source;
    std::vector<std::string> warnings;

    /**
     * True when the script has at least one usable @match/@include pattern.
     */
    bool is_installable() const
    {
      return !allow_list.empty();
    }

    /**
     * True when the script runs in an isolated world with GM.info.
     */
    bool is_sandboxed() const
    {
      return !grant_none;
    }

    bool has_grant(Grant grant) const;
  };

  std::string_view grant_name(Grant grant);

  /**
   * Maps a GM.* or legacy GM_* grant token to its canonical grant.
   * Returns nullopt for `none` and for unknown names.
   */
  std::optional<Grant> parse_grant(std::string_view name);

  /**
   * Stable id for storage and the script world. SHA-256 of
   * path, namespace, and name, joined by newlines.
   */
  std::string make_script_id(
    std::string_view path,
    std::string_view script_namespace,
    std::string_view name
  );

  /**
   * Converts a GreaseMonkey @match pattern to a WebKit allow/block pattern.
   * Returns nullopt for unsupported patterns.
   */
  std::optional<std::string> convert_match_pattern(std::string_view pattern);

  /**
   * Converts a GreaseMonkey @include/@exclude glob to a WebKit pattern.
   * Returns nullopt for regex includes and other unsupported forms.
   */
  std::optional<std::string> convert_include_pattern(std::string_view pattern);

  /**
   * Parses GreaseMonkey metadata from @p source. Returns nullopt when no
   * ==UserScript== block is present.
   */
  std::optional<ParsedScript> parse(std::string_view source);
}
