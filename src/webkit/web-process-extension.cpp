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
#include <fstream>
#include <string>
#include <vector>

#include <gmodule.h>
#include <libsoup/soup.h>
#include <webkit/webkit-web-process-extension.h>

#include <selain/adblock/engine.hpp>

namespace
{
  selain::adblock::Engine g_engine;
  bool g_enabled = true;
  std::string g_engine_path;

  [[nodiscard]] std::vector<std::uint8_t>
  read_binary(const std::string& path)
  {
    std::ifstream input(path, std::ios::binary);
    if (!input)
    {
      return {};
    }
    return {
      std::istreambuf_iterator<char>(input),
      std::istreambuf_iterator<char>()
    };
  }

  void
  load_engine(const std::string& path)
  {
    g_engine_path = path;
    if (path.empty())
    {
      g_engine = {};
      return;
    }
    g_engine = selain::adblock::Engine::deserialize(read_binary(path));
  }

  [[nodiscard]] bool
  is_blocked_scheme(const char* uri)
  {
    if (!uri)
    {
      return false;
    }
    return g_str_has_prefix(uri, "http://") ||
      g_str_has_prefix(uri, "https://") ||
      g_str_has_prefix(uri, "ws://") ||
      g_str_has_prefix(uri, "wss://");
  }

  [[nodiscard]] const char*
  request_type_from_dest(const char* dest)
  {
    if (!dest || !*dest)
    {
      return nullptr;
    }
    if (!g_ascii_strcasecmp(dest, "document"))
    {
      return "document";
    }
    if (
      !g_ascii_strcasecmp(dest, "iframe") ||
      !g_ascii_strcasecmp(dest, "frame")
    )
    {
      return "subdocument";
    }
    if (!g_ascii_strcasecmp(dest, "script"))
    {
      return "script";
    }
    if (!g_ascii_strcasecmp(dest, "style"))
    {
      return "stylesheet";
    }
    if (!g_ascii_strcasecmp(dest, "image"))
    {
      return "image";
    }
    if (!g_ascii_strcasecmp(dest, "font"))
    {
      return "font";
    }
    if (
      !g_ascii_strcasecmp(dest, "audio") ||
      !g_ascii_strcasecmp(dest, "video") ||
      !g_ascii_strcasecmp(dest, "track")
    )
    {
      return "media";
    }
    if (
      !g_ascii_strcasecmp(dest, "object") ||
      !g_ascii_strcasecmp(dest, "embed")
    )
    {
      return "object";
    }
    if (!g_ascii_strcasecmp(dest, "websocket"))
    {
      return "websocket";
    }
    if (!g_ascii_strcasecmp(dest, "empty"))
    {
      return "xmlhttprequest";
    }
    return "other";
  }

  [[nodiscard]] const char*
  request_type_from_accept(const char* accept)
  {
    if (!accept || !*accept)
    {
      return "other";
    }
    if (g_strstr_len(accept, -1, "text/css"))
    {
      return "stylesheet";
    }
    if (
      g_strstr_len(accept, -1, "image/") ||
      g_str_has_prefix(accept, "image/")
    )
    {
      return "image";
    }
    if (
      g_strstr_len(accept, -1, "javascript") ||
      g_strstr_len(accept, -1, "ecmascript")
    )
    {
      return "script";
    }
    if (g_strstr_len(accept, -1, "text/html"))
    {
      return "document";
    }
    return "other";
  }

  [[nodiscard]] const char*
  infer_request_type(WebKitURIRequest* request, const char* page_uri)
  {
    auto* headers = webkit_uri_request_get_http_headers(request);
    if (headers)
    {
      if (const auto* type = request_type_from_dest(
            soup_message_headers_get_one(headers, "Sec-Fetch-Dest")
          ))
      {
        return type;
      }
      if (const auto* accept = soup_message_headers_get_one(headers, "Accept"))
      {
        const auto* inferred = request_type_from_accept(accept);
        if (g_strcmp0(inferred, "other") != 0)
        {
          return inferred;
        }
      }
    }

    const auto* uri = webkit_uri_request_get_uri(request);
    if (uri && page_uri && !g_strcmp0(uri, page_uri))
    {
      return "document";
    }
    return "other";
  }

  gboolean
  on_send_request(
    WebKitWebPage* page,
    WebKitURIRequest* request,
    WebKitURIResponse*,
    gpointer
  )
  {
    if (!g_enabled || !g_engine.valid() || !request)
    {
      return FALSE;
    }

    const auto* uri = webkit_uri_request_get_uri(request);
    if (!is_blocked_scheme(uri))
    {
      return FALSE;
    }

    const auto* page_uri = webkit_web_page_get_uri(page);
    const auto* method = webkit_uri_request_get_http_method(request);
    const auto* type = infer_request_type(request, page_uri);

    return g_engine.should_block(
      uri,
      page_uri ? page_uri : "",
      type,
      method ? method : "GET"
    ) ? TRUE : FALSE;
  }

  void
  on_page_created(
    WebKitWebProcessExtension*,
    WebKitWebPage* page,
    gpointer
  )
  {
    g_signal_connect(page, "send-request", G_CALLBACK(on_send_request), nullptr);
  }

  void
  on_user_message(
    WebKitWebProcessExtension*,
    WebKitUserMessage* message,
    gpointer
  )
  {
    const auto* name = webkit_user_message_get_name(message);
    auto* parameters = webkit_user_message_get_parameters(message);

    if (!g_strcmp0(name, "selain-adblock-set-enabled") && parameters)
    {
      gboolean enabled = TRUE;
      g_variant_get(parameters, "(b)", &enabled);
      g_enabled = enabled;
      return;
    }

    if (!g_strcmp0(name, "selain-adblock-reload") && parameters)
    {
      const gchar* path = nullptr;
      g_variant_get(parameters, "(&s)", &path);
      load_engine(path ? path : "");
    }
  }
}

extern "C"
{
  G_MODULE_EXPORT void
  webkit_web_process_extension_initialize_with_user_data(
    WebKitWebProcessExtension* extension,
    const GVariant* user_data
  )
  {
    if (user_data)
    {
      const gchar* path = nullptr;
      gboolean enabled = TRUE;
      g_variant_get(const_cast<GVariant*>(user_data), "(&sb)", &path, &enabled);
      g_enabled = enabled;
      load_engine(path ? path : "");
    }

    g_signal_connect(
      extension,
      "page-created",
      G_CALLBACK(on_page_created),
      nullptr
    );
    g_signal_connect(
      extension,
      "user-message-received",
      G_CALLBACK(on_user_message),
      nullptr
    );
  }
}
