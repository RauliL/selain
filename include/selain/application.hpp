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
#include <selain/core/download-manager.hpp>
#include <selain/core/history-manager.hpp>
#include <selain/core/keyboard.hpp>
#include <selain/core/password-manager.hpp>
#include <selain/core/setting.hpp>
#include <selain/webkit/context.hpp>
#include <selain/webkit/settings.hpp>

namespace selain
{
  namespace ui
  {
    class Window;
  }

  class Application : public Gtk::Application
  {
  public:
    using ptr = Glib::RefPtr<Application>;
    using const_ptr = Glib::RefPtr<const Application>;
    using command_mapping_type = std::unordered_map<
      Glib::ustring,
      command::callback_type
    >;
    using setting_mapping_type = std::unordered_map<
      Glib::ustring,
      std::shared_ptr<setting::Setting>
    >;

    static inline ptr create()
    {
      return Glib::RefPtr<Application>(new Application());
    }

    /**
     * Returns bookmark manager used by the browser, or empty handle if
     * bookmarks are not available.
     */
    inline const BookmarkManager::ptr& get_bookmark_manager()
    {
      return m_bookmark_manager;
    }

    /**
     * Returns bookmark manager used by the browser, or empty handle if
     * bookmarks are not available.
     */
    inline BookmarkManager::const_ptr get_bookmark_manager() const
    {
      return m_bookmark_manager;
    }

    /**
     * Returns password manager used by the browser, or empty handle if
     * passwords are not available.
     */
    inline const PasswordManager::ptr& get_password_manager()
    {
      return m_password_manager;
    }

    /**
     * Returns password manager used by the browser, or empty handle if
     * passwords are not available.
     */
    inline PasswordManager::const_ptr get_password_manager() const
    {
      return m_password_manager;
    }

    /**
     * Returns visit history manager used by the browser.
     */
    inline const HistoryManager::ptr& get_history_manager()
    {
      return m_history_manager;
    }

    /**
     * Returns visit history manager used by the browser.
     */
    inline HistoryManager::const_ptr get_history_manager() const
    {
      return m_history_manager;
    }

    /**
     * Returns download manager used by the browser.
     */
    inline const DownloadManager::ptr& get_download_manager()
    {
      return m_download_manager;
    }

    /**
     * Returns download manager used by the browser.
     */
    inline DownloadManager::const_ptr get_download_manager() const
    {
      return m_download_manager;
    }

    /**
     * Returns WebKit context used for all browser views.
     */
    inline const webkit::Context::ptr& get_web_context()
    {
      return m_web_context;
    }

    /**
     * Returns WebKit context used for all browser views.
     */
    inline webkit::Context::const_ptr get_web_context() const
    {
      return m_web_context;
    }

    /**
     * Returns WebKit settings used for all browser views.
     */
    inline const webkit::Settings::ptr& get_web_settings()
    {
      return m_web_settings;
    }


    /**
     * Returns WebKit settings used for all browser views.
     */
    inline const webkit::Settings::const_ptr get_web_settings() const
    {
      return m_web_settings;
    }

    /**
     * Whether tabs are restored from the saved session on startup.
     */
    inline bool get_session_restore_enabled() const
    {
      return m_session_restore_enabled;
    }

    /**
     * Enables or disables restoring tabs from the saved session on startup.
     */
    inline void set_session_restore_enabled(bool enabled)
    {
      m_session_restore_enabled = enabled;
    }

    /**
     * Whether the open session and closed-tab stack are written to disk.
     */
    inline bool get_session_save_enabled() const
    {
      return m_session_save_enabled;
    }

    /**
     * Enables or disables writing the open session and closed-tab stack.
     */
    inline void set_session_save_enabled(bool enabled)
    {
      m_session_save_enabled = enabled;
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
     * Returns value of an setting as a string, or `std::nullopt` if the setting
     * does not exist.
     */
    std::optional<Glib::ustring> get_setting(const Glib::ustring& key) const;

    /**
     * Sets value of an setting.
     *
     * If the value was changes successfully, `std::nullopt` will be returned.
     * Otherwise an error message describing why the setting could not be changed
     * is returned instead.
     */
    setting::Setting::set_result_type set_setting(
      const Glib::ustring& key,
      const Glib::ustring& value
    );

    /**
     * Returns names of all recognized settings in alphabetically sorted list.
     */
    std::vector<Glib::ustring> get_setting_names() const;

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
    inline const keyboard::Mapping::ptr& get_keyboard_mapping()
    {
      return m_keyboard_mapping;
    }

    /**
     * Returns top keyboard mapping used by the application.
     */
    inline keyboard::Mapping::const_ptr get_keyboard_mapping() const
    {
      return m_keyboard_mapping;
    }

  protected:
    ui::Window* get_or_create_window();

    /**
     * Initializes all builtin commands. Must be called during the application
     * startup before the UI is being shown.
     */
    void init_builtin_commands();

    /**
     * Initializes all builtin settings. Must be called during the application
     * startup before the UI is being shown.
     */
    void init_builtin_settings();

    /**
     * Initializes all builtin keyboard bindings. Must be called during the
     * application startup before the UI is being shown.
     */
    void init_keyboard_bindings();

    int on_command_line(
      const Glib::RefPtr<Gio::ApplicationCommandLine>& command_line
    ) override;

    void run_init(ui::Window& window);

  private:
    explicit Application();

  private:
    /** Whether the initialization script has already been run or not. */
    bool m_init_run = false;
    /** Whether tabs are restored from the session file on startup. */
    bool m_session_restore_enabled{true};
    /** Whether the open session and closed-tab stack are written to disk. */
    bool m_session_save_enabled{true};
    /** Optional bookmark manager instance for bookmark handling. */
    BookmarkManager::ptr m_bookmark_manager;
    /** Optional password manager instance for password handling. */
    PasswordManager::ptr m_password_manager;
    /** Optional browsing history manager instance. */
    HistoryManager::ptr m_history_manager;
    /** Download manager for WebKit downloads and history. */
    DownloadManager::ptr m_download_manager;
    /** Shared WebKit context for all browser views. */
    webkit::Context::ptr m_web_context;
    /** Shared WebKit settings for all browser views. */
    webkit::Settings::ptr m_web_settings;
    /** Whether builtin commands have been initialized or not. */
    bool m_commands_initialized = false;
    /** Mapping for builtin commands. */
    command_mapping_type m_command_mapping;
    /** Whether builtin settings have been initialized or not. */
    bool m_settings_initialized = false;
    /** Mapping for builtin settings. */
    setting_mapping_type m_setting_mapping;
    /** Top keyboard mapping used by the application. */
    keyboard::Mapping::ptr m_keyboard_mapping;
    /** Whether keyboard bindings have been initialized or not. */
    bool m_keyboard_initialized = false;
  };
}
