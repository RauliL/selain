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
#include <cstring>
#include <fstream>
#include <iterator>
#include <cmrc/cmrc.hpp>
#include <glibmm.h>
#include <inja/json.hpp>
#include <jsc/jsc.h>

#include <selain/adblock/easylist.hpp>
#include <selain/adblock/engine.hpp>
#include <selain/config.hpp>
#include <selain/utils/fs.hpp>
#include <selain/webkit/context.hpp>

CMRC_DECLARE(selain::rc);

namespace selain::webkit
{
  struct LoadJob
  {
    Glib::RefPtr<Context> context;
    WebKitUserContentManager* manager{nullptr};
    std::vector<WebKitUserContentFilter*>* filters{nullptr};
    WebKitUserContentFilterStore* store{nullptr};
    GBytes* bytes{nullptr};
    std::string identifier;
    std::filesystem::path source_path;
    std::filesystem::path meta_path;
    std::string fingerprint;
  };

  namespace
  {
    constexpr const char* cosmetic_world = "selain-adblock";
    constexpr const char* cosmetic_handler = "selainAdblock";
    constexpr const char* engine_cache_version = "2";

    [[nodiscard]] inline std::filesystem::path
    meta_directory()
    {
      return std::filesystem::path(Glib::build_filename(
        Glib::get_user_cache_dir(),
        "selain",
        "blocklists"
      ));
    }

    [[nodiscard]] inline std::filesystem::path
    meta_path_for(std::string_view identifier)
    {
      return meta_directory() / (std::string(identifier) + ".meta");
    }

    [[nodiscard]] std::filesystem::path
    engine_cache_directory()
    {
      return std::filesystem::path(Glib::build_filename(
        Glib::get_user_cache_dir(),
        "selain",
        "adblock"
      ));
    }

    [[nodiscard]] std::filesystem::path
    engine_cache_path()
    {
      return engine_cache_directory() / "engine.bin";
    }

    [[nodiscard]] std::filesystem::path
    engine_meta_path()
    {
      return engine_cache_directory() / "engine.meta";
    }

    [[nodiscard]] std::string
    source_fingerprint(const std::filesystem::path& path)
    {
      const auto size = std::filesystem::file_size(path);
      const auto mtime = std::filesystem::last_write_time(path);
      const auto mtime_count = std::chrono::duration_cast<std::chrono::seconds>(
        mtime.time_since_epoch()
      ).count();

      return std::to_string(size) + ':' + std::to_string(mtime_count);
    }

    [[nodiscard]] bool
    meta_matches(const std::filesystem::path& meta_path, std::string_view fingerprint)
    {
      std::ifstream input(meta_path);
      std::string stored;

      if (!input)
      {
        return false;
      }
      std::getline(input, stored);
      input.close();

      return stored == fingerprint;
    }

    void
    write_meta(const std::filesystem::path& meta_path, std::string_view fingerprint)
    {
      std::error_code ec;
      std::filesystem::create_directories(meta_path.parent_path(), ec);
      std::ofstream output(meta_path, std::ios::trunc);

      if (output)
      {
        output << fingerprint << '\n';
        output.close();
      }
    }

    [[nodiscard]] std::vector<std::uint8_t>
    read_binary(const std::filesystem::path& path)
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

    bool
    write_binary(
      const std::filesystem::path& path,
      const std::vector<std::uint8_t>& data
    )
    {
      std::error_code ec;
      std::filesystem::create_directories(path.parent_path(), ec);
      std::ofstream output(path, std::ios::binary | std::ios::trunc);
      if (!output)
      {
        return false;
      }
      output.write(
        reinterpret_cast<const char*>(data.data()),
        static_cast<std::streamsize>(data.size())
      );
      return static_cast<bool>(output);
    }

    [[nodiscard]] bool
    extension_exists(const std::filesystem::path& directory)
    {
      std::error_code ec;
      return std::filesystem::exists(
        directory / "libselain-web-process.so",
        ec
      );
    }

    [[nodiscard]] std::filesystem::path
    executable_directory()
    {
      std::error_code ec;
      const auto exe = std::filesystem::read_symlink("/proc/self/exe", ec);
      if (ec)
      {
        return {};
      }
      return exe.parent_path();
    }

