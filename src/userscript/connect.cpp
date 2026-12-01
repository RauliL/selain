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
#include <optional>

#include <glib.h>

#include <selain/userscript/connect.hpp>

namespace selain::userscript
{
  namespace
  {
    std::string
    ascii_lower(std::string_view value)
    {
      std::string lowered;

      lowered.reserve(value.size());
      for (const unsigned char character : value)
      {
        lowered.push_back(
          static_cast<char>(std::tolower(character))
        );
      }

      return lowered;
    }

    struct UrlParts
    {
      std::string scheme;
      std::string host;
    };

    std::optional<UrlParts>
    parse_url(std::string_view url)
    {
      const std::string owned(url);
      GError* error = nullptr;
      auto* uri = g_uri_parse(owned.c_str(), G_URI_FLAGS_NONE, &error);

      if (!uri)
      {
        if (error)
        {
          g_error_free(error);
        }

        return std::nullopt;
      }

      UrlParts parts;

      if (const auto* scheme = g_uri_get_scheme(uri))
      {
        parts.scheme = ascii_lower(scheme);
      }
      if (const auto* host = g_uri_get_host(uri))
      {
        parts.host = ascii_lower(host);
      }
      g_uri_unref(uri);

      if (!parts.host.empty() && parts.host.back() == '.')
      {
        parts.host.pop_back();
      }

      return parts;
    }

    bool
    is_domain_suffix(std::string_view host, std::string_view domain)
    {
      if (domain.empty())
      {
        return false;
      }
      if (host == domain)
      {
        return true;
      }
      if (host.size() <= domain.size() + 1)
      {
        return false;
      }

      return host.ends_with(domain) &&
        host[host.size() - domain.size() - 1] == '.';
    }

    bool
    host_matches(
      std::string_view pattern,
      const std::string& host,
      const std::string& page_host
    )
    {
      if (pattern == "*")
      {
        return true;
      }
      if (pattern == "self")
      {
        return !page_host.empty() && host == page_host;
      }
      if (pattern == "localhost")
      {
        return host == "localhost" ||
          host == "127.0.0.1" ||
          host == "::1";
      }

      auto normalized = ascii_lower(pattern);

      if (normalized.starts_with("*."))
      {
        normalized.erase(0, 1);
      }
      if (normalized.starts_with('.'))
      {
        return is_domain_suffix(
          host,
          std::string_view(normalized).substr(1)
        );
      }

      return host == normalized;
    }
  }

  bool
  connect_allowed(
    const std::vector<std::string>& patterns,
    std::string_view request_url,
    std::string_view page_url
  )
  {
    const auto request = parse_url(request_url);

    if (!request)
    {
      return false;
    }
    if (request->scheme != "http" && request->scheme != "https")
    {
      return false;
    }
    if (request->host.empty())
    {
      return false;
    }

    std::string page_host;

    if (const auto page = parse_url(page_url))
    {
      page_host = page->host;
    }
    for (const auto& pattern : patterns)
    {
      if (host_matches(pattern, request->host, page_host))
      {
        return true;
      }
    }

    return false;
  }
}
