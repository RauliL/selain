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
#include <cstring>
#include <fstream>
#include <memory>
#include <utility>

#include <glib.h>
#include <libsoup/soup.h>
#include <webkit/webkit.h>

#include <selain/config.hpp>
#include <selain/userscript/connect.hpp>
#include <selain/userscript/gm-store.hpp>
#include <selain/userscript/metadata.hpp>
#include <selain/userscript/prelude.hpp>
#include <selain/utils/fs.hpp>
#include <selain/webkit/gm-bridge.hpp>

namespace selain::webkit
{
  namespace
  {
    constexpr gsize max_remote_bytes = 8 * 1024 * 1024;
    constexpr std::size_t max_value_bytes = 1024 * 1024;
    constexpr std::size_t max_clipboard_bytes = 1024 * 1024;
    constexpr int max_timeout_ms = 60 * 60 * 1000;

    using Grant = userscript::Grant;

    std::string
    ascii_lower(std::string_view value)
    {
      std::string lowered;

      lowered.reserve(value.size());
      for (const unsigned char character : value)
      {
        lowered.push_back(static_cast<char>(std::tolower(character)));
      }

      return lowered;
    }

    std::string
    ascii_upper(std::string value)
    {
      for (char& character : value)
      {
        if (character >= 'a' && character <= 'z')
        {
          character = static_cast<char>(character - 'a' + 'A');
        }
      }

      return value;
    }

    std::string
    trim_copy(std::string_view value)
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

      return std::string(value);
    }

    std::string
    json_for_js(const inja::json& value)
    {
      auto dumped = value.dump();
      std::string encoded;

      encoded.reserve(dumped.size());
      for (std::size_t index = 0; index < dumped.size();)
      {
        const auto lead = static_cast<unsigned char>(dumped[index]);

        if (
          index + 2 < dumped.size() &&
          lead == 0xE2 &&
          static_cast<unsigned char>(dumped[index + 1]) == 0x80 &&
          (
            static_cast<unsigned char>(dumped[index + 2]) == 0xA8 ||
            static_cast<unsigned char>(dumped[index + 2]) == 0xA9
          )
        )
        {
          encoded += static_cast<unsigned char>(dumped[index + 2]) == 0xA8
            ? "\\u2028"
            : "\\u2029";
          index += 3;
          continue;
        }
        encoded.push_back(dumped[index]);
        ++index;
      }

      return encoded;
    }

    inja::json
    failure(const std::string& message)
    {
      return {
        { "ok", false },
        { "error", message },
      };
    }

    bool
    has_grant(const std::vector<Grant>& grants, Grant grant)
    {
      return std::find(grants.begin(), grants.end(), grant) != grants.end();
    }

    bool
    forbidden_header(std::string_view name)
    {
      const auto lower = ascii_lower(name);

      return lower == "cookie" ||
        lower == "cookie2" ||
        lower == "host" ||
        lower == "content-length" ||
        lower == "transfer-encoding" ||
        lower == "connection" ||
        lower == "upgrade";
    }

    bool
    allowed_method(std::string_view method)
    {
      return method == "GET" ||
        method == "HEAD" ||
        method == "POST" ||
        method == "PUT" ||
        method == "DELETE" ||
        method == "PATCH" ||
        method == "OPTIONS";
    }

    bool
    allowed_tab_scheme(std::string_view scheme)
    {
      const auto lower = ascii_lower(scheme);

      return lower == "http" ||
        lower == "https" ||
        lower == "finger" ||
        lower == "gemini" ||
        lower == "gopher" ||
        lower == "gophers";
    }

    std::string
    checksum(std::string_view text)
    {
      const auto* hash = g_compute_checksum_for_string(
        G_CHECKSUM_SHA256,
        text.data(),
        static_cast<gssize>(text.size())
      );

      if (!hash)
      {
        return {};
      }

      std::string digest(hash);

      g_free(const_cast<gchar*>(hash));

      return digest;
    }

    std::string
    media_type_of(std::string content_type)
    {
      const auto separator = content_type.find(';');

      if (separator != std::string::npos)
      {
        content_type.resize(separator);
      }
      content_type = trim_copy(content_type);
      if (content_type.empty())
      {
        return "application/octet-stream";
      }

      return content_type;
    }

    std::string
    data_url(const std::string& mime, const std::string& bytes)
    {
      auto* encoded = g_base64_encode(
        reinterpret_cast<const guchar*>(bytes.data()),
        bytes.size()
      );
      std::string url = "data:" + mime + ";base64,";

      if (encoded)
      {
        url += encoded;
        g_free(encoded);
      }

      return url;
    }

