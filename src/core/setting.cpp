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
#include "selain/application.hpp"
#include <format>

#include <glibmm/ustring_hash.h>

#include <selain/config.hpp>

#include <selain/core/setting.hpp>

namespace
{
  struct StringSetting : selain::setting::Setting
  {
    Glib::ustring value;

    explicit StringSetting(const Glib::ustring& initial)
      : value(initial) {}

    Glib::ustring get(const selain::Application&) const override
    {
      return value;
    }

    set_result_type set(
      selain::Application&,
      const Glib::ustring& new_value
    ) override
    {
      value = new_value;

      return std::nullopt;
    }
  };

  struct BoolSetting : selain::setting::Setting
  {
    using get_type = std::function<bool()>;
    using set_type = std::function<void(bool)>;

    const get_type getter;
    const set_type setter;

    static inline bool is_true(const Glib::ustring& value)
    {
      return (
        value == "true" ||
        value == "on" ||
        value == "yes" ||
        value == "1"
      );
    }

    static inline bool is_false(const Glib::ustring& value)
    {
      return (
        value == "false" ||
        value == "off" ||
        value == "no" ||
        value == "0"
      );
    }

    explicit BoolSetting(const get_type& getter_, const set_type& setter_)
      : getter(getter_)
      , setter(setter_) {}

    Glib::ustring get(const selain::Application&) const override
    {
      return getter() ? "true" : "false";
    }

    set_result_type set(
      selain::Application&,
      const Glib::ustring& new_value
    ) override
    {
      if (is_true(new_value))
      {
        setter(true);

        return std::nullopt;
      }
      else if (is_false(new_value))
      {
        setter(false);

        return std::nullopt;
      }

      return std::format("{} is not valid boolean value.", new_value.raw());
    }
  };

  struct DownloadDirectorySetting : selain::setting::Setting
  {
    Glib::ustring get(const selain::Application& application) const override
    {
      const auto downloads = application.get_download_manager();

      if (!downloads)
      {
        return {};
      }

      return downloads->download_directory().string();
    }

    set_result_type set(
      selain::Application& application,
      const Glib::ustring& new_value
    ) override
    {
      const auto downloads = application.get_download_manager();

      if (!downloads)
      {
        return Glib::ustring("Download manager is not available.");
      }
      downloads->set_download_directory(new_value);

      return std::nullopt;
    }
  };

  struct HistoryEnabledSetting : selain::setting::Setting
  {
    Glib::ustring get(const selain::Application& application) const override
    {
      const auto history = application.get_history_manager();

      return history && history->is_enabled() ? "true" : "false";
    }

    set_result_type set(
      selain::Application& application,
      const Glib::ustring& new_value
    ) override
    {
      const auto& history = application.get_history_manager();

      if (!history)
      {
        return Glib::ustring("History manager is not available.");
      }
      if (BoolSetting::is_true(new_value))
      {
        history->set_enabled(true);

        return std::nullopt;
      }
      if (BoolSetting::is_false(new_value))
      {
        history->set_enabled(false);

        return std::nullopt;
      }

      return std::format("{} is not valid boolean value.", new_value.raw());
    }
  };

  struct WebKitSetting : selain::setting::Setting
  {
    const Glib::ustring name;

    explicit WebKitSetting(const Glib::ustring& name_)
      : name(name_) {}

    virtual Glib::ustring get(
      const selain::webkit::Settings::const_ptr& settings
    ) const = 0;

    virtual set_result_type set(
      const selain::webkit::Settings::ptr& settings,
      const Glib::ustring& value
    ) = 0;

    Glib::ustring get(const selain::Application& application) const override
    {
      return get(application.get_web_settings());
    }

    set_result_type set(
      selain::Application& application,
      const Glib::ustring& value
    ) override
    {
      return set(application.get_web_settings(), value);
    }
  };

  struct WebKitBoolSetting : WebKitSetting
  {
    explicit WebKitBoolSetting(const Glib::ustring& name)
      : WebKitSetting(name) {}

    Glib::ustring get(
      const selain::webkit::Settings::const_ptr& settings
    ) const override
    {
      return settings->get_bool(name) ? "true" : "false";
    }

    set_result_type set(
      const selain::webkit::Settings::ptr& settings,
      const Glib::ustring& new_value
    ) override
    {
      bool value;

      if (BoolSetting::is_true(new_value))
      {
        value = true;
      }
      else if (BoolSetting::is_false(new_value))
      {
        value = false;
      } else {
        return std::format("{} is not valid boolean value.", new_value.raw());
      }
      settings->set(name, value);

      return std::nullopt;
    }
  };

