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
#include <algorithm>
#include <fstream>
#include <system_error>

#include <selain/userscript/gm-store.hpp>
#include <selain/utils/fs.hpp>

namespace selain::userscript
{
  namespace
  {
    constexpr std::size_t script_id_length = 64;

    bool
    write_atomic(const std::filesystem::path& path, const std::string& contents)
    {
      std::error_code error;
      const auto parent = path.parent_path();

      if (!parent.empty())
      {
        std::filesystem::create_directories(parent, error);
        if (error)
        {
          return false;
        }
      }

      const auto temporary = path.native() + ".tmp";
      {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);

        if (!output)
        {
          return false;
        }
        output.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        if (!output)
        {
          return false;
        }
      }

      std::filesystem::rename(temporary, path, error);
      if (error)
      {
        std::filesystem::remove(temporary);
        return false;
      }

      return true;
    }

    inja::json
    load_object(const std::filesystem::path& path)
    {
      const auto text = utils::fs::read_file(path);

      if (text.empty())
      {
        return inja::json::object();
      }

      auto parsed = inja::json::parse(text, nullptr, false);

      if (parsed.is_discarded() || !parsed.is_object())
      {
        return inja::json::object();
      }

      return parsed;
    }
  }

  GmValueStore::GmValueStore(std::filesystem::path root)
    : m_root(std::move(root))
  {}

  bool
  GmValueStore::valid_script_id(std::string_view script_id)
  {
    if (script_id.size() != script_id_length)
    {
      return false;
    }

    return std::all_of(
      script_id.begin(),
      script_id.end(),
      [](unsigned char character)
      {
        return (character >= '0' && character <= '9') ||
          (character >= 'a' && character <= 'f');
      }
    );
  }

  std::filesystem::path
  GmValueStore::values_path(std::string_view script_id) const
  {
    return m_root / std::string(script_id) / "values.json";
  }

  std::optional<inja::json>
  GmValueStore::get(
    std::string_view script_id,
    std::string_view key
  ) const
  {
    if (!valid_script_id(script_id))
    {
      return std::nullopt;
    }

    const auto values = load_object(values_path(script_id));
    const auto it = values.find(std::string(key));

    if (it == values.end())
    {
      return std::nullopt;
    }

    return *it;
  }

  bool
  GmValueStore::set(
    std::string_view script_id,
    std::string_view key,
    const inja::json& value
  )
  {
    if (!valid_script_id(script_id) || value.is_discarded())
    {
      return false;
    }

    auto values = load_object(values_path(script_id));

    values[std::string(key)] = value;

    return write_atomic(values_path(script_id), values.dump());
  }

  bool
  GmValueStore::erase(std::string_view script_id, std::string_view key)
  {
    if (!valid_script_id(script_id))
    {
      return false;
    }

    auto values = load_object(values_path(script_id));

    values.erase(std::string(key));

    return write_atomic(values_path(script_id), values.dump());
  }

  std::vector<std::string>
  GmValueStore::list(std::string_view script_id) const
  {
    std::vector<std::string> keys;

    if (!valid_script_id(script_id))
    {
      return keys;
    }

    const auto values = load_object(values_path(script_id));

    keys.reserve(values.size());
    for (const auto& [key, value] : values.items())
    {
      (void)value;
      keys.push_back(key);
    }
    std::sort(keys.begin(), keys.end());

    return keys;
  }

  bool
  GmValueStore::clear_script(std::string_view script_id)
  {
    if (!valid_script_id(script_id))
    {
      return false;
    }

    std::error_code error;

    std::filesystem::remove(values_path(script_id), error);

    return !error;
  }

  void
  GmValueStore::clear_all()
  {
    std::error_code error;

    if (!std::filesystem::exists(m_root, error) || error)
    {
      return;
    }

    for (const auto& entry : std::filesystem::directory_iterator(m_root, error))
    {
      if (error || !entry.is_directory())
      {
        continue;
      }

      const auto id = entry.path().filename().string();

      if (valid_script_id(id))
      {
        std::filesystem::remove(entry.path() / "values.json", error);
      }
    }
  }

  bool
  GmValueStore::has_values(std::string_view script_id) const
  {
    if (!valid_script_id(script_id))
    {
      return false;
    }

    std::error_code error;

    return std::filesystem::is_regular_file(values_path(script_id), error);
  }
}
