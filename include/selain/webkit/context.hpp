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

#include <glibmm.h>
#include <webkit/webkit.h>

namespace selain::webkit
{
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

  private:
    explicit Context();
    ~Context() override;

    void clear_userscripts();

  private:
    WebKitWebContext* m_context;
    WebKitNetworkSession* m_session;
    WebKitUserContentManager* m_user_content_manager;
    std::vector<WebKitUserScript*> m_userscripts;
    bool m_userscripts_enabled{true};
  };
}
