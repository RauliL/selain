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
#include <cctype>
#include <cmath>
#include <format>
#include <iterator>

#include <selain/core/download-path.hpp>
#include <selain/utils/string.hpp>

namespace selain::download
{
  Glib::ustring
  sanitize_filename(const Glib::ustring& suggested)
  {
    auto name = utils::string::trim(suggested);
    const auto slash = name.find_last_of("/\\");

    if (slash != Glib::ustring::npos)
    {
      name = name.substr(slash + 1);
    }

    Glib::ustring cleaned;

    cleaned.reserve(name.size());
    for (const auto ch : name)
    {
      if (ch == '/' || ch == '\\' || ch < 0x20 || ch == 0x7f)
      {
        cleaned.push_back('_');
        continue;
      }
      cleaned.push_back(ch);
    }
    cleaned = utils::string::trim(cleaned);
    if (cleaned.empty() || cleaned == "." || cleaned == "..")
    {
      return "download";
    }

    return cleaned;
  }

  std::filesystem::path
  expand_user_path(const Glib::ustring& path)
  {
    const auto trimmed = utils::string::trim(path);

    if (trimmed == "~")
    {
      return std::filesystem::path(Glib::get_home_dir());
    }
    if (trimmed.size() >= 2 && trimmed[0] == '~' && trimmed[1] == '/')
    {
      return std::filesystem::path(Glib::get_home_dir()) /
        trimmed.substr(2).raw();
    }

    return std::filesystem::path(trimmed.raw());
  }

  std::filesystem::path
  unique_path(const std::filesystem::path& path)
  {
    if (!std::filesystem::exists(path))
    {
      return path;
    }

    const auto parent = path.parent_path();
    const auto stem = path.stem().string();
    const auto ext = path.extension().string();

    for (int i = 1; i < 10000; ++i)
    {
      const auto candidate = parent / std::format("{} ({}){}", stem, i, ext);

      if (!std::filesystem::exists(candidate))
      {
        return candidate;
      }
    }

    return parent / std::format("{} ({}){}", stem, "copy", ext);
  }

  std::optional<std::filesystem::path>
  resolve_destination(
    const Glib::ustring& user_path,
    const Glib::ustring& filename,
    const std::filesystem::path& download_directory
  )
  {
    const auto trimmed = utils::string::trim(user_path);

    if (trimmed.empty())
    {
      return std::nullopt;
    }

    auto path = expand_user_path(trimmed);
    const auto safe_name = sanitize_filename(filename);

    if (path.is_relative())
    {
      path = download_directory / path;
    }
    path = path.lexically_normal();

    const bool trailing_separator =
      !trimmed.empty() &&
      (trimmed[trimmed.size() - 1] == '/' ||
       trimmed[trimmed.size() - 1] == '\\');

    if (
      trailing_separator ||
      (std::filesystem::exists(path) && std::filesystem::is_directory(path))
    )
    {
      path /= safe_name.raw();
    }
    if (path.filename().empty() || path.filename() == "." ||
        path.filename() == "..")
    {
      path /= safe_name.raw();
    }

    return unique_path(path);
  }

  Glib::ustring
  format_bytes(std::uint64_t bytes)
  {
    constexpr double kib = 1024.0;
    const char* units[] = { "B", "KiB", "MiB", "GiB", "TiB" };
    auto value = static_cast<double>(bytes);
    std::size_t unit = 0;

    while (value >= kib && unit + 1 < std::size(units))
    {
      value /= kib;
      ++unit;
    }
    if (unit == 0)
    {
      return std::format("{} {}", bytes, units[unit]);
    }

    return std::format("{:.1f} {}", value, units[unit]);
  }
}
