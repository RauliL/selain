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
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace selain::adblock
{
  enum class ListFormat
  {
    standard = 0,
    hosts = 1,
  };

  struct FilterList
  {
    std::string text;
    ListFormat format{ListFormat::standard};
  };

  /**
   * Live adblock-rust engine. Query it only on the thread that created it.
   */
  class Engine
  {
  public:
    Engine() = default;
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    Engine(Engine&& other) noexcept;
    Engine& operator=(Engine&& other) noexcept;
    ~Engine();

    [[nodiscard]] static Engine from_lists(const std::vector<FilterList>& lists);
    [[nodiscard]] static Engine deserialize(const std::vector<std::uint8_t>& data);

    [[nodiscard]] bool valid() const
    {
      return m_handle != nullptr;
    }

    [[nodiscard]] std::vector<std::uint8_t> serialize() const;

    [[nodiscard]] bool should_block(
      std::string_view url,
      std::string_view source_url,
      std::string_view request_type,
      std::string_view method
    ) const;

    [[nodiscard]] std::string cosmetic_resources(std::string_view url) const;

    [[nodiscard]] std::string hidden_class_id_selectors(
      const std::vector<std::string>& classes,
      const std::vector<std::string>& ids,
      const std::vector<std::string>& exceptions
    ) const;

  private:
    explicit Engine(void* handle);

    void* m_handle{nullptr};
  };

  /**
   * Builds a serialized engine on the calling thread. Safe to run on a worker;
   * deserialize the bytes on the thread that will query the engine.
   */
  [[nodiscard]] std::vector<std::uint8_t> serialize_lists(
    const std::vector<FilterList>& lists
  );
}
