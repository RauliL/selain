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

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace selain::format::json
{
  /** Largest JSON body that will be pretty-printed for display. */
  inline constexpr std::size_t max_body_bytes = 8 * 1024 * 1024;

  /**
   * Returns true when @p mime_type is a JSON MIME type, ignoring parameters
   * such as charset. Matches `application/json`, `text/json`, and `*+json`.
   */
  bool is_mime_type(std::string_view mime_type);

  /**
   * Pretty-prints @p source with two-space indent and original object key
   * order. Returns `std::nullopt` when the payload is empty, too large, not
   * valid UTF-8, or not valid JSON.
   */
  std::optional<std::string> pretty_print(std::string_view source);

  /**
   * Wraps pretty-printed JSON tokens in HTML spans. Token text is HTML-escaped.
   * Object keys use `key`, string values `string`, numbers `number`, and
   * `true` / `false` / `null` use `keyword`.
   */
  std::string highlight(std::string_view pretty_json);

  /**
   * Converts a JSON document into a themed HTML page.
   *
   * @param source Raw JSON body.
   * @param base_uri Absolute URI of the document, used as the page title.
   * Returns `std::nullopt` when the body should be left as WebKit displayed it.
   */
  std::optional<std::string> render(
    std::string_view source,
    std::string_view base_uri
  );
}
