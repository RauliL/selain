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
#include <cctype>

#include <glib.h>
#include <inja/json.hpp>

#include <selain/core/theme.hpp>
#include <selain/format/json.hpp>
#include <selain/utils/string.hpp>

namespace selain::format::json
{
  static std::string
  ascii_lower(std::string_view text)
  {
    std::string out;

    out.resize(text.size());
    for (std::size_t i = 0; i < text.size(); ++i)
    {
      out[i] = static_cast<char>(
        std::tolower(static_cast<unsigned char>(text[i]))
      );
    }

    return out;
  }

  static std::string_view
  mime_type_without_parameters(std::string_view mime_type)
  {
    const auto end = mime_type.find(';');
    auto type = end == std::string_view::npos
      ? mime_type
      : mime_type.substr(0, end);

    while (!type.empty()
            && (type.front() == ' ' || type.front() == '\t'))
    {
      type.remove_prefix(1);
    }
    while (!type.empty()
            && (type.back() == ' ' || type.back() == '\t'))
    {
      type.remove_suffix(1);
    }

    return type;
  }

  bool
  is_mime_type(std::string_view mime_type)
  {
    const auto type = ascii_lower(mime_type_without_parameters(mime_type));

    if (type == "application/json" || type == "text/json")
    {
      return true;
    }

    const auto slash = type.find('/');

    return slash != std::string::npos
      && slash > 0
      && type.size() > slash + 5
      && type.ends_with("+json");
  }

  std::optional<std::string>
  pretty_print(std::string_view source)
  {
    if (source.size() >= 3
        && static_cast<unsigned char>(source[0]) == 0xef
        && static_cast<unsigned char>(source[1]) == 0xbb
        && static_cast<unsigned char>(source[2]) == 0xbf)
    {
      source.remove_prefix(3);
    }
    if (source.empty() || source.size() > max_body_bytes)
    {
      return std::nullopt;
    }
    if (!g_utf8_validate(
          source.data(),
          static_cast<gssize>(source.size()),
          nullptr
        ))
    {
      return std::nullopt;
    }

    auto parsed = nlohmann::ordered_json::parse(
      source.begin(),
      source.end(),
      nullptr,
      false
    );

    if (parsed.is_discarded())
    {
      return std::nullopt;
    }

    auto pretty = parsed.dump(2);

    pretty.push_back('\n');

    return pretty;
  }

  static inline bool
  is_json_space(char c)
  {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
  }

  static std::size_t
  string_end(std::string_view source, std::size_t start)
  {
    std::size_t i = start + 1;

    while (i < source.size())
    {
      if (source[i] == '\\')
      {
        i += (i + 1 < source.size()) ? 2 : 1;
        continue;
      }
      if (source[i] == '"')
      {
        return i + 1;
      }
      ++i;
    }

    return source.size();
  }

  static bool
  next_non_space_is_colon(std::string_view source, std::size_t index)
  {
    while (index < source.size() && is_json_space(source[index]))
    {
      ++index;
    }

    return index < source.size() && source[index] == ':';
  }

  static std::size_t
  number_end(std::string_view source, std::size_t start)
  {
    std::size_t i = start;

    if (i < source.size() && source[i] == '-')
    {
      ++i;
    }
    while (i < source.size())
    {
      const char c = source[i];

      if ((c >= '0' && c <= '9')
          || c == '.'
          || c == 'e'
          || c == 'E'
          || c == '+'
          || c == '-')
      {
        ++i;
        continue;
      }
      break;
    }

    return i;
  }

  static bool
  starts_with_keyword(
    std::string_view source,
    std::size_t start,
    std::string_view keyword
  )
  {
    if (start + keyword.size() > source.size())
    {
      return false;
    }
    if (source.substr(start, keyword.size()) != keyword)
    {
      return false;
    }

    const auto end = start + keyword.size();

    return end == source.size()
      || (!std::isalnum(static_cast<unsigned char>(source[end]))
          && source[end] != '_');
  }

  static void
  append_token(
    std::string& html,
    const char* css_class,
    std::string_view token
  )
  {
    html += "<span class=\"";
    html += css_class;
    html += "\">";
    html += utils::string::html_escape(token);
    html += "</span>";
  }

  std::string
  highlight(std::string_view pretty_json)
  {
    std::string html;
    std::size_t i = 0;

    html.reserve(pretty_json.size() * 2);
    while (i < pretty_json.size())
    {
      const char c = pretty_json[i];

      if (c == '"')
      {
        const auto end = string_end(pretty_json, i);
        const auto token = pretty_json.substr(i, end - i);

        append_token(
          html,
          next_non_space_is_colon(pretty_json, end) ? "key" : "string",
          token
        );
        i = end;
        continue;
      }
      if (c == '-' || (c >= '0' && c <= '9'))
      {
        const auto end = number_end(pretty_json, i);

        append_token(html, "number", pretty_json.substr(i, end - i));
        i = end;
        continue;
      }
      if (starts_with_keyword(pretty_json, i, "true"))
      {
        append_token(html, "keyword", "true");
        i += 4;
        continue;
      }
      if (starts_with_keyword(pretty_json, i, "false"))
      {
        append_token(html, "keyword", "false");
        i += 5;
        continue;
      }
      if (starts_with_keyword(pretty_json, i, "null"))
      {
        append_token(html, "keyword", "null");
        i += 4;
        continue;
      }

      html += utils::string::html_escape(pretty_json.substr(i, 1));
      ++i;
    }

    return html;
  }

  std::optional<std::string>
  render(std::string_view source, std::string_view base_uri)
  {
    const auto pretty = pretty_print(source);

    if (!pretty)
    {
      return std::nullopt;
    }

    return theme::render_json_document(
      std::string(base_uri),
      highlight(*pretty)
    );
  }
}
