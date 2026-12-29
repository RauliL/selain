/*
 * Copyright (c) 2019-2026, Rauli Laine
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
#include <cstdlib>
#include <format>
#include <iostream>
#include <utility>

#include <selain/config.hpp>
#include <selain/core/session.hpp>
#include <selain/core/setting.hpp>
#include <selain/core/theme.hpp>
#if defined(SELAIN_ENABLE_BUKU_INTEGRATION)
# include <selain/integration/buku.hpp>
#endif
#if defined(SELAIN_ENABLE_PASS_INTEGRATION)
# include <selain/integration/pass.hpp>
#endif
#include <selain/ui/download-dialog.hpp>
#include <selain/ui/window.hpp>
#include <selain/userscript/runtime.hpp>
#include <selain/utils/url.hpp>

namespace selain
{
  static void show_init_error(
    ui::Window&,
    const Glib::ustring&,
    const Glib::ustring&
  );

  static ui::Window*
  active_browser_window(Application& application)
  {
    ui::Window* fallback = nullptr;

    for (auto* gtk_window : application.get_windows())
    {
      auto* window = static_cast<ui::Window*>(gtk_window);

      if (!fallback)
      {
        fallback = window;
      }
      if (window->is_active())
      {
        return window;
      }
    }

    return fallback;
  }

  Application::Application()
    : Gtk::Application(
        "dev.rauli.selain",
        Gio::Application::Flags::HANDLES_COMMAND_LINE
      )
#if defined(SELAIN_ENABLE_BUKU_INTEGRATION)
    , m_bookmark_manager(integration::buku::BookmarkManager::create())
#endif
#if defined(SELAIN_ENABLE_PASS_INTEGRATION)
    , m_password_manager(integration::pass::PasswordManager::create())
#endif
    , m_history_manager(HistoryManager::create())
    , m_download_manager(DownloadManager::create())
    , m_web_context(webkit::Context::create())
    , m_web_settings(webkit::Settings::create())
  {
    m_download_manager->attach(m_web_context->get_network_session());
    m_download_manager->set_destination_handler(
      [this](std::uint64_t id)
      {
        auto* window = active_browser_window(*this);

        if (!window)
        {
          if (const auto error = m_download_manager->accept_destination(
                id,
                m_download_manager->suggested_destination(id)
              ))
          {
            m_download_manager->cancel(id);
          }
          return;
        }
        ui::prompt_download_destination(
          *window,
          *m_download_manager,
          id
        );
      }
    );
    m_download_manager->set_notify_handler(
      [this](const Glib::ustring& message, bool error)
      {
        auto* window = active_browser_window(*this);

        if (!window)
        {
          return;
        }
        if (error)
        {
          window->show_error(message);
        } else {
          window->show_info(message);
        }
      }
    );
    add_main_option_entry(
      Gio::Application::OptionType::BOOL,
      "version",
      'v',
      "Display version"
    );
    add_main_option_entry(
      Gio::Application::OptionType::STRING_VECTOR,
      G_OPTION_REMAINING
    );

    userscript::GmUiHooks hooks;

    hooks.open_tab = [this](const std::string& url, bool focus)
    {
      auto* window = active_browser_window(*this);

      if (!window)
      {
        return false;
      }
      window->open_tab(Glib::ustring(url), focus);

      return true;
    };
    hooks.set_clipboard = [this](const std::string& text)
    {
      auto* window = active_browser_window(*this);

      if (!window)
      {
        return false;
      }
      window->get_clipboard()->set_text(text);

      return true;
    };
    hooks.notify = [this](const std::string& title, const std::string& text)
    {
      auto* window = active_browser_window(*this);

      if (!window)
      {
        return false;
      }

      if (title.empty())
      {
        window->show_info(text);
      }
      else if (text.empty())
      {
        window->show_info(title);
      } else {
        window->show_info(Glib::ustring(title) + ": " + text);
      }

      return true;
    };
    m_web_context->set_gm_ui_hooks(std::move(hooks));
  }

  ui::Window*
  Application::get_or_create_window()
  {
    const auto& windows = get_windows();

    if (windows.empty())
    {
      const auto window = Gtk::make_managed<ui::Window>(this);

      add_window(*window);

      return window;
    }

    return static_cast<ui::Window*>(windows.front());
  }

  int
  Application::on_command_line(
    const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line
  )
  {
    const auto options = command_line->get_options_dict();
    bool show_version = false;
    std::vector<Glib::ustring> args;
    std::vector<Glib::ustring> open_uris;
    ui::Window* window;

    if (options)
    {
      options->lookup_value("version", show_version);
      options->lookup_value(G_OPTION_REMAINING, args);
    }

    if (show_version)
    {
      std::cout << SELAIN_VERSION << std::endl;

      return EXIT_SUCCESS;
    }

    for (const auto& arg : args)
    {
      if (utils::url::has_uri_scheme(arg))
      {
        open_uris.push_back(arg);
      } else {
        const auto file = command_line->create_file_for_arg(arg);

        if (file && file->query_exists())
        {
          open_uris.push_back(file->get_uri());
        } else {
          std::cerr << "Cannot open file: " << arg << std::endl;

          return EXIT_FAILURE;
        }
      }
    }

    activate();
    window = get_or_create_window();

    init_builtin_commands();
    init_builtin_settings();
    init_keyboard_bindings();
    selain::theme::initialize();
    run_init(*window);

    window->present();

    if (open_uris.empty() && window->get_tab_count() == 0)
    {
      bool restored = false;

      if (get_session_restore_enabled())
      {
        if (const auto session = SessionStore::load())
        {
          restored = window->restore_session(*session);
        }
      }
      if (!restored)
      {
        if (const auto homepage = get_setting("homepage"))
        {
          window->open_tab(*homepage);
        }
      }
    } else {
      for (const auto& uri : open_uris)
      {
        window->open_tab(uri);
      }
    }

    return EXIT_SUCCESS;
  }

  void
  Application::run_init(ui::Window& window)
  {
    const auto path = Glib::build_filename(
      Glib::get_user_config_dir(),
      "selain",
      "init.selain"
    );

    if (m_init_run || !std::filesystem::exists(path))
    {
      return;
    }

    m_init_run = true;

    window.run_script(
      path,
      [&window, path](const std::optional<Glib::ustring>& error)
      {
        if (error)
        {
          show_init_error(window, path, *error);
        }
      }
    );
  }

  static void
  show_init_error(
    ui::Window& window,
    const Glib::ustring& path,
    const Glib::ustring& error
  )
  {
    const auto dialog = Gtk::AlertDialog::create(std::format(
      "Error in {}",
      path.raw()
    ));

    dialog->set_detail(error);
    dialog->set_modal(true);
    dialog->choose(
      window,
      [dialog](const Glib::RefPtr<Gio::AsyncResult>& result)
      {
        try
        {
          dialog->choose_finish(result);
        }
        catch (const Glib::Error& e)
        {
          std::cerr << e.what() << std::endl;
        }
      }
    );
  }
}
