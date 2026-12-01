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
#include <cctype>

#include <glib.h>

#include <selain/userscript/metadata.hpp>

namespace selain::userscript
{
  namespace
  {
    constexpr std::string_view meta_start = "// ==UserScript==";
    constexpr std::string_view meta_end = "// ==/UserScript==";

    std::string_view
    trim_view(std::string_view value)
    {
      while (!value.empty() &&
             std::isspace(static_cast<unsigned char>(value.front())))
      {
        value.remove_prefix(1);
      }
      while (!value.empty() &&
             std::isspace(static_cast<unsigned char>(value.back())))
      {
        value.remove_suffix(1);
      }

      return value;
    }

    bool
    equals_ignore_case(std::string_view left, std::string_view right)
    {
      if (left.size() != right.size())
      {
        return false;
      }

      return std::equal(
        left.begin(),
        left.end(),
        right.begin(),
        [](char a, char b) {
          return std::tolower(static_cast<unsigned char>(a)) ==
                 std::tolower(static_cast<unsigned char>(b));
        }
      );
    }

    bool
    is_regex_include(std::string_view pattern)
    {
      return pattern.size() >= 2 &&
             pattern.front() == '/' &&
             pattern.back() == '/';
    }

    bool
    looks_like_url_pattern(std::string_view pattern)
    {
      return pattern.find("://") != std::string_view::npos;
    }

    void
    append_unique(std::vector<std::string>& list, std::string pattern)
    {
      if (std::find(list.begin(), list.end(), pattern) == list.end())
      {
        list.push_back(std::move(pattern));
      }
    }

    std::string
    strip_metadata_block(
      std::string_view source,
      std::size_t block_begin,
      std::size_t block_end
    )
    {
      std::string body;

      body.reserve(source.size() - (block_end - block_begin));
      body.append(source.substr(0, block_begin));
      body.append(source.substr(block_end));

      return body;
    }

    bool
    has_http_scheme(std::string_view value)
    {
      return (
        value.size() >= 7 &&
        equals_ignore_case(value.substr(0, 7), "http://")
      ) || (
        value.size() >= 8 &&
        equals_ignore_case(value.substr(0, 8), "https://")
      );
    }

    void
    resolve_grants(ParsedScript& script)
    {
      bool saw_none = false;
      bool saw_other = false;

      for (const auto& raw : script.grants_raw)
      {
        if (raw == "none")
        {
          saw_none = true;
          continue;
        }

        saw_other = true;

        if (const auto grant = parse_grant(raw))
        {
          if (
            std::find(script.grants.begin(), script.grants.end(), *grant) ==
            script.grants.end()
          )
          {
            script.grants.push_back(*grant);
          }
        } else {
          script.warnings.push_back("Unsupported @grant: " + raw);
        }
      }

      if (script.grants_raw.empty() || saw_none)
      {
        script.grant_none = true;
        script.grants.clear();
        script.grant_names.clear();

        if (!script.grants_raw.empty())
        {
          script.grant_names.emplace_back("none");
        }
        if (saw_none && saw_other)
        {
          script.warnings.push_back(
            "@grant none overrides other @grant entries."
          );
        }

        return;
      }

      script.grant_none = false;
      script.grant_names.clear();

      for (const auto grant : script.grants)
      {
        script.grant_names.emplace_back(grant_name(grant));
      }
      for (const auto& raw : script.grants_raw)
      {
        if (raw != "none" && !parse_grant(raw))
        {
          script.grant_names.push_back(raw);
        }
      }
    }
  }

  std::string_view
  grant_name(Grant grant)
  {
    switch (grant)
    {
      case Grant::GetValue:
        return "GM.getValue";
      case Grant::SetValue:
        return "GM.setValue";
      case Grant::DeleteValue:
        return "GM.deleteValue";
      case Grant::ListValues:
        return "GM.listValues";
      case Grant::XmlHttpRequest:
        return "GM.xmlHttpRequest";
      case Grant::GetResourceUrl:
        return "GM.getResourceUrl";
      case Grant::Notification:
        return "GM.notification";
      case Grant::OpenInTab:
        return "GM.openInTab";
      case Grant::RegisterMenuCommand:
        return "GM.registerMenuCommand";
      case Grant::SetClipboard:
        return "GM.setClipboard";
      case Grant::Info:
        return "GM.info";
      case Grant::UnsafeWindow:
        return "unsafeWindow";
    }

    return {};
  }

