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

#include <functional>
#include <string>
#include <vector>

namespace selain::userscript
{
  /**
   * Result of :userscripts-clear-data.
   */
  enum class UserscriptDataClear
  {
    Cleared,
    NotFound,
    Ambiguous,
  };

  /**
   * One installed userscript, for :userscripts.
   */
  struct UserscriptStatus
  {
    std::string name;
    std::string script_id;
    std::string path;
    bool sandboxed = false;
    std::vector<std::string> grants;
    std::vector<std::string> warnings;
  };

  /**
   * One GM.registerMenuCommand entry. @p invoke_script runs in @p world_name.
   */
  struct UserscriptMenuItem
  {
    std::string script_name;
    std::string name;
    std::string access_key;
    std::string world_name;
    std::string invoke_script;
  };

  /**
   * UI operations the GM bridge asks the browser window to perform.
   * Each hook returns false when it cannot run.
   */
  struct GmUiHooks
  {
    std::function<bool(const std::string& url, bool focus)> open_tab;
    std::function<bool(const std::string& text)> set_clipboard;
    std::function<bool(const std::string& title, const std::string& text)>
      notify;
  };
}