    [[nodiscard]] std::filesystem::path
    web_process_extensions_directory()
    {
      if (const auto* env = g_getenv("SELAIN_WEB_PROCESS_EXTENSIONS_DIR"))
      {
        return env;
      }

      const auto exe_dir = executable_directory();
      if (!exe_dir.empty())
      {
        const auto installed =
          exe_dir.parent_path() / "lib" / "selain" / "web-process-extensions";
        if (extension_exists(installed))
        {
          return installed;
        }
        if (extension_exists(exe_dir))
        {
          return exe_dir;
        }
      }

#ifdef SELAIN_WEB_PROCESS_EXTENSIONS_DIR
      const std::filesystem::path build_dir = SELAIN_WEB_PROCESS_EXTENSIONS_DIR;
      if (extension_exists(build_dir))
      {
        return build_dir;
      }
#endif
      return {};
    }

    void
    register_adblock_sandbox_paths(WebKitWebContext* context)
    {
      const auto directory = web_process_extensions_directory();
      if (!directory.empty())
      {
        webkit_web_context_add_path_to_sandbox(
          context,
          directory.c_str(),
          TRUE
        );
      }

      std::error_code ec;
      std::filesystem::create_directories(engine_cache_directory(), ec);
      const auto cache_dir = engine_cache_directory().string();
      webkit_web_context_add_path_to_sandbox(
        context,
        cache_dir.c_str(),
        TRUE
      );
    }

    void
    configure_web_process_extensions(
      WebKitWebContext* context,
      bool adblock_enabled
    )
    {
      const auto directory = web_process_extensions_directory();
      if (directory.empty())
      {
        g_warning("Selain: web process extension directory was not found.");
        return;
      }

      webkit_web_context_set_web_process_extensions_directory(
        context,
        directory.c_str()
      );

      const auto engine_path = engine_cache_path().string();
      webkit_web_context_set_web_process_extensions_initialization_user_data(
        context,
        g_variant_new(
          "(sb)",
          engine_path.c_str(),
          adblock_enabled ? TRUE : FALSE
        )
      );
    }

    void
    remember_filter(LoadJob* job, WebKitUserContentFilter* filter)
    {
      const auto* id = webkit_user_content_filter_get_identifier(filter);
      auto& filters = *job->filters;

      for (auto& slot : filters)
      {
        if (!std::strcmp(webkit_user_content_filter_get_identifier(slot), id))
        {
          if (job->manager)
          {
            webkit_user_content_manager_remove_filter_by_id(job->manager, id);
          }
          webkit_user_content_filter_unref(slot);
          slot = filter;
          if (job->context->get_adblock_enabled() && job->manager)
          {
            webkit_user_content_manager_add_filter(job->manager, filter);
          }
          return;
        }
      }

      filters.push_back(filter);
      if (job->context->get_adblock_enabled() && job->manager)
      {
        webkit_user_content_manager_add_filter(job->manager, filter);
      }
    }

    void destroy_job(LoadJob* job);

    void
    compile_and_save(LoadJob* job)
    {
      const auto json = selain::utils::fs::read_file(job->source_path);

      if (json == "[]" || json.empty())
      {
        destroy_job(job);
        return;
      }

      auto* owned = new std::string(json);
      job->bytes = g_bytes_new_with_free_func(
        owned->data(),
        static_cast<gsize>(owned->size()),
        [](gpointer data) {
          delete static_cast<std::string*>(data);
        },
        owned
      );

      ::webkit_user_content_filter_store_save(
        job->store,
        job->identifier.c_str(),
        job->bytes,
        nullptr,
        [](GObject* source, GAsyncResult* result, gpointer user_data) {
          auto* job = static_cast<LoadJob*>(user_data);
          GError* error = nullptr;
          auto* filter = webkit_user_content_filter_store_save_finish(
            WEBKIT_USER_CONTENT_FILTER_STORE(source),
            result,
            &error
          );

          if (filter)
          {
            remember_filter(job, filter);
            write_meta(job->meta_path, job->fingerprint);
          } else {
            g_warning(
              "Selain: failed to compile content filter '%s': %s",
              job->identifier.c_str(),
              error ? error->message : "unknown error"
            );
            if (error)
            {
              g_error_free(error);
            }
          }
          destroy_job(job);
        },
        job
      );
    }

    void
    destroy_job(LoadJob* job)
    {
      g_clear_pointer(&job->bytes, g_bytes_unref);
      g_object_unref(job->store);
      delete job;
    }

    void
    on_filter_loaded(
      GObject* source,
      GAsyncResult* result,
      gpointer user_data
    )
    {
      auto* job = static_cast<LoadJob*>(user_data);
      GError* error = nullptr;
      auto* filter = webkit_user_content_filter_store_load_finish(
        WEBKIT_USER_CONTENT_FILTER_STORE(source),
        result,
        &error
      );

      if (filter)
      {
        remember_filter(job, filter);
        destroy_job(job);
        return;
      }

      if (error)
      {
        g_error_free(error);
      }

      compile_and_save(job);
    }

