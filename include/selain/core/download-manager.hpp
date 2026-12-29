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
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <glibmm.h>
#include <sigc++/sigc++.h>
#include <webkit/webkit.h>

namespace selain
{
  /**
   * Tracks WebKit downloads, prompts for a destination, and persists history.
   */
  class DownloadManager : public Glib::Object
  {
  public:
    using ptr = Glib::RefPtr<DownloadManager>;
    using const_ptr = Glib::RefPtr<const DownloadManager>;

    enum class Status
    {
      PENDING,
      DOWNLOADING,
      FINISHED,
      FAILED,
      CANCELLED,
    };

    struct Entry
    {
      std::uint64_t id = 0;
      Glib::ustring uri;
      Glib::ustring filename;
      Glib::ustring destination;
      Status status = Status::PENDING;
      double progress = 0.0;
      std::uint64_t received = 0;
      std::uint64_t total = 0;
      Glib::ustring error;
      gint64 started_at = 0;
      gint64 finished_at = 0;

      inline bool is_active() const
      {
        return status == Status::PENDING || status == Status::DOWNLOADING;
      }
    };

    using destination_handler_type = std::function<void(std::uint64_t id)>;
    using notify_handler_type = std::function<void(
      const Glib::ustring& message,
      bool error
    )>;

    /**
     * Opens download history. When @p path is empty, uses
     * `~/.local/share/selain/downloads.json`.
     */
    static ptr create(const std::filesystem::path& path = {});

    /**
     * Returns user's default download directory, or home directory if the
     * download directory cannot be determined.
     */
    static std::filesystem::path default_directory();

    ~DownloadManager() override;

    /**
     * Connects to @p session `download-started`. Safe to call once.
     */
    void attach(WebKitNetworkSession* session);

    void set_destination_handler(destination_handler_type handler);
    void set_notify_handler(notify_handler_type handler);

    /**
     * Directory used when the destination prompt is accepted with a relative
     * path, and as the default save location. Empty restores the system
     * Downloads directory.
     */
    void set_download_directory(const Glib::ustring& path);
    std::filesystem::path download_directory() const;
    Glib::ustring download_directory_setting() const;

    /**
     * Newest entries first, including in-progress downloads.
     */
    std::vector<Entry> entries() const;
    std::optional<Entry> find(std::uint64_t id) const;
    int active_count() const;

    /**
     * Default path shown in the destination prompt for @p id.
     */
    Glib::ustring suggested_destination(std::uint64_t id) const;

    /**
     * Accepts a destination for a pending download. Returns an error message
     * on failure.
     */
    std::optional<Glib::ustring> accept_destination(
      std::uint64_t id,
      const Glib::ustring& path
    );

    /**
     * Cancels an in-progress download. Returns false when @p id is unknown
     * or already finished.
     */
    bool cancel(std::uint64_t id);

    /**
     * Removes a finished, failed, or cancelled entry from history.
     */
    bool remove(std::uint64_t id);

    /**
     * Drops finished, failed, and cancelled entries. Active downloads stay.
     */
    void clear_history();

    /**
     * Opens a finished download with the default application.
     */
    bool open_file(std::uint64_t id) const;

    sigc::signal<void()>& signal_changed();

  private:
    struct LiveDownload;

    explicit DownloadManager(const std::filesystem::path& path);

    void load();
    void save() const;
    void emit_changed();
    void notify(const Glib::ustring& message, bool error);
    void on_download_started(WebKitDownload* download);
    void request_destination(LiveDownload& live, const Glib::ustring& suggested);
    void finish_live(LiveDownload& live, Status status, const Glib::ustring& error);
    LiveDownload* find_live(std::uint64_t id);
    LiveDownload* find_live(WebKitDownload* download);
    Entry* find_entry(std::uint64_t id);
    const Entry* find_entry(std::uint64_t id) const;
    static void on_session_download_started(
      WebKitNetworkSession*,
      WebKitDownload* download,
      DownloadManager* manager
    );
    static gboolean on_decide_destination(
      WebKitDownload* download,
      gchar* suggested_filename,
      DownloadManager* manager
    );
    static void on_created_destination(
      WebKitDownload* download,
      gchar* destination,
      DownloadManager* manager
    );
    static void on_received_data(
      WebKitDownload* download,
      guint64 data_length,
      DownloadManager* manager
    );
    static void on_failed(
      WebKitDownload* download,
      GError* error,
      DownloadManager* manager
    );
    static void on_finished(
      WebKitDownload* download,
      DownloadManager* manager
    );

  private:
    std::filesystem::path m_path;
    std::filesystem::path m_download_directory;
    WebKitNetworkSession* m_session = nullptr;
    gulong m_download_started_handler = 0;
    std::uint64_t m_next_id = 1;
    std::vector<Entry> m_entries;
    std::vector<std::unique_ptr<LiveDownload>> m_live;
    destination_handler_type m_destination_handler;
    notify_handler_type m_notify_handler;
    sigc::signal<void()> m_signal_changed;
  };
}
