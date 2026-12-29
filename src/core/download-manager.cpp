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
#include <chrono>
#include <fstream>

#include <giomm.h>
#include <glibmm.h>

#include <selain/core/download-manager.hpp>
#include <selain/core/download-path.hpp>
#include <selain/utils/json.hpp>

namespace selain
{
  namespace
  {
    constexpr int k_history_version = 1;
    constexpr std::size_t k_max_history = 200;

    gint64
    now_ms()
    {
      using clock = std::chrono::system_clock;

      return std::chrono::duration_cast<std::chrono::milliseconds>(
        clock::now().time_since_epoch()
      ).count();
    }

    std::filesystem::path
    default_history_path()
    {
      return std::filesystem::path(
        Glib::build_filename(
          Glib::get_user_data_dir(),
          "selain",
          "downloads.json"
        )
      );
    }

    const char*
    status_name(DownloadManager::Status status)
    {
      switch (status)
      {
        case DownloadManager::Status::PENDING:
          return "pending";
        case DownloadManager::Status::DOWNLOADING:
          return "downloading";
        case DownloadManager::Status::FINISHED:
          return "finished";
        case DownloadManager::Status::FAILED:
          return "failed";
        case DownloadManager::Status::CANCELLED:
          return "cancelled";
      }

      return "failed";
    }

    DownloadManager::Status
    parse_status(const Glib::ustring& name)
    {
      if (name == "finished")
      {
        return DownloadManager::Status::FINISHED;
      }
      if (name == "cancelled")
      {
        return DownloadManager::Status::CANCELLED;
      }

      return DownloadManager::Status::FAILED;
    }

    bool
    write_atomic(const std::filesystem::path& target, const std::string& text)
    {
      std::error_code error;

      std::filesystem::create_directories(target.parent_path(), error);
      if (error)
      {
        g_warning(
          "Selain: failed to create download history directory: %s",
          error.message().c_str()
        );
        return false;
      }

      const auto temp = target.string() + ".tmp";
      {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);

        if (!out)
        {
          g_warning("Selain: failed to open download history temp file");
          return false;
        }
        out << text;
        if (!out)
        {
          g_warning("Selain: failed to write download history temp file");
          std::filesystem::remove(temp);
          return false;
        }
      }

      std::filesystem::rename(temp, target, error);
      if (error)
      {
        g_warning(
          "Selain: failed to replace download history: %s",
          error.message().c_str()
        );
        std::filesystem::remove(temp);
        return false;
      }

      return true;
    }