    [[nodiscard]] inline std::string
    identifier_for_path(const std::filesystem::path& path)
    {
      return path.filename().string();
    }

    void
    load_json_filter(
      Context& context,
      WebKitUserContentManager* manager,
      std::vector<WebKitUserContentFilter*>* filters,
      WebKitUserContentFilterStore* store,
      const std::filesystem::path& path,
      std::string_view identifier
    )
    {
      std::string fingerprint;

      try
      {
        fingerprint = source_fingerprint(path);
      }
      catch (const std::exception& ex)
      {
        g_warning(
          "Selain: failed to stat blocklist '%s': %s",
          path.c_str(),
          ex.what()
        );
        return;
      }

      context.reference();

      auto* job = new LoadJob{};
      job->context = Glib::make_refptr_for_instance(&context);
      job->manager = manager;
      job->filters = filters;
      job->store = WEBKIT_USER_CONTENT_FILTER_STORE(g_object_ref(store));
      job->identifier = std::string(identifier);
      job->source_path = path;
      job->meta_path = meta_path_for(identifier);
      job->fingerprint = std::move(fingerprint);

      if (meta_matches(job->meta_path, job->fingerprint))
      {
        webkit_user_content_filter_store_load(
          store,
          job->identifier.c_str(),
          nullptr,
          on_filter_loaded,
          job
        );
        return;
      }

      compile_and_save(job);
    }

    [[nodiscard]] std::filesystem::path
    blocklists_directory()
    {
      return std::filesystem::path(Glib::build_filename(
        Glib::get_user_config_dir(),
        "selain",
        "blocklists"
      ));
    }

    [[nodiscard]] std::filesystem::path
    filter_store_directory()
    {
      return std::filesystem::path(Glib::build_filename(
        Glib::get_user_cache_dir(),
        "selain",
        "content-filters"
      ));
    }

    [[nodiscard]] std::vector<std::filesystem::path>
    collect_blocklist_files()
    {
      std::vector<std::filesystem::path> files;
      const auto directory = blocklists_directory();
      std::error_code ec;

      if (!std::filesystem::exists(directory, ec) ||
          !std::filesystem::is_directory(directory, ec))
      {
        return files;
      }

      for (const auto& entry : std::filesystem::directory_iterator(directory, ec))
      {
        if (ec)
        {
          break;
        }
        if (!entry.is_regular_file(ec) || ec)
        {
          continue;
        }
        const auto name = entry.path().filename().string();
        if (name.empty() || name.front() == '.')
        {
          continue;
        }
        files.push_back(entry.path());
      }

      std::sort(files.begin(), files.end());
      return files;
    }

    void
    reply_json(
      JSCValue* request,
      WebKitScriptMessageReply* reply,
      const std::string& json
    )
    {
      auto* context = jsc_value_get_context(request);
      auto* value = context ? jsc_value_new_from_json(context, json.c_str()) : nullptr;
      if (!value)
      {
        webkit_script_message_reply_return_error_message(
          reply,
          "Failed to encode adblock reply."
        );
        return;
      }
      webkit_script_message_reply_return_value(reply, value);
      g_object_unref(value);
    }

    [[nodiscard]] std::vector<std::string>
    json_string_array(const inja::json& value)
    {
      std::vector<std::string> out;
      if (!value.is_array())
      {
        return out;
      }
      for (const auto& item : value)
      {
        if (item.is_string())
        {
          out.push_back(item.get<std::string>());
        }
      }
      return out;
    }
  }

  void
  Context::notify_adblock_web_process()
  {
    if (!m_context)
    {
      return;
    }

    auto* enabled = webkit_user_message_new(
      "selain-adblock-set-enabled",
      g_variant_new("(b)", m_adblock_enabled ? TRUE : FALSE)
    );
    webkit_web_context_send_message_to_all_extensions(m_context, enabled);

    const auto path = engine_cache_path().string();
    auto* reload = webkit_user_message_new(
      "selain-adblock-reload",
      g_variant_new("(s)", path.c_str())
    );
    webkit_web_context_send_message_to_all_extensions(m_context, reload);
  }

  void
  Context::apply_adblock_engine(selain::adblock::Engine engine)
  {
    m_adblock_engine = std::move(engine);
    notify_adblock_web_process();
  }