  std::optional<Grant>
  parse_grant(std::string_view name)
  {
    if (name == "GM.getValue" || name == "GM_getValue")
    {
      return Grant::GetValue;
    }
    if (name == "GM.setValue" || name == "GM_setValue")
    {
      return Grant::SetValue;
    }
    if (name == "GM.deleteValue" || name == "GM_deleteValue")
    {
      return Grant::DeleteValue;
    }
    if (name == "GM.listValues" || name == "GM_listValues")
    {
      return Grant::ListValues;
    }
    if (name == "GM.xmlHttpRequest" || name == "GM_xmlhttpRequest")
    {
      return Grant::XmlHttpRequest;
    }
    if (
      name == "GM.getResourceUrl" ||
      name == "GM.getResourceURL" ||
      name == "GM_getResourceUrl" ||
      name == "GM_getResourceURL"
    )
    {
      return Grant::GetResourceUrl;
    }
    if (name == "GM.notification" || name == "GM_notification")
    {
      return Grant::Notification;
    }
    if (name == "GM.openInTab" || name == "GM_openInTab")
    {
      return Grant::OpenInTab;
    }
    if (name == "GM.registerMenuCommand" || name == "GM_registerMenuCommand")
    {
      return Grant::RegisterMenuCommand;
    }
    if (name == "GM.setClipboard" || name == "GM_setClipboard")
    {
      return Grant::SetClipboard;
    }
    if (name == "GM.info" || name == "GM_info")
    {
      return Grant::Info;
    }
    if (name == "unsafeWindow")
    {
      return Grant::UnsafeWindow;
    }

    return std::nullopt;
  }

  bool
  ParsedScript::has_grant(Grant grant) const
  {
    return std::find(grants.begin(), grants.end(), grant) != grants.end();
  }

  std::string
  make_script_id(
    std::string_view path,
    std::string_view script_namespace,
    std::string_view name
  )
  {
    const std::string material = std::string(path) +
      "\n" + std::string(script_namespace) +
      "\n" + std::string(name);
    const auto checksum = g_compute_checksum_for_string(
      G_CHECKSUM_SHA256,
      material.data(),
      static_cast<gssize>(material.size())
    );

    if (!checksum)
    {
      return {};
    }

    std::string id(checksum);

    g_free(checksum);

    return id;
  }

  std::optional<std::string>
  convert_match_pattern(std::string_view pattern)
  {
    pattern = trim_view(pattern);

    if (pattern.empty())
    {
      return std::nullopt;
    }
    if (equals_ignore_case(pattern, "<all_urls>") || pattern == "*")
    {
      return std::string("*://*/*");
    }
    if (!looks_like_url_pattern(pattern))
    {
      return std::nullopt;
    }

    return std::string(pattern);
  }

  std::optional<std::string>
  convert_include_pattern(std::string_view pattern)
  {
    pattern = trim_view(pattern);

    if (pattern.empty())
    {
      return std::nullopt;
    }
    if (is_regex_include(pattern))
    {
      return std::nullopt;
    }
    if (equals_ignore_case(pattern, "<all_urls>") || pattern == "*")
    {
      return std::string("*://*/*");
    }
    if (!looks_like_url_pattern(pattern))
    {
      return std::nullopt;
    }

    return std::string(pattern);
  }