  struct WebKitIntSetting : WebKitSetting
  {
    explicit WebKitIntSetting(const Glib::ustring& name)
      : WebKitSetting(name) {}

    Glib::ustring get(
      const selain::webkit::Settings::const_ptr& settings
    ) const override
    {
      return std::to_string(settings->get_int(name));
    }

    set_result_type set(
      const selain::webkit::Settings::ptr& settings,
      const Glib::ustring& new_value
    ) override
    {
      guint numeric_value;

      try
      {
        numeric_value = static_cast<guint>(std::stoi(new_value.raw()));
      }
      catch (const std::invalid_argument&)
      {
        return std::format("{} is not valid integer.", new_value.raw());
      }
      catch (const std::out_of_range&)
      {
        return std::format("{} is out of bounds.", new_value.raw());
      }
      settings->set(name, numeric_value);

      return std::nullopt;
    }
  };

  struct WebKitStringSetting : WebKitSetting
  {
    explicit WebKitStringSetting(const Glib::ustring& name)
      : WebKitSetting(name) {}

    Glib::ustring get(
      const selain::webkit::Settings::const_ptr& settings
    ) const override
    {
      return settings->get_string(name);
    }

    set_result_type set(
      const selain::webkit::Settings::ptr& settings,
      const Glib::ustring& new_value
    ) override
    {
      settings->set(name, new_value);

      return std::nullopt;
    }
  };

  struct WebKitHardwareAccelerationPolicySetting : selain::setting::Setting
  {
    Glib::ustring get(const selain::Application& application) const override
    {
      switch (application.get_web_settings()->get_hardware_acceleration_policy())
      {
        case WEBKIT_HARDWARE_ACCELERATION_POLICY_ALWAYS:
          return "always";

        case WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER:
          return "never";
      }

      return "always";
    }

    set_result_type set(
      selain::Application& application,
      const Glib::ustring& new_value
    ) override
    {
      WebKitHardwareAccelerationPolicy policy;

      if (new_value == "always")
      {
        policy = WEBKIT_HARDWARE_ACCELERATION_POLICY_ALWAYS;
      }
      else if (new_value == "never")
      {
        policy = WEBKIT_HARDWARE_ACCELERATION_POLICY_NEVER;
      } else {
        return std::format("{} is not valid value.", new_value.raw());
      }
      application.get_web_settings()->set_hardware_acceleration_policy(policy);

      return std::nullopt;
    }
  };
}

namespace selain
{
  std::optional<Glib::ustring>
  Application::get_setting(const Glib::ustring& key) const
  {
    const auto entry = m_setting_mapping.find(key);

    if (entry != std::end(m_setting_mapping))
    {
      return entry->second->get(*this);
    }

    return std::nullopt;
  }

  setting::Setting::set_result_type
  Application::set_setting(
    const Glib::ustring& key,
    const Glib::ustring& value
  )
  {
    auto entry = m_setting_mapping.find(key);

    if (entry != std::end(m_setting_mapping))
    {
      return entry->second->set(*this, value);
    }

    return std::format("Unknown setting: {}", key.raw());
  }

  std::vector<Glib::ustring>
  Application::get_setting_names() const
  {
    std::vector<Glib::ustring> result;

    result.reserve(m_setting_mapping.size());
    for (const auto& entry : m_setting_mapping)
    {
      result.push_back(entry.first);
    }
    std::sort(std::begin(result), std::end(result));

    return result;
  }