  void
  Context::rebuild_adblock_engine(
    std::vector<selain::adblock::FilterList> lists,
    std::string fingerprint
  )
  {
    if (lists.empty())
    {
      m_adblock_engine = {};
      std::error_code ec;
      std::filesystem::remove(engine_cache_path(), ec);
      std::filesystem::remove(engine_meta_path(), ec);
      notify_adblock_web_process();
      return;
    }

    if (meta_matches(engine_meta_path(), fingerprint))
    {
      auto cached = selain::adblock::Engine::deserialize(
        read_binary(engine_cache_path())
      );
      if (cached.valid())
      {
        apply_adblock_engine(std::move(cached));
        return;
      }
    }

    // Compile on this thread so the first page already has a live engine.
    // A background build raced WebKit startup and skipped cosmetic injection.
    auto serialized = selain::adblock::serialize_lists(lists);
    auto engine = selain::adblock::Engine::deserialize(serialized);
    if (engine.valid() && write_binary(engine_cache_path(), serialized))
    {
      write_meta(engine_meta_path(), fingerprint);
    }
    apply_adblock_engine(std::move(engine));
  }

  void
  Context::setup_adblock()
  {
    if (m_context)
    {
      // Directory and user data must be set before the first load.
      // Sandbox paths are a fatal error after any web process has spawned,
      // so they are registered only once here. Later web processes, such as
      // those created for iframes, still need the directory and user data.
      register_adblock_sandbox_paths(m_context);
      configure_web_process_extensions(m_context, m_adblock_enabled);
      g_signal_connect(
        m_context,
        "initialize-web-process-extensions",
        G_CALLBACK(+[](WebKitWebContext* context, gpointer user_data) {
          auto* self = static_cast<Context*>(user_data);
          configure_web_process_extensions(context, self->m_adblock_enabled);
        }),
        this
      );
    }

    if (!m_user_content_manager)
    {
      return;
    }

    g_signal_connect(
      m_user_content_manager,
      "script-message-with-reply-received::selainAdblock",
      G_CALLBACK(+[](
        WebKitUserContentManager*,
        JSCValue* value,
        WebKitScriptMessageReply* reply,
        gpointer user_data
      ) -> gboolean {
        auto* self = static_cast<Context*>(user_data);
        g_autofree gchar* json = jsc_value_to_json(value, 0);
        if (!json)
        {
          webkit_script_message_reply_return_error_message(
            reply,
            "Invalid adblock message."
          );
          return TRUE;
        }

        const auto message = inja::json::parse(json, nullptr, false);
        if (message.is_discarded() || !message.contains("op") ||
            !message["op"].is_string())
        {
          webkit_script_message_reply_return_error_message(
            reply,
            "Invalid adblock message."
          );
          return TRUE;
        }

        if (!self->m_adblock_enabled)
        {
          const auto op = message["op"].get<std::string>();
          if (op == "generic")
          {
            reply_json(value, reply, "[]");
          } else {
            reply_json(
              value,
              reply,
              "{\"enabled\":false,\"hide_selectors\":[],\"exceptions\":[],"
              "\"generichide\":true}"
            );
          }
          return TRUE;
        }

        if (!self->m_adblock_engine.valid())
        {
          const auto op = message["op"].get<std::string>();
          if (op == "generic")
          {
            reply_json(value, reply, "[]");
          } else {
            reply_json(
              value,
              reply,
              "{\"enabled\":true,\"pending\":true,\"hide_selectors\":[],"
              "\"exceptions\":[],\"generichide\":false}"
            );
          }
          return TRUE;
        }

        const auto op = message["op"].get<std::string>();
        if (op == "resources")
        {
          const auto url = message.contains("url") && message["url"].is_string()
            ? message["url"].get<std::string>()
            : std::string();
          auto resources = inja::json::parse(
            self->m_adblock_engine.cosmetic_resources(url),
            nullptr,
            false
          );
          if (resources.is_discarded() || !resources.is_object())
          {
            resources = inja::json::object();
          }
          resources["enabled"] = true;
          reply_json(value, reply, resources.dump());
          return TRUE;
        }

        if (op == "generic")
        {
          const auto classes = message.contains("classes")
            ? json_string_array(message["classes"])
            : std::vector<std::string>{};
          const auto ids = message.contains("ids")
            ? json_string_array(message["ids"])
            : std::vector<std::string>{};
          const auto exceptions = message.contains("exceptions")
            ? json_string_array(message["exceptions"])
            : std::vector<std::string>{};
          reply_json(
            value,
            reply,
            self->m_adblock_engine.hidden_class_id_selectors(
              classes,
              ids,
              exceptions
            )
          );
          return TRUE;
        }

        webkit_script_message_reply_return_error_message(
          reply,
          "Unknown adblock operation."
        );
        return TRUE;
      }),
      this
    );

    if (!webkit_user_content_manager_register_script_message_handler_with_reply(
          m_user_content_manager,
          cosmetic_handler,
          cosmetic_world
        ))
    {
      g_warning("Selain: failed to register adblock cosmetic handler.");
    }

    auto fs = cmrc::selain::rc::get_filesystem();
    auto file = fs.open("src/webkit/adblock-cosmetics.js");
    m_adblock_cosmetic_source.assign(std::begin(file), std::end(file));
    m_adblock_cosmetic_script = webkit_user_script_new_for_world(
      m_adblock_cosmetic_source.c_str(),
      WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES,
      WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START,
      cosmetic_world,
      nullptr,
      nullptr
    );
    if (m_adblock_cosmetic_script && m_adblock_enabled)
    {
      webkit_user_content_manager_add_script(
        m_user_content_manager,
        m_adblock_cosmetic_script
      );
    }
  }

