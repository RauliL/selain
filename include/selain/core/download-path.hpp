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

#include <cstdint>
#include <filesystem>
#include <optional>

#include <glibmm.h>

namespace selain::download
{
  /**
   * Returns a basename safe to write to disk. Path components, separators,
   * and control characters are stripped. Empty or dot names become
   * `"download"`.
   */
  Glib::ustring sanitize_filename(const Glib::ustring& suggested);

  /**
   * Expands a leading `~` or `~/` to the home directory.
   */
  std::filesystem::path expand_user_path(const Glib::ustring& path);

  /**
   * Returns @p path when it does not exist, otherwise `stem (n).ext`.
   */
  std::filesystem::path unique_path(const std::filesystem::path& path);

  /**
   * Resolves a user-typed destination. Directories receive @p filename.
   * Relative paths are resolved against @p download_directory. Existing
   * files are uniquified. Returns nullopt when the path is empty.
   */
  std::optional<std::filesystem::path> resolve_destination(
    const Glib::ustring& user_path,
    const Glib::ustring& filename,
    const std::filesystem::path& download_directory
  );

  /**
   * Human-readable size such as `1.2 MiB`.
   */
  Glib::ustring format_bytes(std::uint64_t bytes);
}
