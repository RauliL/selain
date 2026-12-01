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
#include <utility>

#include <glibmm.h>

#include <selain/userscript/metadata.hpp>
#include <selain/utils/fs.hpp>
#include <selain/webkit/context.hpp>
#include <selain/webkit/gm-bridge.hpp>

namespace selain::webkit
{
  static inline std::filesystem::path
  scripts_directory()
  {
    return std::filesystem::path(
      Glib::build_filename(
        Glib::get_user_config_dir(),
        "selain",
        "scripts"
      )
    );
  }

  static bool
  is_script_filename(const std::filesystem::path& path)
  {
    const auto name = path.filename().string();

    if (name.empty() || name.front() == '.')
    {
      return false;
    }

    return path.extension().string() == ".js";
  }

  static std::vector<const gchar*>
  to_c_string_list(const std::vector<std::string>& patterns)
  {
    std::vector<const gchar*> list;

    list.reserve(patterns.size() + 1);
    for (const auto& pattern : patterns)
    {
      list.push_back(pattern.c_str());
    }
    list.push_back(nullptr);

    return list;
  }

  static void
  install_script(
    GmBridge& bridge,
    const selain::userscript::ParsedScript& parsed,
    const std::filesystem::path& path,
    WebKitUserContentManager* user_content_manager,
    std::vector<WebKitUserScript*>& userscripts,
    bool enabled
  )
  {
    for (const auto& warning : parsed.warnings)
    {
      g_warning("Selain: userscript %s: %s", path.c_str(), warning.c_str());
    }

    if (!parsed.is_installable())
    {
      return;
    }

    const auto injection = bridge.prepare(parsed, path);

    for (const auto& warning : injection.warnings)
    {
      g_warning("Selain: userscript %s: %s", path.c_str(), warning.c_str());
    }

    const auto allow = to_c_string_list(parsed.allow_list);
    const auto block = to_c_string_list(parsed.block_list);
    const auto frames = parsed.noframes
      ? WEBKIT_USER_CONTENT_INJECT_TOP_FRAME
      : WEBKIT_USER_CONTENT_INJECT_ALL_FRAMES;
    const auto time = parsed.run_at == selain::userscript::RunAt::DocumentStart
      ? WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_START
      : WEBKIT_USER_SCRIPT_INJECT_AT_DOCUMENT_END;
    WebKitUserScript* script = nullptr;

    if (injection.sandboxed)
    {
      script = ::webkit_user_script_new_for_world(
        injection.source.c_str(),
        frames,
        time,
        injection.world_name.c_str(),
        allow.data(),
        parsed.block_list.empty() ? nullptr : block.data()
      );
    } else {
      script = ::webkit_user_script_new(
        injection.source.c_str(),
        frames,
        time,
        allow.data(),
        parsed.block_list.empty() ? nullptr : block.data()
      );
    }

    if (!script)
    {
      g_warning("Selain: failed to create userscript from %s", path.c_str());
      return;
    }

    userscripts.push_back(script);

    if (user_content_manager && enabled)
    {
      webkit_user_content_manager_add_script(
        user_content_manager,
        script
      );
    }
    bridge.register_script(user_content_manager, parsed, path, injection);
  }

  void
  Context::set_gm_ui_hooks(userscript::GmUiHooks hooks)
  {
    if (m_gm_bridge)
    {
      m_gm_bridge->set_ui_hooks(std::move(hooks));
    }
  }

  std::vector<userscript::UserscriptStatus>
  Context::userscripts() const
  {
    if (!m_gm_bridge)
    {
      return {};
    }

    return m_gm_bridge->status();
  }

  std::vector<userscript::UserscriptMenuItem>
  Context::userscript_menu() const
  {
    if (!m_gm_bridge)
    {
      return {};
    }

    return m_gm_bridge->menu();
  }

  userscript::UserscriptDataClear
  Context::clear_userscript_data(std::string_view selector)
  {
    if (!m_gm_bridge)
    {
      return userscript::UserscriptDataClear::NotFound;
    }

    return m_gm_bridge->clear_data(selector);
  }

  void
  Context::set_userscripts_enabled(bool enabled)
  {
    if (m_userscripts_enabled == enabled)
    {
      return;
    }

    m_userscripts_enabled = enabled;

    if (!m_user_content_manager)
    {
      return;
    }

    if (!enabled)
    {
      for (auto* script : m_userscripts)
      {
        webkit_user_content_manager_remove_script(
          m_user_content_manager,
          script
        );
      }
      return;
    }

    for (auto* script : m_userscripts)
    {
      webkit_user_content_manager_add_script(
        m_user_content_manager,
        script
      );
    }
  }

  void
  Context::reload_userscripts()
  {
    if (!m_user_content_manager)
    {
      return;
    }

    clear_userscripts();

    const auto directory = scripts_directory();
    std::error_code ec;

    if (!std::filesystem::exists(directory, ec))
    {
      return;
    }
    if (!std::filesystem::is_directory(directory, ec))
    {
      g_warning(
        "Selain: userscripts path is not a directory: %s",
        directory.c_str()
      );
      return;
    }

    std::vector<std::filesystem::path> files;

    for (const auto& entry :
         std::filesystem::directory_iterator(directory, ec))
    {
      if (ec)
      {
        break;
      }
      if (!entry.is_regular_file(ec) || ec)
      {
        continue;
      }
      if (!is_script_filename(entry.path()))
      {
        continue;
      }
      files.push_back(entry.path());
    }

    std::sort(files.begin(), files.end());

    for (const auto& path : files)
    {
      const auto source = utils::fs::read_file(path);

      if (source.empty())
      {
        g_warning("Selain: failed to read userscript: %s", path.c_str());
        continue;
      }

      const auto parsed = selain::userscript::parse(source);

      if (!parsed)
      {
        g_warning(
          "Selain: userscript %s: missing ==UserScript== metadata block; skipped.",
          path.c_str()
        );
        continue;
      }

      install_script(
        *m_gm_bridge,
        *parsed,
        path,
        m_user_content_manager,
        m_userscripts,
        m_userscripts_enabled
      );
    }
  }

  void
  Context::clear_userscripts()
  {
    if (m_gm_bridge)
    {
      m_gm_bridge->reset(m_user_content_manager);
    }
    if (m_user_content_manager)
    {
      for (auto* script : m_userscripts)
      {
        webkit_user_content_manager_remove_script(
          m_user_content_manager,
          script
        );
      }
    }
    for (auto* script : m_userscripts)
    {
      webkit_user_script_unref(script);
    }
    m_userscripts.clear();
  }
}
