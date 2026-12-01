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
#pragma once

#include <glibmm/ustring_hash.h>
#include <gtkmm.h>

#include <selain/core/bookmark-manager.hpp>
#include <selain/core/command.hpp>
#include <selain/core/history-manager.hpp>
#include <selain/core/keyboard.hpp>
#include <selain/core/password-manager.hpp>
#include <selain/webkit/context.hpp>
#include <selain/webkit/settings.hpp>

namespace selain
{
  namespace ui
  {
    class MainWindow;
  }

  class Application : public Gtk::Application
  {
  public:
    using command_mapping_type = std::unordered_map<
      Glib::ustring,
      command::callback_type
    >;

    static inline Glib::RefPtr<Application> create()
    {
      return Glib::RefPtr<Application>(new Application());
    }

    /**
     * Returns bookmark manager used by the browser, or empty handle if
     * bookmarks are not available.
     */
    inline Glib::RefPtr<BookmarkManager>& get_bookmark_manager()
    {
      return m_bookmark_manager;
    }

    /**
     * Returns bookmark manager used by the browser, or empty handle if
     * bookmarks are not available.
     */
    inline Glib::RefPtr<const BookmarkManager> get_bookmark_manager() const
    {
      return m_bookmark_manager;
    }

    /**
     * Returns password manager used by the browser, or empty handle if
     * passwords are not available.
     */
    inline Glib::RefPtr<PasswordManager>& get_password_manager()
    {
      return m_password_manager;
    }

    /**
     * Returns password manager used by the browser, or empty handle if
     * passwords are not available.
     */
    inline Glib::RefPtr<const PasswordManager> get_password_manager() const
    {
      return m_password_manager;
    }

    /**
     * Returns visit history manager used by the browser.
     */
    inline const Glib::RefPtr<HistoryManager>& get_history_manager()
    {
      return m_history_manager;
    }

    /**
     * Returns visit history manager used by the browser.
     */
    inline Glib::RefPtr<const HistoryManager> get_history_manager() const
    {
      return m_history_manager;
    }

    /**
     * Returns WebKit context used for all browser views.
     */
    inline const Glib::RefPtr<webkit::Context>& get_web_context()
    {
      return m_web_context;
    }

    /**
     * Returns WebKit context used for all browser views.
     */
    inline Glib::RefPtr<const webkit::Context> get_web_context() const
    {
      return m_web_context;
    }

    /**
     * Returns WebKit settings used for all browser views.
     */
    inline const Glib::RefPtr<webkit::Settings>& get_web_settings()
    {
      return m_web_settings;
    }


    /**
     * Returns WebKit settings used for all browser views.
     */
    inline const Glib::RefPtr<const webkit::Settings> get_web_settings() const
    {
      return m_web_settings;
    }

    /**
     * Returns mapping used for builtin commands.
     */
    inline command_mapping_type& get_command_mapping()
    {
      return m_command_mapping;
    }

    /**
     * Returns mapping used for builtin commands.
     */
    inline const command_mapping_type& get_command_mapping() const
    {
      return m_command_mapping;
    }

    /**
     * Returns names of all recognized commands in alphabetically sorted list.
     */
    std::vector<Glib::ustring> get_command_names() const;

    /**
     * Inserts new keyboard binding sequence.
     *
     * @param sequence Sequence of keys that makes up the binding.
     * @param command Command to be run when sequence has been typed.
     * @return Boolean value `true` if the keyboard sequence was successfully
     *         added, `false` if it could not be added for some reason.
     */
    bool add_binding(
      const Glib::ustring& sequence,
      const Glib::ustring& command
    );

    /**
     * Removes an already existing keyboard binding sequence.
     *
     * @param sequence Sequence of keys that make up the binding to remove.
     * @return Boolean value `true` if given keyboard sequence was found and
     *         successfully removed, `false` if it does not exist.
     */
    bool remove_binding(const Glib::ustring& sequence);

    /**
     * Returns top keyboard mapping used by the application.
     */
    inline std::shared_ptr<keyboard::Mapping>& get_keyboard_mapping()
    {
      return m_keyboard_mapping;
    }

    /**
     * Returns top keyboard mapping used by the application.
     */
    inline std::shared_ptr<const keyboard::Mapping> get_keyboard_mapping() const
    {
      return m_keyboard_mapping;
    }

  protected:
    ui::MainWindow* get_or_create_window();

    /**
     * Initializes all builtin commands. Must be called during the application
     * startup before the UI is being shown.
     */
    void init_builtin_commands();

    /**
     * Initializes all builtin keyboard bindings. Must be called during the
     * application startup before the UI is being shown.
     */
    void init_keyboard_bindings();

    int on_command_line(
      const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line
    ) override;

    void run_init(ui::MainWindow& window);

  private:
    Application();

  private:
    bool m_init_run = false;
    Glib::RefPtr<BookmarkManager> m_bookmark_manager;
    Glib::RefPtr<PasswordManager> m_password_manager;
    Glib::RefPtr<HistoryManager> m_history_manager;
    Glib::RefPtr<webkit::Context> m_web_context;
    Glib::RefPtr<webkit::Settings> m_web_settings;
    /** Whether builtin commands have been initialized or not. */
    bool m_commands_initialized = false;
    /** Mapping for builtin commands. */
    command_mapping_type m_command_mapping;
    /** Top keyboard mapping used by the application. */
    std::shared_ptr<keyboard::Mapping> m_keyboard_mapping;
    /** Whether keyboard bindings have been initialized or not. */
    bool m_keyboard_initialized = false;
  };
}