    bool
    write_file(const std::filesystem::path& path, std::string_view bytes)
    {
      std::error_code error;

      std::filesystem::create_directories(path.parent_path(), error);
      if (error)
      {
        return false;
      }

      std::ofstream output(path, std::ios::binary | std::ios::trunc);

      if (!output)
      {
        return false;
      }
      output.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));

      return static_cast<bool>(output);
    }

    struct RemoteBody
    {
      std::string bytes;
      std::string content_type;
      std::string error;
      bool from_cache = false;
    };

    RemoteBody
    read_cache(const std::filesystem::path& cache_dir, const std::string& url)
    {
      RemoteBody cached;
      const auto digest = checksum(url);

      if (digest.empty())
      {
        return cached;
      }

      const auto meta = utils::fs::read_file(cache_dir / (digest + ".meta"));
      const auto split = meta.find('\n');

      if (split == std::string::npos || meta.substr(0, split) != url)
      {
        return cached;
      }

      auto type = meta.substr(split + 1);

      if (!type.empty() && type.back() == '\n')
      {
        type.pop_back();
      }
      cached.bytes = utils::fs::read_file(cache_dir / digest);
      if (cached.bytes.empty() &&
          !std::filesystem::is_regular_file(cache_dir / digest))
      {
        return {};
      }
      cached.content_type = type;
      cached.from_cache = true;

      return cached;
    }

    void
    write_cache(
      const std::filesystem::path& cache_dir,
      const std::string& url,
      const RemoteBody& body
    )
    {
      const auto digest = checksum(url);

      if (digest.empty())
      {
        return;
      }
      write_file(cache_dir / digest, body.bytes);
      write_file(
        cache_dir / (digest + ".meta"),
        url + "\n" + body.content_type + "\n"
      );
    }

    RemoteBody
    fetch_remote(const std::filesystem::path& cache_dir, const std::string& url)
    {
      auto cached = read_cache(cache_dir, url);
      auto* session = soup_session_new();
      auto* message = soup_message_new("GET", url.c_str());

      soup_session_set_user_agent(session, "Selain/" SELAIN_VERSION);
      soup_session_set_timeout(session, 15);
      if (!message)
      {
        g_object_unref(session);
        if (cached.from_cache)
        {
          cached.error = "invalid URL; using cached copy";
          return cached;
        }
        cached.error = "invalid URL";
        return cached;
      }

      GError* error = nullptr;
      auto* bytes = soup_session_send_and_read(
        session,
        message,
        nullptr,
        &error
      );
      const auto status = soup_message_get_status(message);

      if (error || !bytes || status < 200 || status >= 300)
      {
        std::string message_text = error
          ? error->message
          : "HTTP " + std::to_string(status);

        if (error)
        {
          g_error_free(error);
        }
        if (bytes)
        {
          g_bytes_unref(bytes);
        }
        g_object_unref(message);
        g_object_unref(session);
        if (cached.from_cache)
        {
          cached.error = message_text + "; using cached copy";
          return cached;
        }
        cached.error = std::move(message_text);
        return cached;
      }

      gsize size = 0;
      const auto* data = static_cast<const char*>(g_bytes_get_data(bytes, &size));

      if (size > max_remote_bytes)
      {
        g_bytes_unref(bytes);
        g_object_unref(message);
        g_object_unref(session);
        if (cached.from_cache)
        {
          cached.error = "response exceeds 8 MiB; using cached copy";
          return cached;
        }
        cached.error = "response exceeds 8 MiB";
        return cached;
      }

      RemoteBody fetched;

      fetched.bytes.assign(data, data + size);
      if (const auto* content_type = soup_message_headers_get_one(
            soup_message_get_response_headers(message),
            "Content-Type"
          ))
      {
        fetched.content_type = media_type_of(content_type);
      } else {
        fetched.content_type = "application/octet-stream";
      }
      g_bytes_unref(bytes);
      g_object_unref(message);
      g_object_unref(session);
      write_cache(cache_dir, url, fetched);

      return fetched;
    }

    void
    append_response_header(
      const char* name,
      const char* value,
      gpointer user_data
    )
    {
      auto* headers = static_cast<std::string*>(user_data);

      headers->append(name ? name : "");
      headers->append(": ");
      headers->append(value ? value : "");
      headers->append("\r\n");
    }

    std::filesystem::path
    canonical_script_path(const std::filesystem::path& path)
    {
      std::error_code error;
      auto absolute = std::filesystem::weakly_canonical(path, error);

      if (!error)
      {
        return absolute;
      }
      absolute = std::filesystem::absolute(path, error);
      if (!error)
      {
        return absolute;
      }

      return path;
    }
  }

  struct GmBridge::Private
  {
    struct State : std::enable_shared_from_this<State>
    {
      bool alive = true;
    };

    struct LiveScript
    {
      Private* owner = nullptr;
      std::string id;
      std::string name;
      std::string path;
      bool sandboxed = false;
      std::string world;
      std::string handler;
      std::vector<Grant> grants;
      std::vector<std::string> grant_names;
      std::vector<std::string> connect;
      std::vector<std::string> warnings;
      gulong signal_id = 0;
    };

    struct MenuEntry
    {
      std::string script_id;
      userscript::UserscriptMenuItem item;
    };

    struct TimeoutData;

    struct XhrOp
    {
      std::weak_ptr<State> state;
      Private* owner = nullptr;
      std::uint64_t generation = 0;
      bool timed_out = false;
      bool replied = false;
      bool anonymous = false;
      guint timeout_id = 0;
      TimeoutData* timeout_data = nullptr;
      GCancellable* cancellable = nullptr;
      SoupMessage* message = nullptr;
      WebKitScriptMessageReply* reply = nullptr;
      JSCContext* context = nullptr;
      WebKitCookieManager* cookies = nullptr;
      std::string response_type;
      std::vector<std::string> connect;
      std::string page_url;

      ~XhrOp();
    };

    explicit Private(
      std::filesystem::path data_root,
      WebKitNetworkSession* session
    );
    ~Private();

    GmInjection prepare(
      const userscript::ParsedScript& script,
      const std::filesystem::path& path
    );
    void register_script(
      WebKitUserContentManager* manager,
      const userscript::ParsedScript& script,
      const std::filesystem::path& path,
      const GmInjection& injection
    );
    void reset(WebKitUserContentManager* manager);
    void handle_message(
      LiveScript& script,
      JSCValue* value,
      WebKitScriptMessageReply* reply
    );
    void start_xhr(
      JSCContext* context,
      WebKitScriptMessageReply* reply,
      const inja::json& details,
      const std::vector<std::string>& connect
    );
    void send_xhr(const std::shared_ptr<XhrOp>& op);
    void finish_xhr(
      const std::shared_ptr<XhrOp>& op,
      GBytes* bytes,
      GError* error
    );
    void complete(
      const std::shared_ptr<XhrOp>& op,
      const inja::json& body
    );
    void forget_xhr(const std::shared_ptr<XhrOp>& op);
    void reply_now(
      JSCContext* context,
      WebKitScriptMessageReply* reply,
      const inja::json& body
    );
    void reply_now(
      JSCValue* incoming,
      WebKitScriptMessageReply* reply,
      const inja::json& body
    );
    bool xhr_active(const std::shared_ptr<XhrOp>& operation) const;
    userscript::UserscriptDataClear clear_data(std::string_view selector);

    std::filesystem::path data_root;
    WebKitNetworkSession* session = nullptr;
    SoupSession* soup = nullptr;
    std::shared_ptr<State> state = std::make_shared<State>();
    std::uint64_t generation = 1;
    userscript::GmUiHooks hooks;
    userscript::GmValueStore store;
    std::vector<std::unique_ptr<LiveScript>> scripts;
    std::vector<MenuEntry> menu_entries;
    std::vector<std::shared_ptr<XhrOp>> requests;
  };

  struct GmBridge::Private::TimeoutData
  {
    std::weak_ptr<XhrOp> operation;
  };

  GmBridge::Private::XhrOp::~XhrOp()
  {
    if (timeout_id != 0)
    {
      g_source_remove(timeout_id);
      delete timeout_data;
      timeout_id = 0;
      timeout_data = nullptr;
    }
    if (cancellable)
    {
      g_object_unref(cancellable);
      cancellable = nullptr;
    }
    if (message)
    {
      g_object_unref(message);
      message = nullptr;
    }
    if (reply)
    {
      webkit_script_message_reply_unref(reply);
      reply = nullptr;
    }
    if (context)
    {
      g_object_unref(context);
      context = nullptr;
    }
  }

  GmBridge::Private::Private(
    std::filesystem::path root,
    WebKitNetworkSession* network_session
  )
    : data_root(std::move(root))
    , session(network_session)
    , soup(soup_session_new())
    , store(data_root)
  {
    auto* jar = soup_cookie_jar_new();

    soup_session_set_user_agent(soup, "Selain/" SELAIN_VERSION);
    soup_session_set_timeout(soup, 60);
    soup_session_add_feature(soup, SOUP_SESSION_FEATURE(jar));
    g_object_unref(jar);
  }

  GmBridge::Private::~Private()
  {
    state->alive = false;
    ++generation;
    for (const auto& operation : requests)
    {
      if (operation->cancellable)
      {
        g_cancellable_cancel(operation->cancellable);
      }
    }
    requests.clear();
    if (soup)
    {
      g_object_unref(soup);
      soup = nullptr;
    }
  }

  void
  GmBridge::Private::reply_now(
    JSCContext* context,
    WebKitScriptMessageReply* reply,
    const inja::json& body
  )
  {
    if (!context)
    {
      webkit_script_message_reply_return_error_message(
        reply,
        "Failed to encode GM reply."
      );
      return;
    }

    const auto dumped = body.dump();
    auto* encoded = jsc_value_new_from_json(context, dumped.c_str());

    if (!encoded)
    {
      webkit_script_message_reply_return_error_message(
        reply,
        "Failed to encode GM reply."
      );
      return;
    }
    webkit_script_message_reply_return_value(reply, encoded);
    g_object_unref(encoded);
  }

  void
  GmBridge::Private::reply_now(
    JSCValue* incoming,
    WebKitScriptMessageReply* reply,
    const inja::json& body
  )
  {
    reply_now(
      incoming ? jsc_value_get_context(incoming) : nullptr,
      reply,
      body
    );
  }

  bool
  GmBridge::Private::xhr_active(const std::shared_ptr<XhrOp>& operation) const
  {
    const auto locked = operation ? operation->state.lock() : nullptr;

    return operation &&
      locked &&
      locked->alive &&
      operation->generation == generation;
  }

  void
  GmBridge::Private::complete(
    const std::shared_ptr<XhrOp>& operation,
    const inja::json& body
  )
  {
    if (!operation || operation->replied)
    {
      return;
    }
    operation->replied = true;
    if (operation->timeout_id != 0)
    {
      g_source_remove(operation->timeout_id);
      delete operation->timeout_data;
      operation->timeout_id = 0;
      operation->timeout_data = nullptr;
    }
    if (!operation->reply || !operation->context)
    {
      return;
    }

    const auto dumped = body.dump();
    auto* encoded = jsc_value_new_from_json(
      operation->context,
      dumped.c_str()
    );

    if (!encoded)
    {
      webkit_script_message_reply_return_error_message(
        operation->reply,
        "Failed to encode GM reply."
      );
      return;
    }
    webkit_script_message_reply_return_value(operation->reply, encoded);
    g_object_unref(encoded);
  }

  void
  GmBridge::Private::forget_xhr(const std::shared_ptr<XhrOp>& operation)
  {
    std::erase_if(
      requests,
      [&operation](const std::shared_ptr<XhrOp>& item)
      {
        return item == operation;
      }
    );
  }

  namespace
  {
    gboolean
    on_xhr_timeout(gpointer user_data)
    {
      auto* timeout = static_cast<GmBridge::Private::TimeoutData*>(user_data);
      const auto operation = timeout->operation.lock();

      if (operation)
      {
        operation->timeout_id = 0;
        operation->timeout_data = nullptr;
        operation->timed_out = true;
        if (operation->cancellable)
        {
          g_cancellable_cancel(operation->cancellable);
        }
      }
      delete timeout;

      return G_SOURCE_REMOVE;
    }

    void
    on_xhr_done(
      GObject* source,
      GAsyncResult* result,
      gpointer user_data
    );

    void
    apply_cookies(SoupMessage* message, SoupSession* session, GList* cookies)
    {
      std::string header;

      for (auto* item = cookies; item; item = item->next)
      {
        auto* cookie = static_cast<SoupCookie*>(item->data);
        g_autofree char* part = soup_cookie_to_cookie_header(cookie);

        if (!part)
        {
          continue;
        }
        if (!header.empty())
        {
          header += "; ";
        }
        header += part;
      }
      if (!header.empty())
      {
        soup_message_headers_replace(
          soup_message_get_request_headers(message),
          "Cookie",
          header.c_str()
        );
      }
      if (auto* feature = soup_session_get_feature(session, SOUP_TYPE_COOKIE_JAR))
      {
        auto* jar = SOUP_COOKIE_JAR(feature);

        for (auto* item = cookies; item; item = item->next)
        {
          soup_cookie_jar_add_cookie(
            jar,
            soup_cookie_copy(static_cast<SoupCookie*>(item->data))
          );
        }
      }
    }

    void
    on_xhr_cookies(
      GObject* source,
      GAsyncResult* result,
      gpointer user_data
    )
    {
      auto holder = std::unique_ptr<std::shared_ptr<GmBridge::Private::XhrOp>>(
        static_cast<std::shared_ptr<GmBridge::Private::XhrOp>*>(user_data)
      );
      auto operation = *holder;
      GError* error = nullptr;
      auto* cookies = webkit_cookie_manager_get_cookies_finish(
        WEBKIT_COOKIE_MANAGER(source),
        result,
        &error
      );
      const auto state = operation->state.lock();
      const auto active = state &&
        state->alive &&
        operation->owner &&
        operation->owner->xhr_active(operation);

      if (!active || operation->timed_out)
      {
        if (cookies)
        {
          g_list_free_full(cookies, reinterpret_cast<GDestroyNotify>(soup_cookie_free));
        }
        if (error)
        {
          g_error_free(error);
        }
        if (operation->owner && state && state->alive)
        {
          operation->owner->complete(
            operation,
            active && operation->timed_out
              ? inja::json{
                  { "ok", true },
                  { "result", {
                      { "status", 0 },
                      { "statusText", "" },
                      { "responseHeaders", "" },
                      { "responseText", "" },
                      { "finalUrl", "" },
                      { "timedOut", true },
                    } },
                }
              : failure("Userscripts were reloaded.")
          );
          operation->owner->forget_xhr(operation);
        } else {
          operation->replied = true;
        }
        return;
      }
      if (error)
      {
        g_error_free(error);
      }
      if (cookies && operation->message && operation->owner)
      {
        apply_cookies(operation->message, operation->owner->soup, cookies);
        g_list_free_full(cookies, reinterpret_cast<GDestroyNotify>(soup_cookie_free));
      }
      operation->owner->send_xhr(operation);
    }
  }

  void
  GmBridge::Private::send_xhr(const std::shared_ptr<XhrOp>& operation)
  {
    if (!operation || !soup || !operation->message)
    {
      return;
    }

    auto* holder = new std::shared_ptr<XhrOp>(operation);

    soup_session_send_and_read_async(
      soup,
      operation->message,
      G_PRIORITY_DEFAULT,
      operation->cancellable,
      on_xhr_done,
      holder
    );
  }

  void
  GmBridge::Private::finish_xhr(
    const std::shared_ptr<XhrOp>& operation,
    GBytes* bytes,
    GError* error
  )
  {
    if (!xhr_active(operation))
    {
      if (bytes)
      {
        g_bytes_unref(bytes);
      }
      if (error)
      {
        g_error_free(error);
      }
      operation->replied = true;
      return;
    }
    if (operation->timed_out ||
        (error && g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)))
    {
      if (bytes)
      {
        g_bytes_unref(bytes);
      }
      if (error)
      {
        g_error_free(error);
      }
      complete(
        operation,
        {
          { "ok", true },
          { "result", {
              { "status", 0 },
              { "statusText", "" },
              { "responseHeaders", "" },
              { "responseText", "" },
              { "finalUrl", "" },
              { "timedOut", true },
            } },
        }
      );
      return;
    }
    if (error || !bytes)
    {
      const std::string message = error ? error->message : "Network error";

      if (error)
      {
        g_error_free(error);
      }
      if (bytes)
      {
        g_bytes_unref(bytes);
      }
      complete(
        operation,
        {
          { "ok", true },
          { "result", {
              { "status", 0 },
              { "statusText", "" },
              { "responseHeaders", "" },
              { "responseText", "" },
              { "finalUrl", "" },
              { "networkError", message },
            } },
        }
      );
      return;
    }

    gsize size = 0;
    const auto* data = static_cast<const char*>(g_bytes_get_data(bytes, &size));
    auto* message = operation->message;
    const auto status = static_cast<int>(soup_message_get_status(message));
    const auto* reason = soup_message_get_reason_phrase(message);
    std::string headers;
    std::string final_url;

    soup_message_headers_foreach(
      soup_message_get_response_headers(message),
      append_response_header,
      &headers
    );
    if (auto* uri = soup_message_get_uri(message))
    {
      auto* text = g_uri_to_string(uri);

      if (text)
      {
        final_url = text;
        g_free(text);
      }
    }
    if (
      !final_url.empty() &&
      !userscript::connect_allowed(
        operation->connect,
        final_url,
        operation->page_url
      )
    )
    {
      g_bytes_unref(bytes);
      complete(
        operation,
        failure("Redirect target is not allowed by @connect.")
      );
      return;
    }
    if (size > max_remote_bytes)
    {
      g_bytes_unref(bytes);
      complete(operation, failure("Response exceeds 8 MiB."));
      return;
    }
    if (!operation->anonymous && operation->cookies)
    {
      auto* parsed = soup_cookies_from_response(message);

      for (auto* item = parsed; item; item = item->next)
      {
        webkit_cookie_manager_add_cookie(
          operation->cookies,
          static_cast<SoupCookie*>(item->data),
          nullptr,
          nullptr,
          nullptr
        );
      }
      soup_cookies_free(parsed);
    }

    inja::json result = {
      { "status", status },
      { "statusText", reason ? reason : "" },
      { "responseHeaders", headers },
      { "finalUrl", final_url },
      { "responseText", "" },
    };

    if (operation->response_type == "arraybuffer")
    {
      auto* encoded = g_base64_encode(
        reinterpret_cast<const guchar*>(data),
        size
      );

      result["responseBase64"] = encoded ? encoded : "";
      g_free(encoded);
    } else {
      g_autofree char* text = g_utf8_make_valid(data, static_cast<gssize>(size));

      result["responseText"] = text ? text : "";
    }
    g_bytes_unref(bytes);
    complete(operation, { { "ok", true }, { "result", std::move(result) } });
  }

  namespace
  {
    void
    on_xhr_done(GObject* source, GAsyncResult* result, gpointer user_data)
    {
      auto holder = std::unique_ptr<std::shared_ptr<GmBridge::Private::XhrOp>>(
        static_cast<std::shared_ptr<GmBridge::Private::XhrOp>*>(user_data)
      );
      auto operation = *holder;
      GError* error = nullptr;
      auto* bytes = soup_session_send_and_read_finish(
        SOUP_SESSION(source),
        result,
        &error
      );
      const auto state = operation->state.lock();

      if (!state || !state->alive || !operation->owner ||
          !operation->owner->xhr_active(operation))
      {
        if (bytes)
        {
          g_bytes_unref(bytes);
        }
        if (error)
        {
          g_error_free(error);
        }
        operation->replied = true;
        return;
      }
      operation->owner->finish_xhr(operation, bytes, error);
      operation->owner->forget_xhr(operation);
    }
  }

  void
  GmBridge::Private::start_xhr(
    JSCContext* context,
    WebKitScriptMessageReply* reply,
    const inja::json& details,
    const std::vector<std::string>& connect
  )
  {
    if (!details.is_object())
    {
      reply_now(context, reply, failure("GM.xmlHttpRequest requires a details object."));
      return;
    }

    std::string method = "GET";
    std::string url;
    std::string response_type = "text";
    std::string page_url;
    std::string body;
    std::string content_type;
    bool has_body = false;
    bool anonymous = false;
    int timeout_ms = 0;

    if (details.contains("method") && details["method"].is_string())
    {
      method = ascii_upper(details["method"].get<std::string>());
    }
    if (details.contains("url") && details["url"].is_string())
    {
      url = details["url"].get<std::string>();
    }
    if (details.contains("responseType") && details["responseType"].is_string())
    {
      response_type = details["responseType"].get<std::string>();
    }
    if (details.contains("pageUrl") && details["pageUrl"].is_string())
    {
      page_url = details["pageUrl"].get<std::string>();
    }
    if (details.contains("anonymous") && details["anonymous"].is_boolean())
    {
      anonymous = details["anonymous"].get<bool>();
    }
    if (details.contains("timeout") && details["timeout"].is_number())
    {
      const auto timeout = details["timeout"].get<double>();

      if (timeout > 0 && timeout <= max_timeout_ms)
      {
        timeout_ms = static_cast<int>(timeout);
      }
    }
    if (!allowed_method(method))
    {
      reply_now(context, reply, failure("Unsupported HTTP method."));
      return;
    }
    if (
      response_type != "text" &&
      response_type != "json" &&
      response_type != "arraybuffer"
    )
    {
      reply_now(context, reply, failure("Unsupported responseType."));
      return;
    }
    if (!userscript::connect_allowed(connect, url, page_url))
    {
      reply_now(context, reply, failure("URL is not allowed by @connect."));
      return;
    }

    auto* message = soup_message_new(method.c_str(), url.c_str());

    if (!message)
    {
      reply_now(context, reply, failure("Invalid URL."));
      return;
    }
    if (details.contains("headers") && details["headers"].is_object())
    {
      auto* headers = soup_message_get_request_headers(message);

      for (const auto& [name, value] : details["headers"].items())
      {
        if (!value.is_string() || forbidden_header(name))
        {
          continue;
        }
        if (ascii_lower(name) == "content-type")
        {
          content_type = value.get<std::string>();
          continue;
        }
        soup_message_headers_append(
          headers,
          name.c_str(),
          value.get<std::string>().c_str()
        );
      }
    }
    if (details.contains("data") && !details["data"].is_null())
    {
      has_body = true;
      if (details["data"].is_string())
      {
        body = details["data"].get<std::string>();
      } else {
        body = details["data"].dump();
      }
    }
    if (has_body)
    {
      auto* bytes = g_bytes_new(body.data(), body.size());

      soup_message_set_request_body_from_bytes(
        message,
        content_type.empty() ? nullptr : content_type.c_str(),
        bytes
      );
      g_bytes_unref(bytes);
    }
    if (anonymous)
    {
      soup_message_disable_feature(message, SOUP_TYPE_COOKIE_JAR);
    }

    auto operation = std::make_shared<XhrOp>();

    operation->state = state;
    operation->owner = this;
    operation->generation = generation;
    operation->anonymous = anonymous;
    operation->cancellable = g_cancellable_new();
    operation->message = message;
    operation->reply = webkit_script_message_reply_ref(reply);
    operation->context = JSC_CONTEXT(g_object_ref(context));
    operation->cookies = anonymous || !session
      ? nullptr
      : webkit_network_session_get_cookie_manager(session);
    operation->response_type = response_type;
    operation->connect = connect;
    operation->page_url = page_url;
    requests.push_back(operation);
    if (timeout_ms > 0)
    {
      auto* timeout = new TimeoutData;

      timeout->operation = operation;
      operation->timeout_data = timeout;
      operation->timeout_id = g_timeout_add(
        static_cast<guint>(timeout_ms),
        on_xhr_timeout,
        timeout
      );
    }
    if (anonymous || !operation->cookies)
    {
      send_xhr(operation);
      return;
    }

    auto* holder = new std::shared_ptr<XhrOp>(operation);

    webkit_cookie_manager_get_cookies(
      operation->cookies,
      url.c_str(),
      operation->cancellable,
      on_xhr_cookies,
      holder
    );
  }

  void
  GmBridge::Private::handle_message(
    LiveScript& script,
    JSCValue* value,
    WebKitScriptMessageReply* reply
  )
  {
    g_autofree char* json = jsc_value_to_json(value, 0);
    auto message = json
      ? inja::json::parse(json, nullptr, false)
      : inja::json(inja::json::value_t::discarded);

    if (
      message.is_discarded() ||
      !message.is_object() ||
      !message.contains("method") ||
      !message["method"].is_string()
    )
    {
      reply_now(value, reply, failure("Invalid GM message."));
      return;
    }

    const auto method = message["method"].get<std::string>();
    const auto args = message.contains("args") && message["args"].is_array()
      ? message["args"]
      : inja::json::array();
    const auto require_grant = [&](Grant grant, const char* name) -> bool
    {
      if (has_grant(script.grants, grant))
      {
        return true;
      }
      reply_now(value, reply, failure(std::string(name) + " is not granted."));
      return false;
    };

    if (method == "getValue")
    {
      if (!require_grant(Grant::GetValue, "GM.getValue"))
      {
        return;
      }
      if (args.empty() || !args[0].is_string())
      {
        reply_now(value, reply, failure("GM.getValue requires a string key."));
        return;
      }

      const auto key = args[0].get<std::string>();
      const auto stored = store.get(script.id, key);
      inja::json body = { { "ok", true }, { "found", stored.has_value() } };

      if (stored)
      {
        body["result"] = *stored;
      }
      reply_now(value, reply, body);
      return;
    }
    if (method == "setValue")
    {
      if (!require_grant(Grant::SetValue, "GM.setValue"))
      {
        return;
      }
      if (args.empty() || !args[0].is_string() || args.size() < 2)
      {
        reply_now(value, reply, failure("GM.setValue requires a key and a value."));
        return;
      }
      if (args[1].dump().size() > max_value_bytes)
      {
        reply_now(value, reply, failure("GM.setValue value is too large."));
        return;
      }
      if (!store.set(script.id, args[0].get<std::string>(), args[1]))
      {
        reply_now(value, reply, failure("Failed to store GM value."));
        return;
      }
      reply_now(value, reply, { { "ok", true } });
      return;
    }
    if (method == "deleteValue")
    {
      if (!require_grant(Grant::DeleteValue, "GM.deleteValue"))
      {
        return;
      }
      if (args.empty() || !args[0].is_string())
      {
        reply_now(value, reply, failure("GM.deleteValue requires a string key."));
        return;
      }
      if (!store.erase(script.id, args[0].get<std::string>()))
      {
        reply_now(value, reply, failure("Failed to delete GM value."));
        return;
      }
      reply_now(value, reply, { { "ok", true } });
      return;
    }
    if (method == "listValues")
    {
      if (!require_grant(Grant::ListValues, "GM.listValues"))
      {
        return;
      }
      reply_now(
        value,
        reply,
        { { "ok", true }, { "result", store.list(script.id) } }
      );
      return;
    }
    if (method == "xmlHttpRequest")
    {
      if (!require_grant(Grant::XmlHttpRequest, "GM.xmlHttpRequest"))
      {
        return;
      }
      if (args.empty() || !args[0].is_object())
      {
        reply_now(
          value,
          reply,
          failure("GM.xmlHttpRequest requires a details object.")
        );
        return;
      }
      start_xhr(
        jsc_value_get_context(value),
        reply,
        args[0],
        script.connect
      );
      return;
    }
    if (method == "notification")
    {
      if (!require_grant(Grant::Notification, "GM.notification"))
      {
        return;
      }

      const auto text = args.size() > 0 && args[0].is_string()
        ? args[0].get<std::string>()
        : std::string();
      const auto title = args.size() > 1 && args[1].is_string()
        ? args[1].get<std::string>()
        : std::string();

      if (text.empty() && title.empty())
      {
        reply_now(value, reply, failure("GM.notification requires text."));
        return;
      }
      if (!hooks.notify || !hooks.notify(title, text))
      {
        reply_now(value, reply, failure("Notification is unavailable."));
        return;
      }
      reply_now(value, reply, { { "ok", true } });
      return;
    }
    if (method == "openInTab")
    {
      if (!require_grant(Grant::OpenInTab, "GM.openInTab"))
      {
        return;
      }
      if (args.empty() || !args[0].is_string())
      {
        reply_now(value, reply, failure("GM.openInTab requires a URL."));
        return;
      }

      const auto url = args[0].get<std::string>();
      GError* error = nullptr;
      auto* uri = g_uri_parse(url.c_str(), G_URI_FLAGS_NONE, &error);
      const auto focus = args.size() < 2 || !args[1].is_boolean() || args[1].get<bool>();

      if (!uri)
      {
        if (error)
        {
          g_error_free(error);
        }
        reply_now(value, reply, failure("GM.openInTab URL is invalid."));
        return;
      }

      const auto* scheme = g_uri_get_scheme(uri);

      if (!scheme || !allowed_tab_scheme(scheme))
      {
        g_uri_unref(uri);
        reply_now(value, reply, failure("GM.openInTab URL scheme is not allowed."));
        return;
      }
      g_uri_unref(uri);
      if (!hooks.open_tab || !hooks.open_tab(url, focus))
      {
        reply_now(value, reply, failure("No browser window is available."));
        return;
      }
      reply_now(value, reply, { { "ok", true } });
      return;
    }
    if (method == "setClipboard")
    {
      if (!require_grant(Grant::SetClipboard, "GM.setClipboard"))
      {
        return;
      }

      const auto text = args.size() > 0 && args[0].is_string()
        ? args[0].get<std::string>()
        : std::string();

      if (text.size() > max_clipboard_bytes)
      {
        reply_now(value, reply, failure("Clipboard text is too large."));
        return;
      }
      if (!hooks.set_clipboard || !hooks.set_clipboard(text))
      {
        reply_now(value, reply, failure("Clipboard is unavailable."));
        return;
      }
      reply_now(value, reply, { { "ok", true } });
      return;
    }
    if (method == "registerMenuCommand")
    {
      if (!require_grant(Grant::RegisterMenuCommand, "GM.registerMenuCommand"))
      {
        return;
      }
      if (args.empty() || !args[0].is_string() || args[0].get<std::string>().empty())
      {
        reply_now(value, reply, failure("GM.registerMenuCommand requires a name."));
        return;
      }

      const auto name = args[0].get<std::string>();
      auto access_key = args.size() > 1 && args[1].is_string()
        ? args[1].get<std::string>()
        : std::string();

      if (access_key.size() > 32)
      {
        access_key.resize(32);
      }
      std::erase_if(
        menu_entries,
        [&](const MenuEntry& entry)
        {
          return entry.script_id == script.id && entry.item.name == name;
        }
      );

      MenuEntry entry;

      entry.script_id = script.id;
      entry.item.script_name = script.name;
      entry.item.name = name;
      entry.item.access_key = access_key;
      entry.item.world_name = script.world;
      entry.item.invoke_script =
        "globalThis.__selainGmInvoke(" + json_for_js(name) + ");";
      menu_entries.push_back(std::move(entry));
      reply_now(value, reply, { { "ok", true } });
      return;
    }

    reply_now(value, reply, failure("Unknown GM method."));
  }

  namespace
  {
    gboolean
    on_gm_message(
      WebKitUserContentManager*,
      JSCValue* value,
      WebKitScriptMessageReply* reply,
      gpointer user_data
    )
    {
      auto* script = static_cast<GmBridge::Private::LiveScript*>(user_data);

      if (!script || !script->owner)
      {
        webkit_script_message_reply_return_error_message(
          reply,
          "GM bridge is unavailable."
        );
        return TRUE;
      }
      script->owner->handle_message(*script, value, reply);

      return TRUE;
    }
  }

  GmInjection
  GmBridge::Private::prepare(
    const userscript::ParsedScript& script,
    const std::filesystem::path& path
  )
  {
    GmInjection injection;
    const auto absolute = canonical_script_path(path);

    injection.script_id = userscript::make_script_id(
      absolute.string(),
      script.script_namespace,
      script.name
    );
    injection.sandboxed = script.is_sandboxed();
    injection.world_name = injection.sandboxed
      ? userscript::script_world_name(injection.script_id)
      : std::string();

    std::vector<std::string> requires_source;
    std::vector<std::pair<std::string, std::string>> resource_urls;
    const auto cache_dir = data_root / injection.script_id / "cache";

    requires_source.reserve(script.require_urls.size());
    for (const auto& url : script.require_urls)
    {
      const auto fetched = fetch_remote(cache_dir, url);

      if (!fetched.error.empty())
      {
        injection.warnings.push_back(
          "Failed to fetch @require " + url + ": " + fetched.error
        );
      }
      if (fetched.error.empty() || fetched.from_cache)
      {
        if (!g_utf8_validate(
              fetched.bytes.data(),
              static_cast<gssize>(fetched.bytes.size()),
              nullptr
            ))
        {
          injection.warnings.push_back(
            "@require is not valid UTF-8: " + url
          );
          continue;
        }
        requires_source.push_back(fetched.bytes);
      }
    }
    if (script.has_grant(Grant::GetResourceUrl))
    {
      for (const auto& resource : script.resources)
      {
        const auto fetched = fetch_remote(cache_dir, resource.url);

        if (!fetched.error.empty())
        {
          injection.warnings.push_back(
            "Failed to fetch @resource " + resource.name + ": " + fetched.error
          );
        }
        if (fetched.error.empty() || fetched.from_cache)
        {
          auto mime = fetched.content_type.empty()
            ? std::string("application/octet-stream")
            : fetched.content_type;

          resource_urls.emplace_back(
            resource.name,
            data_url(mime, fetched.bytes)
          );
        }
      }
    }
    injection.source = userscript::build_injection_source(
      script,
      injection.script_id,
      SELAIN_VERSION,
      requires_source,
      resource_urls
    );

    return injection;
  }

  void
  GmBridge::Private::register_script(
    WebKitUserContentManager* manager,
    const userscript::ParsedScript& script,
    const std::filesystem::path& path,
    const GmInjection& injection
  )
  {
    auto installed = std::make_unique<LiveScript>();

    installed->owner = this;
    installed->id = injection.script_id;
    installed->name = script.name;
    installed->path = path.string();
    installed->sandboxed = injection.sandboxed;
    installed->world = injection.world_name;
    installed->handler = userscript::script_handler_name(injection.script_id);
    installed->grants = script.grants;
    installed->grant_names = script.grant_names;
    installed->connect = script.connect;
    installed->warnings = script.warnings;
    installed->warnings.insert(
      installed->warnings.end(),
      injection.warnings.begin(),
      injection.warnings.end()
    );
    if (installed->sandboxed && manager)
    {
      const auto detail = std::string(
        "script-message-with-reply-received::"
      ) + installed->handler;
      auto* raw = installed.get();

      raw->signal_id = g_signal_connect(
        manager,
        detail.c_str(),
        G_CALLBACK(on_gm_message),
        raw
      );
      if (!webkit_user_content_manager_register_script_message_handler_with_reply(
            manager,
            raw->handler.c_str(),
            raw->world.c_str()
          ))
      {
        g_warning(
          "Selain: failed to register GM bridge for %s",
          path.c_str()
        );
        if (raw->signal_id != 0)
        {
          g_signal_handler_disconnect(manager, raw->signal_id);
          raw->signal_id = 0;
        }
      }
    }
    scripts.push_back(std::move(installed));
  }

  void
  GmBridge::Private::reset(WebKitUserContentManager* manager)
  {
    ++generation;
    auto pending = std::move(requests);

    requests.clear();
    for (const auto& operation : pending)
    {
      if (operation->cancellable)
      {
        g_cancellable_cancel(operation->cancellable);
      }
    }
    if (manager)
    {
      for (const auto& script : scripts)
      {
        if (script->signal_id != 0)
        {
          g_signal_handler_disconnect(manager, script->signal_id);
          script->signal_id = 0;
        }
        if (script->sandboxed && !script->handler.empty())
        {
          webkit_user_content_manager_unregister_script_message_handler(
            manager,
            script->handler.c_str(),
            script->world.c_str()
          );
        }
      }
    }
    scripts.clear();
    menu_entries.clear();
  }

  userscript::UserscriptDataClear
  GmBridge::Private::clear_data(std::string_view selector)
  {
    const auto wanted = trim_copy(selector);

    if (wanted.empty())
    {
      return userscript::UserscriptDataClear::NotFound;
    }
    if (wanted == "*")
    {
      store.clear_all();
      return userscript::UserscriptDataClear::Cleared;
    }
    if (userscript::GmValueStore::valid_script_id(wanted))
    {
      const auto live = std::any_of(
        scripts.begin(),
        scripts.end(),
        [&wanted](const std::unique_ptr<LiveScript>& script)
        {
          return script->id == wanted;
        }
      );

      if (!live && !store.has_values(wanted))
      {
        return userscript::UserscriptDataClear::NotFound;
      }
      store.clear_script(wanted);
      return userscript::UserscriptDataClear::Cleared;
    }

    const LiveScript* named = nullptr;
    int named_count = 0;

    for (const auto& script : scripts)
    {
      if (script->name == wanted)
      {
        named = script.get();
        ++named_count;
      }
    }
    if (named_count > 1)
    {
      return userscript::UserscriptDataClear::Ambiguous;
    }
    if (named_count == 1)
    {
      store.clear_script(named->id);
      return userscript::UserscriptDataClear::Cleared;
    }
    if (wanted.size() >= 8)
    {
      const LiveScript* prefixed = nullptr;
      int prefix_count = 0;

      for (const auto& script : scripts)
      {
        if (script->id.starts_with(wanted))
        {
          prefixed = script.get();
          ++prefix_count;
        }
      }
      if (prefix_count > 1)
      {
        return userscript::UserscriptDataClear::Ambiguous;
      }
      if (prefix_count == 1)
      {
        store.clear_script(prefixed->id);
        return userscript::UserscriptDataClear::Cleared;
      }
    }

    return userscript::UserscriptDataClear::NotFound;
  }

  GmBridge::GmBridge(
    std::filesystem::path data_root,
    WebKitNetworkSession* session
  )
    : m_private(std::make_unique<Private>(std::move(data_root), session))
  {}

  GmBridge::~GmBridge() = default;

  void
  GmBridge::set_ui_hooks(userscript::GmUiHooks hooks)
  {
    m_private->hooks = std::move(hooks);
  }

  void
  GmBridge::reset(WebKitUserContentManager* manager)
  {
    m_private->reset(manager);
  }

  GmInjection
  GmBridge::prepare(
    const userscript::ParsedScript& script,
    const std::filesystem::path& path
  )
  {
    return m_private->prepare(script, path);
  }

  void
  GmBridge::register_script(
    WebKitUserContentManager* manager,
    const userscript::ParsedScript& script,
    const std::filesystem::path& path,
    const GmInjection& injection
  )
  {
    m_private->register_script(manager, script, path, injection);
  }

  std::vector<userscript::UserscriptStatus>
  GmBridge::status() const
  {
    std::vector<userscript::UserscriptStatus> listed;

    listed.reserve(m_private->scripts.size());
    for (const auto& script : m_private->scripts)
    {
      userscript::UserscriptStatus status;

      status.name = script->name;
      status.script_id = script->id;
      status.path = script->path;
      status.sandboxed = script->sandboxed;
      status.grants = script->grant_names;
      status.warnings = script->warnings;
      listed.push_back(std::move(status));
    }

    return listed;
  }

  std::vector<userscript::UserscriptMenuItem>
  GmBridge::menu() const
  {
    std::vector<userscript::UserscriptMenuItem> listed;

    listed.reserve(m_private->menu_entries.size());
    for (const auto& entry : m_private->menu_entries)
    {
      listed.push_back(entry.item);
    }

    return listed;
  }

  userscript::UserscriptDataClear
  GmBridge::clear_data(std::string_view selector)
  {
    return m_private->clear_data(selector);
  }
}
