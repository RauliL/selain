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
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <selain/userscript/runtime.hpp>

typedef struct _WebKitNetworkSession WebKitNetworkSession;
typedef struct _WebKitUserContentManager WebKitUserContentManager;

namespace selain::userscript
{
  struct ParsedScript;
}

namespace selain::webkit
{
  /**
   * Source and identity for one userscript after @require / @resource fetch.
   */
  struct GmInjection
  {
    std::string source;
    std::string script_id;
    std::string world_name;
    bool sandboxed = false;
    std::vector<std::string> warnings;
  };

  /**
   * Privileged GM.* bridge. Each sandboxed script gets its own WebKit world
   * and script-message handler so the page cannot call the bridge and one
   * script cannot use another's id.
   */
  class GmBridge
  {
  public:
    GmBridge(
      std::filesystem::path data_root,
      WebKitNetworkSession* session
    );
    ~GmBridge();

    GmBridge(const GmBridge&) = delete;
    GmBridge& operator=(const GmBridge&) = delete;

    void set_ui_hooks(userscript::GmUiHooks hooks);

    /**
     * Drops installed scripts, menu commands, and in-flight GM requests.
     * Value storage is kept.
     */
    void reset(WebKitUserContentManager* manager);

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

    std::vector<userscript::UserscriptStatus> status() const;

    std::vector<userscript::UserscriptMenuItem> menu() const;

    userscript::UserscriptDataClear clear_data(std::string_view selector);

    struct Private;

  private:
    std::unique_ptr<Private> m_private;
  };
}
