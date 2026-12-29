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
#include <selain/adblock/easylist.hpp>

#include <cctype>

namespace selain::adblock
{
  namespace
  {
    [[nodiscard]] std::string_view
    trim(std::string_view text)
    {
      while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front())))
      {
        text.remove_prefix(1);
      }
      while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back())))
      {
        text.remove_suffix(1);
      }
      return text;
    }

    [[nodiscard]] bool
    is_hosts_ip(std::string_view token)
    {
      return token == "0.0.0.0" ||
        token == "127.0.0.1" ||
        token == "::1" ||
        token == "::";
    }

    [[nodiscard]] bool
    is_hosts_line(std::string_view line)
    {
      const auto space = line.find_first_of(" \t");
      if (space == std::string_view::npos || !is_hosts_ip(line.substr(0, space)))
      {
        return false;
      }

      auto rest = trim(line.substr(space));
      if (rest.empty() || rest.front() == '#')
      {
        return false;
      }

      // EasyList rules can mention a loopback address, e.g. 127.0.0.1##.ad.
      return rest.find('#') == std::string_view::npos &&
        rest.find('/') == std::string_view::npos &&
        rest.find('^') == std::string_view::npos &&
        rest.find('|') == std::string_view::npos &&
        rest.find('*') == std::string_view::npos;
    }
  }

  bool
  looks_like_content_blocker_json(std::string_view text)
  {
    auto trimmed = trim(text);
    if (trimmed.empty() || trimmed.front() != '[')
    {
      return false;
    }
    trimmed.remove_prefix(1);
    trimmed = trim(trimmed);
    // EasyList headers also start with '[', e.g. "[Adblock Plus 2.0]".
    // Real content-blocker JSON is an array of objects, or empty "[]".
    return trimmed.empty() || trimmed.front() == '{' || trimmed.front() == ']';
  }

  bool
  looks_like_hosts_list(std::string_view text)
  {
    std::size_t hosts = 0;
    std::size_t other = 0;
    std::size_t start = 0;

    while (start <= text.size())
    {
      const auto end = text.find('\n', start);
      auto line = trim(text.substr(
        start,
        end == std::string_view::npos ? std::string_view::npos : end - start
      ));
      if (!line.empty() && line.back() == '\r')
      {
        line.remove_suffix(1);
        line = trim(line);
      }

      if (!line.empty() && line.front() != '#' && line.front() != '!')
      {
        if (is_hosts_line(line))
        {
          ++hosts;
        } else {
          ++other;
        }
      }

      if (end == std::string_view::npos)
      {
        break;
      }
      start = end + 1;
    }

    return hosts > 0 && hosts >= other;
  }
}