  void
  Context::set_adblock_enabled(bool enabled)
  {
    if (m_adblock_enabled == enabled)
    {
      return;
    }

    m_adblock_enabled = enabled;

    if (m_user_content_manager)
    {
      if (!enabled)
      {
        webkit_user_content_manager_remove_all_filters(m_user_content_manager);
        if (m_adblock_cosmetic_script)
        {
          webkit_user_content_manager_remove_script(
            m_user_content_manager,
            m_adblock_cosmetic_script
          );
        }
      } else {
        for (auto* filter : m_adblock_filters)
        {
          webkit_user_content_manager_add_filter(m_user_content_manager, filter);
        }
        if (m_adblock_cosmetic_script)
        {
          webkit_user_content_manager_add_script(
            m_user_content_manager,
            m_adblock_cosmetic_script
          );
        }
      }
    }

    notify_adblock_web_process();
  }

  void
  Context::load_blocklist(
    const std::filesystem::path& path,
    std::string_view identifier
  )
  {
    const auto source = selain::utils::fs::read_file(path);
    if (selain::adblock::looks_like_content_blocker_json(source))
    {
      if (!m_user_content_manager)
      {
        return;
      }

      std::error_code ec;
      std::filesystem::create_directories(filter_store_directory(), ec);

      if (!m_adblock_store)
      {
        m_adblock_store = webkit_user_content_filter_store_new(
          filter_store_directory().c_str()
        );
      }

      load_json_filter(
        *this,
        m_user_content_manager,
        &m_adblock_filters,
        m_adblock_store,
        path,
        identifier
      );
      return;
    }

    load_adblock();
  }

  void
  Context::clear_adblock()
  {
    if (m_user_content_manager && m_adblock_enabled)
    {
      webkit_user_content_manager_remove_all_filters(m_user_content_manager);
      if (m_adblock_cosmetic_script)
      {
        webkit_user_content_manager_remove_script(
          m_user_content_manager,
          m_adblock_cosmetic_script
        );
      }
    }
    for (auto* filter : m_adblock_filters)
    {
      webkit_user_content_filter_unref(filter);
    }
    m_adblock_filters.clear();
    g_clear_object(&m_adblock_store);
    if (m_adblock_cosmetic_script)
    {
      webkit_user_script_unref(m_adblock_cosmetic_script);
      m_adblock_cosmetic_script = nullptr;
    }
    if (m_user_content_manager)
    {
      webkit_user_content_manager_unregister_script_message_handler(
        m_user_content_manager,
        cosmetic_handler,
        cosmetic_world
      );
    }
    m_adblock_engine = {};
    m_adblock_enabled = true;
  }

  void
  Context::load_adblock()
  {
    const auto files = collect_blocklist_files();
    std::vector<selain::adblock::FilterList> lists;
    std::string fingerprint = std::string("v") + engine_cache_version + ';';

    for (const auto& path : files)
    {
      const auto source = selain::utils::fs::read_file(path);
      if (selain::adblock::looks_like_content_blocker_json(source))
      {
        load_blocklist(path, identifier_for_path(path));
        continue;
      }

      selain::adblock::FilterList list;
      list.text = source;
      list.format = selain::adblock::looks_like_hosts_list(source)
        ? selain::adblock::ListFormat::hosts
        : selain::adblock::ListFormat::standard;
      lists.push_back(std::move(list));

      try
      {
        fingerprint += path.filename().string();
        fingerprint += ':';
        fingerprint += source_fingerprint(path);
        fingerprint += ';';
      }
      catch (const std::exception& ex)
      {
        g_warning(
          "Selain: failed to stat blocklist '%s': %s",
          path.c_str(),
          ex.what()
        );
      }
    }

    rebuild_adblock_engine(std::move(lists), std::move(fingerprint));
  }
}
