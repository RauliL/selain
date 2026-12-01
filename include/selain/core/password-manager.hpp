/*
 * Copyright (c) 2019-2026, Rauli Laine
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

#include <glibmm.h>

namespace selain
{
  /**
   * Abstract base class for password manager implementation.
   */
  class PasswordManager : public Glib::Object
  {
  public:
    using ptr = Glib::RefPtr<PasswordManager>;
    using const_ptr = Glib::RefPtr<const PasswordManager>;

    enum FillMode
    {
      BOTH,
      USERNAME,
      PASSWORD,
    };

    struct Entry
    {
      Glib::ustring username;
      Glib::ustring password;
    };

    using callback_type = std::function<void(
      const std::optional<Entry>&,
      const std::optional<Glib::ustring>&
    )>;

    /**
     * Searches for password entries for given hostname/domain.
     */
    virtual std::vector<Glib::ustring> find_entries(
      const Glib::ustring& host
    ) const = 0;

    /**
     * Attempts to retrieve an named password entry from the manager.
     */
    virtual void fetch(
      const Glib::ustring& entry,
      const callback_type& callback
    ) const = 0;
  };
}