    Glib::ustring
    download_uri(WebKitDownload* download)
    {
      if (auto* request = webkit_download_get_request(download))
      {
        if (const auto* uri = webkit_uri_request_get_uri(request))
        {
          return uri;
        }
      }
      if (auto* response = webkit_download_get_response(download))
      {
        if (const auto* uri = webkit_uri_response_get_uri(response))
        {
          return uri;
        }
      }

      return {};
    }
  }

  struct DownloadManager::LiveDownload
  {
    std::uint64_t id = 0;
    WebKitDownload* download = nullptr;
    Glib::ustring suggested_filename;
    bool destination_requested = false;
    bool failed = false;
    Glib::ustring fail_error;
  };

  DownloadManager::ptr
  DownloadManager::create(const std::filesystem::path& path)
  {
    return Glib::make_refptr_for_instance<DownloadManager>(
      new DownloadManager(path)
    );
  }

  std::filesystem::path
  DownloadManager::default_directory()
  {
    const auto path = Glib::get_user_special_dir(Glib::UserDirectory::DOWNLOAD);

    if (!path.empty())
    {
      return path;
    }

    return Glib::get_home_dir();
  }

  DownloadManager::DownloadManager(const std::filesystem::path& path)
    : Glib::ObjectBase(typeid(DownloadManager))
    , m_path(path.empty() ? default_history_path() : path)
  {
    load();
  }

  DownloadManager::~DownloadManager()
  {
    if (m_session && m_download_started_handler)
    {
      g_signal_handler_disconnect(m_session, m_download_started_handler);
      m_download_started_handler = 0;
    }
    for (auto& live : m_live)
    {
      if (live && live->download)
      {
        webkit_download_cancel(live->download);
        g_object_unref(live->download);
        live->download = nullptr;
      }
    }
    m_live.clear();
    g_clear_object(&m_session);
  }

  void
  DownloadManager::attach(WebKitNetworkSession* session)
  {
    if (!session || m_session)
    {
      return;
    }

    m_session = WEBKIT_NETWORK_SESSION(g_object_ref(session));
    m_download_started_handler = g_signal_connect(
      m_session,
      "download-started",
      G_CALLBACK(on_session_download_started),
      this
    );
  }

  void
  DownloadManager::set_destination_handler(destination_handler_type handler)
  {
    m_destination_handler = std::move(handler);
  }

  void
  DownloadManager::set_notify_handler(notify_handler_type handler)
  {
    m_notify_handler = std::move(handler);
  }

  void
  DownloadManager::set_download_directory(const Glib::ustring& path)
  {
    const auto trimmed = Glib::ustring(path).substr(0);

    if (trimmed.empty())
    {
      m_download_directory.clear();
      return;
    }
    m_download_directory = download::expand_user_path(trimmed);
  }

  std::filesystem::path
  DownloadManager::download_directory() const
  {
    if (!m_download_directory.empty())
    {
      return m_download_directory;
    }

    return default_directory();
  }

  Glib::ustring
  DownloadManager::download_directory_setting() const
  {
    if (m_download_directory.empty())
    {
      return {};
    }

    return m_download_directory.string();
  }

  std::vector<DownloadManager::Entry>
  DownloadManager::entries() const
  {
    auto result = m_entries;

    std::stable_sort(
      std::begin(result),
      std::end(result),
      [](const Entry& a, const Entry& b)
      {
        if (a.is_active() != b.is_active())
        {
          return a.is_active();
        }

        return a.started_at > b.started_at;
      }
    );

    return result;
  }

  std::optional<DownloadManager::Entry>
  DownloadManager::find(std::uint64_t id) const
  {
    if (const auto* entry = find_entry(id))
    {
      return *entry;
    }

    return std::nullopt;
  }

  int
  DownloadManager::active_count() const
  {
    int count = 0;

    for (const auto& entry : m_entries)
    {
      if (entry.is_active())
      {
        ++count;
      }
    }

    return count;
  }

  Glib::ustring
  DownloadManager::suggested_destination(std::uint64_t id) const
  {
    const auto* entry = find_entry(id);

    if (!entry)
    {
      return {};
    }

    const auto path = download::unique_path(
      download_directory() / download::sanitize_filename(entry->filename).raw()
    );

    return path.string();
  }

  std::optional<Glib::ustring>
  DownloadManager::accept_destination(
    std::uint64_t id,
    const Glib::ustring& path
  )
  {
    auto* live = find_live(id);
    auto* entry = find_entry(id);

    if (!live || !live->download || !entry)
    {
      return Glib::ustring("Download is no longer active.");
    }
    if (entry->status != Status::PENDING)
    {
      return Glib::ustring("Download destination is already set.");
    }

    const auto resolved = download::resolve_destination(
      path,
      entry->filename,
      download_directory()
    );

    if (!resolved)
    {
      return Glib::ustring("Destination path is empty.");
    }

    std::error_code error;

    std::filesystem::create_directories(resolved->parent_path(), error);
    if (error)
    {
      return Glib::ustring("Cannot create destination directory.");
    }

    webkit_download_set_allow_overwrite(live->download, FALSE);
    webkit_download_set_destination(
      live->download,
      resolved->string().c_str()
    );
    entry->destination = resolved->string();
    entry->filename = resolved->filename().string();
    entry->status = Status::DOWNLOADING;
    notify("Downloading " + entry->filename, false);
    emit_changed();

    return std::nullopt;
  }

  bool
  DownloadManager::cancel(std::uint64_t id)
  {
    auto* live = find_live(id);

    if (!live || !live->download)
    {
      return false;
    }

    webkit_download_cancel(live->download);

    return true;
  }

  bool
  DownloadManager::remove(std::uint64_t id)
  {
    const auto it = std::find_if(
      std::begin(m_entries),
      std::end(m_entries),
      [id](const Entry& entry)
      {
        return entry.id == id;
      }
    );

    if (it == m_entries.end() || it->is_active())
    {
      return false;
    }

    m_entries.erase(it);
    save();
    emit_changed();

    return true;
  }

  void
  DownloadManager::clear_history()
  {
    m_entries.erase(
      std::remove_if(
        std::begin(m_entries),
        std::end(m_entries),
        [](const Entry& entry)
        {
          return !entry.is_active();
        }
      ),
      std::end(m_entries)
    );
    save();
    emit_changed();
  }

  bool
  DownloadManager::open_file(std::uint64_t id) const
  {
    const auto* entry = find_entry(id);

    if (
      !entry ||
      entry->status != Status::FINISHED ||
      entry->destination.empty()
    )
    {
      return false;
    }
    if (!std::filesystem::exists(entry->destination.raw()))
    {
      return false;
    }

    try
    {
      Gio::AppInfo::launch_default_for_uri(
        Glib::filename_to_uri(entry->destination)
      );
    }
    catch (const Glib::Error& error)
    {
      g_warning(
        "Selain: failed to open download: %s",
        error.what()
      );
      return false;
    }

    return true;
  }

  sigc::signal<void()>&
  DownloadManager::signal_changed()
  {
    return m_signal_changed;
  }

  void
  DownloadManager::load()
  {
    const auto parsed = utils::json::parse_file(m_path);

    if (!parsed || !parsed->is_object())
    {
      return;
    }
    if (const auto it = parsed->find("version");
        it == parsed->end() || !it->is_number_integer() ||
        it->get<int>() != k_history_version)
    {
      return;
    }

    const auto downloads = parsed->find("downloads");

    if (downloads == parsed->end() || !downloads->is_array())
    {
      return;
    }

    for (const auto& item : *downloads)
    {
      if (!item.is_object())
      {
        continue;
      }

      Entry entry;

      if (const auto id = item.find("id");
          id != item.end() && id->is_number_unsigned())
      {
        entry.id = id->get<std::uint64_t>();
      }
      else if (id != item.end() && id->is_number_integer())
      {
        entry.id = static_cast<std::uint64_t>(id->get<std::int64_t>());
      }
      entry.uri = utils::json::get_string(item, "uri");
      entry.filename = utils::json::get_string(item, "filename");
      entry.destination = utils::json::get_string(item, "destination");
      entry.status = parse_status(utils::json::get_string(item, "status"));
      entry.error = utils::json::get_string(item, "error");
      if (const auto received = utils::json::get_number(item, "received"))
      {
        entry.received = static_cast<std::uint64_t>(*received);
      }
      if (const auto total = utils::json::get_number(item, "total"))
      {
        entry.total = static_cast<std::uint64_t>(*total);
      }
      if (const auto started = utils::json::get_number(item, "started_at"))
      {
        entry.started_at = static_cast<gint64>(*started);
      }
      if (const auto finished = utils::json::get_number(item, "finished_at"))
      {
        entry.finished_at = static_cast<gint64>(*finished);
      }
      if (entry.status == Status::FINISHED)
      {
        entry.progress = 1.0;
      }
      if (entry.id == 0)
      {
        continue;
      }
      m_next_id = std::max(m_next_id, entry.id + 1);
      m_entries.push_back(std::move(entry));
    }
  }

  void
  DownloadManager::save() const
  {
    inja::json json;
    inja::json downloads = inja::json::array();
    std::size_t stored = 0;

    json["version"] = k_history_version;
    auto stored_entries = m_entries;

    std::stable_sort(
      std::begin(stored_entries),
      std::end(stored_entries),
      [](const Entry& a, const Entry& b)
      {
        return a.started_at > b.started_at;
      }
    );
    for (const auto& entry : stored_entries)
    {
      if (entry.is_active())
      {
        continue;
      }
      if (stored >= k_max_history)
      {
        break;
      }

      inja::json item;

      item["id"] = entry.id;
      item["uri"] = entry.uri.raw();
      item["filename"] = entry.filename.raw();
      item["destination"] = entry.destination.raw();
      item["status"] = status_name(entry.status);
      item["received"] = entry.received;
      item["total"] = entry.total;
      item["error"] = entry.error.raw();
      item["started_at"] = entry.started_at;
      item["finished_at"] = entry.finished_at;
      downloads.push_back(std::move(item));
      ++stored;
    }
    json["downloads"] = std::move(downloads);
    write_atomic(m_path, json.dump(2));
  }

  void
  DownloadManager::emit_changed()
  {
    m_signal_changed.emit();
  }

  void
  DownloadManager::notify(const Glib::ustring& message, bool error)
  {
    if (m_notify_handler)
    {
      m_notify_handler(message, error);
    }
  }

  void
  DownloadManager::on_download_started(WebKitDownload* download)
  {
    if (!download)
    {
      return;
    }

    auto live = std::make_unique<LiveDownload>();
    Entry entry;

    live->id = m_next_id++;
    live->download = WEBKIT_DOWNLOAD(g_object_ref(download));
    entry.id = live->id;
    entry.uri = download_uri(download);
    entry.filename = "download";
    entry.status = Status::PENDING;
    entry.started_at = now_ms();
    if (auto* response = webkit_download_get_response(download))
    {
      entry.total = webkit_uri_response_get_content_length(response);
      if (const auto* suggested =
            webkit_uri_response_get_suggested_filename(response))
      {
        entry.filename = download::sanitize_filename(suggested);
      }
    }

    g_signal_connect(
      download,
      "decide-destination",
      G_CALLBACK(on_decide_destination),
      this
    );
    g_signal_connect(
      download,
      "created-destination",
      G_CALLBACK(on_created_destination),
      this
    );
    g_signal_connect(
      download,
      "received-data",
      G_CALLBACK(on_received_data),
      this
    );
    g_signal_connect(
      download,
      "failed",
      G_CALLBACK(on_failed),
      this
    );
    g_signal_connect(
      download,
      "finished",
      G_CALLBACK(on_finished),
      this
    );

    m_entries.insert(m_entries.begin(), std::move(entry));
    m_live.push_back(std::move(live));
    emit_changed();
  }

  void
  DownloadManager::request_destination(
    LiveDownload& live,
    const Glib::ustring& suggested
  )
  {
    auto* entry = find_entry(live.id);

    if (!entry || live.destination_requested)
    {
      return;
    }

    live.destination_requested = true;
    live.suggested_filename = download::sanitize_filename(
      suggested.empty() ? entry->filename : suggested
    );
    entry->filename = live.suggested_filename;
    emit_changed();

    if (m_destination_handler)
    {
      m_destination_handler(live.id);
      return;
    }

    if (const auto error = accept_destination(
          live.id,
          suggested_destination(live.id)
        ))
    {
      notify(*error, true);
      cancel(live.id);
    }
  }

  void
  DownloadManager::finish_live(
    LiveDownload& live,
    Status status,
    const Glib::ustring& error
  )
  {
    auto* entry = find_entry(live.id);

    if (entry && entry->is_active())
    {
      entry->status = status;
      entry->error = error;
      entry->finished_at = now_ms();
      if (live.download)
      {
        entry->received = webkit_download_get_received_data_length(
          live.download
        );
        entry->progress = status == Status::FINISHED
          ? 1.0
          : webkit_download_get_estimated_progress(live.download);
        if (const auto* destination =
              webkit_download_get_destination(live.download))
        {
          entry->destination = destination;
          entry->filename = std::filesystem::path(destination)
            .filename()
            .string();
        }
      }
      if (status == Status::FINISHED)
      {
        notify("Downloaded " + entry->filename, false);
      }
      else if (status == Status::CANCELLED)
      {
        notify("Download cancelled: " + entry->filename, false);
      }
      else
      {
        notify(
          error.empty()
            ? "Download failed: " + entry->filename
            : "Download failed: " + error,
          true
        );
      }
    }

    if (live.download)
    {
      g_signal_handlers_disconnect_by_data(live.download, this);
      g_object_unref(live.download);
      live.download = nullptr;
    }

    m_live.erase(
      std::remove_if(
        std::begin(m_live),
        std::end(m_live),
        [&live](const std::unique_ptr<LiveDownload>& item)
        {
          return item.get() == &live;
        }
      ),
      std::end(m_live)
    );
    save();
    emit_changed();
  }

  DownloadManager::LiveDownload*
  DownloadManager::find_live(std::uint64_t id)
  {
    for (auto& live : m_live)
    {
      if (live && live->id == id)
      {
        return live.get();
      }
    }

    return nullptr;
  }

  DownloadManager::LiveDownload*
  DownloadManager::find_live(WebKitDownload* download)
  {
    for (auto& live : m_live)
    {
      if (live && live->download == download)
      {
        return live.get();
      }
    }

    return nullptr;
  }

  DownloadManager::Entry*
  DownloadManager::find_entry(std::uint64_t id)
  {
    for (auto& entry : m_entries)
    {
      if (entry.id == id)
      {
        return &entry;
      }
    }

    return nullptr;
  }

  const DownloadManager::Entry*
  DownloadManager::find_entry(std::uint64_t id) const
  {
    for (const auto& entry : m_entries)
    {
      if (entry.id == id)
      {
        return &entry;
      }
    }

    return nullptr;
  }

  void
  DownloadManager::on_session_download_started(
    WebKitNetworkSession*,
    WebKitDownload* download,
    DownloadManager* manager
  )
  {
    manager->on_download_started(download);
  }

  gboolean
  DownloadManager::on_decide_destination(
    WebKitDownload* download,
    gchar* suggested_filename,
    DownloadManager* manager
  )
  {
    auto* live = manager->find_live(download);

    if (!live)
    {
      return FALSE;
    }

    manager->request_destination(
      *live,
      suggested_filename ? suggested_filename : ""
    );

    return TRUE;
  }

  void
  DownloadManager::on_created_destination(
    WebKitDownload* download,
    gchar* destination,
    DownloadManager* manager
  )
  {
    auto* live = manager->find_live(download);
    auto* entry = live ? manager->find_entry(live->id) : nullptr;

    if (!entry)
    {
      return;
    }
    if (destination && *destination)
    {
      entry->destination = destination;
      entry->filename = std::filesystem::path(destination).filename().string();
    }
    if (auto* response = webkit_download_get_response(download))
    {
      entry->total = webkit_uri_response_get_content_length(response);
    }
    manager->emit_changed();
  }

  void
  DownloadManager::on_received_data(
    WebKitDownload* download,
    guint64,
    DownloadManager* manager
  )
  {
    auto* live = manager->find_live(download);
    auto* entry = live ? manager->find_entry(live->id) : nullptr;

    if (!entry)
    {
      return;
    }

    entry->received = webkit_download_get_received_data_length(download);
    entry->progress = webkit_download_get_estimated_progress(download);
    if (entry->status == Status::PENDING)
    {
      entry->status = Status::DOWNLOADING;
    }
    manager->emit_changed();
  }

  void
  DownloadManager::on_failed(
    WebKitDownload* download,
    GError* error,
    DownloadManager* manager
  )
  {
    auto* live = manager->find_live(download);

    if (!live)
    {
      return;
    }

    live->failed = true;
    if (error && error->message)
    {
      live->fail_error = error->message;
    }
    if (
      error &&
      error->domain == WEBKIT_DOWNLOAD_ERROR &&
      error->code == WEBKIT_DOWNLOAD_ERROR_CANCELLED_BY_USER
    )
    {
      live->fail_error = "Cancelled";
    }
  }

  void
  DownloadManager::on_finished(
    WebKitDownload* download,
    DownloadManager* manager
  )
  {
    auto* live = manager->find_live(download);

    if (!live)
    {
      return;
    }

    Status status = Status::FINISHED;
    Glib::ustring error;

    if (live->failed)
    {
      status = live->fail_error == "Cancelled"
        ? Status::CANCELLED
        : Status::FAILED;
      error = live->fail_error;
    }
    manager->finish_live(*live, status, error);
  }
}
