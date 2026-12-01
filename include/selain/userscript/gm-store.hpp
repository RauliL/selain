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
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <inja/json.hpp>

namespace selain::userscript
{
  /**
   * Per-script JSON value store. Each script lives in
   * @p root / script_id / values.json. Script ids must be 64 hex characters
   * so they cannot escape @p root.
   */
  class GmValueStore
  {
  public:
    explicit GmValueStore(std::filesystem::path root);

    static bool valid_script_id(std::string_view script_id);

    std::optional<inja::json> get(
      std::string_view script_id,
      std::string_view key
    ) const;

    bool set(
      std::string_view script_id,
      std::string_view key,
      const inja::json& value
    );

    bool erase(std::string_view script_id, std::string_view key);

    std::vector<std::string> list(std::string_view script_id) const;

    bool clear_script(std::string_view script_id);

    void clear_all();

    bool has_values(std::string_view script_id) const;

  private:
    std::filesystem::path values_path(std::string_view script_id) const;

    std::filesystem::path m_root;
  };
}