  std::optional<ParsedScript>
  parse(std::string_view source)
  {
    const auto start = source.find(meta_start);

    if (start == std::string_view::npos)
    {
      return std::nullopt;
    }

    const auto end = source.find(meta_end, start + meta_start.size());

    if (end == std::string_view::npos)
    {
      return std::nullopt;
    }

    const auto block = source.substr(
      start + meta_start.size(),
      end - (start + meta_start.size())
    );
    const auto block_end = end + meta_end.size();
    // Consume a single trailing newline after the closing marker.
    auto body_end = block_end;

    if (body_end < source.size() &&
        (source[body_end] == '\n' || source[body_end] == '\r'))
    {
      if (source[body_end] == '\r' &&
          body_end + 1 < source.size() &&
          source[body_end + 1] == '\n')
      {
        body_end += 2;
      } else {
        ++body_end;
      }
    }

    ParsedScript script;

    script.script_meta_str = std::string(source.substr(start, block_end - start));
    script.source = strip_metadata_block(source, start, body_end);

    std::size_t line_begin = 0;

    while (line_begin <= block.size())
    {
      const auto line_end = block.find('\n', line_begin);
      auto line = block.substr(
        line_begin,
        line_end == std::string_view::npos
          ? std::string_view::npos
          : line_end - line_begin
      );

      if (!line.empty() && line.back() == '\r')
      {
        line.remove_suffix(1);
      }

      line = trim_view(line);
      line_begin = line_end == std::string_view::npos
        ? block.size() + 1
        : line_end + 1;

      if (line.empty())
      {
        continue;
      }
      if (line.starts_with("//"))
      {
        line.remove_prefix(2);
        line = trim_view(line);
      }
      if (line.empty() || line.front() != '@')
      {
        continue;
      }

      line.remove_prefix(1);
      const auto key_end = line.find_first_of(" \t");
      const auto key = trim_view(line.substr(0, key_end));
      const auto value = key_end == std::string_view::npos
        ? std::string_view{}
        : trim_view(line.substr(key_end));

      if (key.empty())
      {
        continue;
      }

      if (key == "name")
      {
        if (!value.empty())
        {
          script.name = std::string(value);
        }
      }
      else if (key == "namespace")
      {
        script.script_namespace = std::string(value);
      }
      else if (key == "description")
      {
        script.description = std::string(value);
      }
      else if (key == "version")
      {
        script.version = std::string(value);
      }
      else if (key == "author")
      {
        script.author = std::string(value);
      }
      else if (key == "homepage" || key == "homepageURL")
      {
        script.homepage = std::string(value);
      }
      else if (key == "supportURL")
      {
        script.support_url = std::string(value);
      }
      else if (key == "grant")
      {
        if (value.empty())
        {
          script.warnings.push_back("Ignoring empty @grant.");
        } else {
          script.grants_raw.emplace_back(value);
        }
      }
      else if (key == "require")
      {
        if (!has_http_scheme(value))
        {
          if (!value.empty())
          {
            script.warnings.push_back(
              "Unsupported @require URL: " + std::string(value)
            );
          }
        } else {
          script.require_urls.emplace_back(value);
        }
      }
      else if (key == "resource")
      {
        const auto split = value.find_first_of(" \t");

        if (split == std::string_view::npos)
        {
          if (!value.empty())
          {
            script.warnings.push_back(
              "Unsupported @resource entry: " + std::string(value)
            );
          }
        } else {
          const auto resource_name = trim_view(value.substr(0, split));
          const auto resource_url = trim_view(value.substr(split));

          if (resource_name.empty() || !has_http_scheme(resource_url))
          {
            script.warnings.push_back(
              "Unsupported @resource entry: " + std::string(value)
            );
          } else {
            script.resources.push_back(Resource{
              std::string(resource_name),
              std::string(resource_url),
            });
          }
        }
      }
      else if (key == "connect")
      {
        if (!value.empty())
        {
          script.connect.emplace_back(value);
        }
      }
      else if (key == "match")
      {
        if (auto converted = convert_match_pattern(value))
        {
          append_unique(script.allow_list, std::move(*converted));
        } else if (!value.empty()) {
          script.warnings.push_back(
            "Unsupported @match pattern: " + std::string(value)
          );
        }
      }
      else if (key == "include")
      {
        if (is_regex_include(trim_view(value)))
        {
          script.warnings.push_back(
            "Unsupported @include regex pattern: " + std::string(value)
          );
        }
        else if (auto converted = convert_include_pattern(value))
        {
          append_unique(script.allow_list, std::move(*converted));
        } else if (!value.empty()) {
          script.warnings.push_back(
            "Unsupported @include pattern: " + std::string(value)
          );
        }
      }
      else if (key == "exclude")
      {
        if (is_regex_include(trim_view(value)))
        {
          script.warnings.push_back(
            "Unsupported @exclude regex pattern: " + std::string(value)
          );
        }
        else if (auto converted = convert_include_pattern(value))
        {
          append_unique(script.block_list, std::move(*converted));
        } else if (!value.empty()) {
          script.warnings.push_back(
            "Unsupported @exclude pattern: " + std::string(value)
          );
        }
      }
      else if (key == "run-at")
      {
        if (equals_ignore_case(value, "document-start"))
        {
          script.run_at = RunAt::DocumentStart;
        }
        else if (equals_ignore_case(value, "document-end"))
        {
          script.run_at = RunAt::DocumentEnd;
        }
        else if (equals_ignore_case(value, "document-idle"))
        {
          script.run_at = RunAt::DocumentIdle;
        } else if (!value.empty()) {
          script.warnings.push_back(
            "Unsupported @run-at value: " + std::string(value)
          );
        }
      }
      else if (key == "noframes")
      {
        script.noframes = true;
      }
    }

    if (script.name.empty())
    {
      script.name = "unnamed";
    }

    resolve_grants(script);

    if (script.allow_list.empty())
    {
      script.warnings.push_back(
        "No usable @match/@include patterns; script will not be installed."
      );
    }

    return script;
  }
}
