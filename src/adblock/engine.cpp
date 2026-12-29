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
#include <selain/adblock/engine.hpp>
#include <selain/adblock/ffi.h>

#include <utility>

namespace selain::adblock
{
  namespace
  {
    [[nodiscard]] std::string
    take_c_string(char* text)
    {
      if (!text)
      {
        return {};
      }
      std::string out(text);
      selain_adblock_string_free(text);
      return out;
    }

    [[nodiscard]] std::vector<const char*>
    c_strs(const std::vector<std::string>& values)
    {
      std::vector<const char*> out;
      out.reserve(values.size());
      for (const auto& value : values)
      {
        out.push_back(value.c_str());
      }
      return out;
    }
  }

  Engine::Engine(void* handle)
    : m_handle(handle)
  {
  }

  Engine::Engine(Engine&& other) noexcept
    : m_handle(other.m_handle)
  {
    other.m_handle = nullptr;
  }

  Engine&
  Engine::operator=(Engine&& other) noexcept
  {
    if (this != &other)
    {
      if (m_handle)
      {
        selain_adblock_engine_destroy(
          static_cast<SelainAdblockEngine*>(m_handle)
        );
      }
      m_handle = other.m_handle;
      other.m_handle = nullptr;
    }
    return *this;
  }

  Engine::~Engine()
  {
    if (m_handle)
    {
      selain_adblock_engine_destroy(
        static_cast<SelainAdblockEngine*>(m_handle)
      );
    }
  }

  Engine
  Engine::from_lists(const std::vector<FilterList>& lists)
  {
    std::vector<SelainAdblockList> raw;
    raw.reserve(lists.size());
    for (const auto& list : lists)
    {
      raw.push_back(SelainAdblockList{
        list.text.c_str(),
        static_cast<int>(list.format),
      });
    }

    return Engine(selain_adblock_engine_create_from_lists(
      raw.empty() ? nullptr : raw.data(),
      raw.size()
    ));
  }

  Engine
  Engine::deserialize(const std::vector<std::uint8_t>& data)
  {
    if (data.empty())
    {
      return {};
    }
    return Engine(selain_adblock_engine_deserialize(data.data(), data.size()));
  }

  std::vector<std::uint8_t>
  Engine::serialize() const
  {
    if (!m_handle)
    {
      return {};
    }

    std::uint8_t* data = nullptr;
    std::size_t len = 0;
    if (
      selain_adblock_engine_serialize(
        static_cast<const SelainAdblockEngine*>(m_handle),
        &data,
        &len
      ) != 0 ||
      !data
    )
    {
      return {};
    }

    std::vector<std::uint8_t> out(data, data + len);
    selain_adblock_bytes_free(data, len);
    return out;
  }

  bool
  Engine::should_block(
    std::string_view url,
    std::string_view source_url,
    std::string_view request_type,
    std::string_view method
  ) const
  {
    if (!m_handle)
    {
      return false;
    }

    const std::string url_text(url);
    const std::string source_text(source_url);
    const std::string type_text(request_type);
    const std::string method_text(method);

    return selain_adblock_engine_should_block(
      static_cast<const SelainAdblockEngine*>(m_handle),
      url_text.c_str(),
      source_text.c_str(),
      type_text.c_str(),
      method_text.c_str()
    ) != 0;
  }

  std::string
  Engine::cosmetic_resources(std::string_view url) const
  {
    if (!m_handle)
    {
      return "{\"hide_selectors\":[],\"procedural_actions\":[],\"exceptions\":[],"
        "\"injected_script\":\"\",\"generichide\":false}";
    }

    const std::string url_text(url);
    return take_c_string(selain_adblock_engine_cosmetic_resources(
      static_cast<const SelainAdblockEngine*>(m_handle),
      url_text.c_str()
    ));
  }

  std::string
  Engine::hidden_class_id_selectors(
    const std::vector<std::string>& classes,
    const std::vector<std::string>& ids,
    const std::vector<std::string>& exceptions
  ) const
  {
    if (!m_handle)
    {
      return "[]";
    }

    const auto class_ptrs = c_strs(classes);
    const auto id_ptrs = c_strs(ids);
    const auto exception_ptrs = c_strs(exceptions);

    return take_c_string(selain_adblock_engine_hidden_class_id_selectors(
      static_cast<const SelainAdblockEngine*>(m_handle),
      class_ptrs.empty() ? nullptr : class_ptrs.data(),
      class_ptrs.size(),
      id_ptrs.empty() ? nullptr : id_ptrs.data(),
      id_ptrs.size(),
      exception_ptrs.empty() ? nullptr : exception_ptrs.data(),
      exception_ptrs.size()
    ));
  }

  std::vector<std::uint8_t>
  serialize_lists(const std::vector<FilterList>& lists)
  {
    return Engine::from_lists(lists).serialize();
  }
}
