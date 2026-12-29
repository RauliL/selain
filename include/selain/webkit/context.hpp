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

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <glibmm.h>
#include <webkit/webkit.h>

#include <selain/adblock/engine.hpp>
#include <selain/userscript/runtime.hpp>

namespace selain::webkit
{
  class GmBridge;

  /**
   * Owns the shared `WebKitWebContext` and `WebKitNetworkSession` used by views.
   */
  class Context : public Glib::Object
  {
  public:
    using ptr = Glib::RefPtr<Context>;
    using const_ptr = Glib::RefPtr<const Context>;

    /**
     * Constructs new web context instance.
     */
    static ptr create();

    /**
     * Creates new web view using the wrapped web context and network session.
     */
    WebKitWebView* create_web_view();

    /**
     * Shared network session used by views and downloads.
     */
    WebKitNetworkSession* get_network_session();

    /**
     * Returns `true` if userscripts are currently enabled in this context.
     */
    inline bool get_userscripts_enabled() const
    {
      return m_userscripts_enabled;
    }

    /**
     * Enables or disables userscript injection for this context. Parsed
     * scripts are kept so toggling back on does not re-read files from disk.
     */
    void set_userscripts_enabled(bool enabled);

    /**
     * Removes previously installed userscripts from @p context and reloads
     * them from disk.
     */
    void reload_userscripts();

    /**
     * UI hooks used by sandboxed userscripts (open tab, clipboard, notify).
     */
    void set_gm_ui_hooks(userscript::GmUiHooks hooks);

    /**
     * Scripts installed by the latest reload.
     */
    std::vector<userscript::UserscriptStatus> userscripts() const;

    /**
     * Menu commands registered by userscripts in loaded pages.
     */
    std::vector<userscript::UserscriptMenuItem> userscript_menu() const;

    /**
     * Deletes stored GM values. @p selector is `*`, a script name, or an id.
     */
    userscript::UserscriptDataClear clear_userscript_data(
      std::string_view selector
    );

    /**
     * Returns `true` if content filters are currently applied in this context.
     */
    inline bool get_adblock_enabled() const
    {
      return m_adblock_enabled;
    }

    /**
     * Enables or disables content filters for this context. Compiled filters
     * are kept so toggling back on does not recompile.
     */
    void set_adblock_enabled(bool enabled);

    /**
     * Loads one blocklist file. Safari/WebKit JSON is compiled as a content
     * filter. EasyList / hosts text rebuilds the adblock-rust engine.
     *
     * @p identifier is the WebKit filter id (typically the file basename).
     */
    void load_blocklist(
      const std::filesystem::path& path,
      std::string_view identifier
    );

  private:
    explicit Context();
    ~Context() override;

    void clear_userscripts();
    void setup_adblock();
    void load_adblock();
    void clear_adblock();
    void notify_adblock_web_process();
    void apply_adblock_engine(selain::adblock::Engine engine);
    void rebuild_adblock_engine(
      std::vector<selain::adblock::FilterList> lists,
      std::string fingerprint
    );

  private:
    WebKitWebContext* m_context;
    WebKitNetworkSession* m_session;
    WebKitUserContentManager* m_user_content_manager;
    std::unique_ptr<GmBridge> m_gm_bridge;
    std::vector<WebKitUserScript*> m_userscripts;
    bool m_userscripts_enabled{true};
    WebKitUserContentFilterStore* m_adblock_store{nullptr};
    std::vector<WebKitUserContentFilter*> m_adblock_filters;
    WebKitUserScript* m_adblock_cosmetic_script{nullptr};
    std::string m_adblock_cosmetic_source;
    selain::adblock::Engine m_adblock_engine;
    bool m_adblock_enabled{true};
  };
}