  void
  Application::init_builtin_settings()
  {
    if (m_settings_initialized)
    {
      return;
    }

    m_settings_initialized = true;

    m_setting_mapping["adblock"] = std::make_shared<BoolSetting>(
      [this]()
      {
        return m_web_context->get_adblock_enabled();
      },
      [this](bool enabled)
      {
        m_web_context->set_adblock_enabled(enabled);
      }
    );
    m_setting_mapping["hint-chars"] = std::make_shared<StringSetting>(
      "sadfjklewc"
    );
    m_setting_mapping["download-directory"] =
      std::make_shared<DownloadDirectorySetting>();
    m_setting_mapping["history"] = std::make_shared<HistoryEnabledSetting>();
    m_setting_mapping["homepage"] = std::make_shared<StringSetting>(
      SELAIN_DEFAULT_HOMEPAGE
    );
    m_setting_mapping["search-engine"] = std::make_shared<StringSetting>(
      SELAIN_DEFAULT_SEARCH_ENGINE
    );
    m_setting_mapping["session-restore"] = std::make_shared<BoolSetting>(
      [this]()
      {
        return get_session_restore_enabled();
      },
      [this](bool enabled)
      {
        set_session_restore_enabled(enabled);
      }
    );
    m_setting_mapping["session-save"] = std::make_shared<BoolSetting>(
      [this]()
      {
        return get_session_save_enabled();
      },
      [this](bool enabled)
      {
        set_session_save_enabled(enabled);
      }
    );
    m_setting_mapping["userscripts"] = std::make_shared<BoolSetting>(
      [this]()
      {
        return m_web_context->get_userscripts_enabled();
      },
      [this](bool enabled)
      {
        m_web_context->set_userscripts_enabled(enabled);
      }
    );

    #define WK_BOOL_SETTING(name) \
      m_setting_mapping[name] = std::make_shared<WebKitBoolSetting>(name)
    #define WK_INT_SETTING(name) \
      m_setting_mapping[name] = std::make_shared<WebKitIntSetting>(name)
    #define WK_STRING_SETTING(name) \
      m_setting_mapping[name] = std::make_shared<WebKitStringSetting>(name)

    // WebKit boolean settings.
    WK_BOOL_SETTING("allow-file-access-from-file-urls");
    WK_BOOL_SETTING("allow-modal-dialogs");
    WK_BOOL_SETTING("allow-top-navigation-to-data-urls");
    WK_BOOL_SETTING("allow-universal-access-from-file-urls");
    WK_BOOL_SETTING("auto-load-images");
    WK_BOOL_SETTING("disable-web-security");
    WK_BOOL_SETTING("draw-compositing-indicators");
    WK_BOOL_SETTING("enable-2d-canvas-acceleration");
    WK_BOOL_SETTING("enable-back-forward-navigation-gestures");
    WK_BOOL_SETTING("enable-caret-browsing");
    WK_BOOL_SETTING("enable-developer-extras");
    WK_BOOL_SETTING("enable-encrypted-media");
    WK_BOOL_SETTING("enable-fullscreen");
    WK_BOOL_SETTING("enable-html5-database");
    WK_BOOL_SETTING("enable-html5-local-storage");
    WK_BOOL_SETTING("enable-javascript");
    WK_BOOL_SETTING("enable-javascript-markup");
    WK_BOOL_SETTING("enable-media");
    WK_BOOL_SETTING("enable-media-capabilities");
    WK_BOOL_SETTING("enable-media-stream");
    WK_BOOL_SETTING("enable-mediasource");
    WK_BOOL_SETTING("enable-mock-capture-devices");
    WK_BOOL_SETTING("enable-page-cache");
    WK_BOOL_SETTING("enable-resizable-text-areas");
    WK_BOOL_SETTING("enable-site-specific-quirks");
    WK_BOOL_SETTING("enable-smooth-scrolling");
    WK_BOOL_SETTING("enable-spatial-navigation");
    WK_BOOL_SETTING("enable-tabs-to-links");
    WK_BOOL_SETTING("enable-webaudio");
    WK_BOOL_SETTING("enable-webgl");
    WK_BOOL_SETTING("enable-webrtc");
    WK_BOOL_SETTING("enable-write-console-messages-to-stdout");
    WK_BOOL_SETTING("javascript-can-access-clipboard");
    WK_BOOL_SETTING("javascript-can-open-windows-automatically");
    WK_BOOL_SETTING("media-playback-allows-inline");
    WK_BOOL_SETTING("media-playback-requires-user-gesture");
    WK_BOOL_SETTING("print-backgrounds");
    WK_BOOL_SETTING("zoom-text-only");

    // WebKit integer settings.
    WK_INT_SETTING("default-font-size");
    WK_INT_SETTING("default-monospace-font-size");
    WK_INT_SETTING("minimum-font-size");

    // WebKit string settings.
    WK_STRING_SETTING("cursive-font-family");
    WK_STRING_SETTING("default-charset");
    WK_STRING_SETTING("default-font-family");
    WK_STRING_SETTING("fantasy-font-family");
    WK_STRING_SETTING("math-font-family");
    WK_STRING_SETTING("media-content-types-requiring-hardware-support");
    WK_STRING_SETTING("monospace-font-family");
    WK_STRING_SETTING("pictograph-font-family");
    WK_STRING_SETTING("sans-serif-font-family");
    WK_STRING_SETTING("serif-font-family");
    WK_STRING_SETTING("user-agent");
    WK_STRING_SETTING("webrtc-udp-ports-range");

    // WebKit enumeration settings.
    m_setting_mapping["hardware-acceleration-policy"] = std::make_shared<
      WebKitHardwareAccelerationPolicySetting
    >();

    #undef WK_BOOL_SETTING
    #undef WK_INT_SETTING
    #undef WK_STRING_SETTING
  }
}
