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
#include <format>
#include <queue>

#include <selain/core/download-manager.hpp>
#include <selain/core/download-path.hpp>
#include <selain/ui/download-dialog.hpp>
#include <selain/ui/gtk-compat.hpp>
#include <selain/ui/window.hpp>
#include <selain/utils/string.hpp>

namespace selain::ui
{
  class DownloadListDialog;

  namespace
  {
    struct DestinationRequest
    {
      Window* window = nullptr;
      DownloadManager* manager = nullptr;
      std::uint64_t id = 0;
    };

    std::queue<DestinationRequest> g_destination_queue;
    bool g_destination_prompt_open = false;
    DownloadListDialog* g_download_list = nullptr;

    Glib::ustring
    status_label(const DownloadManager::Entry& entry)
    {
      switch (entry.status)
      {
        case DownloadManager::Status::PENDING:
          return "Waiting for destination";
        case DownloadManager::Status::DOWNLOADING:
        {
          const auto percent = static_cast<int>(entry.progress * 100.0);

          if (entry.total > 0)
          {
            return std::format(
              "Downloading {}%  {} / {}",
              percent,
              download::format_bytes(entry.received).raw(),
              download::format_bytes(entry.total).raw()
            );
          }

          return std::format(
            "Downloading {}%  {}",
            percent,
            download::format_bytes(entry.received).raw()
          );
        }
        case DownloadManager::Status::FINISHED:
          return entry.total > 0
            ? "Finished  " + download::format_bytes(entry.total)
            : "Finished  " + download::format_bytes(entry.received);
        case DownloadManager::Status::FAILED:
          return entry.error.empty()
            ? Glib::ustring("Failed")
            : "Failed: " + entry.error;
        case DownloadManager::Status::CANCELLED:
          return "Cancelled";
      }

      return {};
    }

    void show_next_destination_prompt();
  }

  class DestinationDialog : public Gtk::Window
  {
  public:
    DestinationDialog(
      selain::ui::Window& parent,
      DownloadManager& manager,
      std::uint64_t id
    )
      : m_parent(parent)
      , m_manager(manager)
      , m_id(id)
      , m_box(Gtk::Orientation::VERTICAL)
      , m_buttons(Gtk::Orientation::HORIZONTAL)
      , m_key_controller(Gtk::EventControllerKey::create())
    {
      const auto entry = manager.find(id);
      const auto filename = entry ? entry->filename : Glib::ustring("download");
      const auto uri = entry ? entry->uri : Glib::ustring();

      set_title("Download");
      set_modal(true);
      set_transient_for(parent);
      set_destroy_with_parent(true);
      set_default_size(520, 180);
      set_hide_on_close(true);
      add_css_class("selain-download-dialog");

      m_heading.set_text("Save " + filename);
      m_heading.add_css_class("title-label");
      m_heading.set_halign(Gtk::Align::START);
      m_heading.set_wrap(true);
      m_heading.set_margin_start(12);
      m_heading.set_margin_end(12);
      m_heading.set_margin_top(12);

      m_uri.set_text(uri);
      m_uri.add_css_class("secondary-label");
      m_uri.set_halign(Gtk::Align::START);
      m_uri.set_ellipsize(Pango::EllipsizeMode::END);
      m_uri.set_margin_start(12);
      m_uri.set_margin_end(12);
      m_uri.set_margin_top(4);

      m_hint.set_text("Enter to save, Esc to cancel, path is editable");
      m_hint.add_css_class("secondary-label");
      m_hint.set_halign(Gtk::Align::START);
      m_hint.set_margin_start(12);
      m_hint.set_margin_end(12);
      m_hint.set_margin_top(8);

      m_path.set_text(manager.suggested_destination(id));
      m_path.set_hexpand(true);
      m_path.set_margin_start(12);
      m_path.set_margin_end(12);
      m_path.set_margin_top(8);
      m_path.set_activates_default(true);

      m_browse.set_label("Browse…");
      m_cancel.set_label("Cancel");
      m_save.set_label("Save");
      m_save.add_css_class("suggested-action");
      m_buttons.set_spacing(8);
      m_buttons.set_halign(Gtk::Align::END);
      m_buttons.set_margin_start(12);
      m_buttons.set_margin_end(12);
      m_buttons.set_margin_top(12);
      m_buttons.set_margin_bottom(12);
      m_buttons.append(m_browse);
      m_buttons.append(m_cancel);
      m_buttons.append(m_save);

      m_box.append(m_heading);
      m_box.append(m_uri);
      m_box.append(m_hint);
      m_box.append(m_path);
      m_box.append(m_buttons);
      set_child(m_box);
      set_default_widget(m_save);

      m_save.signal_clicked().connect(sigc::mem_fun(
        *this,
        &DestinationDialog::accept
      ));
      m_cancel.signal_clicked().connect(sigc::mem_fun(
        *this,
        &DestinationDialog::reject
      ));
      m_browse.signal_clicked().connect(sigc::mem_fun(
        *this,
        &DestinationDialog::browse
      ));
      m_path.signal_activate().connect(sigc::mem_fun(
        *this,
        &DestinationDialog::accept
      ));

      m_key_controller->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
      m_key_controller->signal_key_pressed().connect(
        sigc::mem_fun(*this, &DestinationDialog::on_key_pressed),
        false
      );
      add_controller(m_key_controller);

      signal_close_request().connect(
        [this]() -> bool
        {
          reject();
          return true;
        },
        false
      );
    }

    ~DestinationDialog() override
    {
      while (auto* child = m_box.get_first_child())
      {
        m_box.remove(*child);
      }
    }

    void focus_path()
    {
      m_path.grab_focus();
      m_path.select_region(0, -1);
    }

  private:
    bool on_key_pressed(guint keyval, guint, Gdk::ModifierType)
    {
      if (keyval == GDK_KEY_Escape)
      {
        reject();
        return true;
      }

      return false;
    }

    void accept()
    {
      if (m_done)
      {
        return;
      }

      const auto path = utils::string::trim(m_path.get_text());

      if (const auto error = m_manager.accept_destination(m_id, path))
      {
        m_parent.show_error(*error);
        m_path.grab_focus();
        return;
      }

      m_done = true;
      close_dialog();
    }

    void reject()
    {
      if (m_done)
      {
        return;
      }

      m_done = true;
      m_manager.cancel(m_id);
      close_dialog();
    }

    void browse()
    {
      auto dialog = Gtk::FileDialog::create();
      const auto current = download::expand_user_path(m_path.get_text());

      dialog->set_title("Save download");
      dialog->set_modal(true);
      dialog->set_initial_name(current.filename().string());
      if (!current.parent_path().empty())
      {
        dialog->set_initial_folder(
          Gio::File::create_for_path(current.parent_path().string())
        );
      }
      dialog->save(
        *this,
        [this, dialog](const Glib::RefPtr<Gio::AsyncResult>& result)
        {
          try
          {
            if (const auto file = dialog->save_finish(result))
            {
              m_path.set_text(file->get_path());
              m_path.grab_focus();
            }
          }
          catch (const Gtk::DialogError&)
          {
          }
          catch (const Glib::Error& error)
          {
            m_parent.show_error(error.what());
          }
        }
      );
    }

    void close_dialog()
    {
      set_visible(false);
      Glib::signal_idle().connect_once([this]() {
        delete this;
        g_destination_prompt_open = false;
        show_next_destination_prompt();
      });
    }

  private:
    selain::ui::Window& m_parent;
    DownloadManager& m_manager;
    std::uint64_t m_id;
    bool m_done = false;
    Gtk::Box m_box;
    Gtk::Box m_buttons;
    Gtk::Label m_heading;
    Gtk::Label m_uri;
    Gtk::Label m_hint;
    Gtk::Entry m_path;
    Gtk::Button m_browse;
    Gtk::Button m_cancel;
    Gtk::Button m_save;
    Glib::RefPtr<Gtk::EventControllerKey> m_key_controller;
  };

  class DownloadRow : public Gtk::ListBoxRow
  {
  public:
    explicit DownloadRow(const DownloadManager::Entry& entry)
      : m_id(entry.id)
      , m_box(Gtk::Orientation::VERTICAL)
      , m_title(entry.filename.empty() ? entry.uri : entry.filename)
      , m_secondary(
          status_label(entry) +
          (entry.destination.empty() ? "" : "  " + entry.destination)
        )
    {
      add_css_class("list-row");
      m_title.add_css_class("title-label");
      m_title.set_halign(Gtk::Align::START);
      m_title.set_ellipsize(Pango::EllipsizeMode::END);
      m_title.set_xalign(0.0f);
      m_secondary.add_css_class("secondary-label");
      m_secondary.set_halign(Gtk::Align::START);
      m_secondary.set_ellipsize(Pango::EllipsizeMode::END);
      m_secondary.set_xalign(0.0f);
      m_box.set_margin_start(8);
      m_box.set_margin_end(8);
      m_box.set_margin_top(4);
      m_box.set_margin_bottom(4);
      m_box.append(m_title);
      m_box.append(m_secondary);
      set_child(m_box);
    }

    std::uint64_t id() const
    {
      return m_id;
    }

  private:
    std::uint64_t m_id;
    Gtk::Box m_box;
    Gtk::Label m_title;
    Gtk::Label m_secondary;
  };

  class DownloadListDialog : public Gtk::Window
  {
  public:
    DownloadListDialog(selain::ui::Window& parent, DownloadManager& manager)
      : m_parent(parent)
      , m_manager(manager)
      , m_box(Gtk::Orientation::VERTICAL)
      , m_buttons(Gtk::Orientation::HORIZONTAL)
      , m_key_controller(Gtk::EventControllerKey::create())
    {
      set_title("Downloads");
      set_modal(true);
      set_transient_for(parent);
      set_destroy_with_parent(true);
      set_default_size(560, 400);
      set_hide_on_close(true);
      add_css_class("selain-list-dialog");
      add_css_class("selain-download-dialog");

      m_filter.add_css_class("filter-entry");
      m_filter.set_placeholder_text("Filter downloads…");
      m_filter.set_hexpand(true);
      m_filter.set_margin_start(8);
      m_filter.set_margin_end(8);
      m_filter.set_margin_top(8);
      m_filter.set_margin_bottom(4);

      m_help.set_text(
        "j/k move  Enter open  x cancel/remove  C clear history  / filter  Esc close"
      );
      m_help.add_css_class("secondary-label");
      m_help.set_halign(Gtk::Align::START);
      m_help.set_margin_start(8);
      m_help.set_margin_end(8);
      m_help.set_margin_bottom(4);

      m_list.add_css_class("entry-list");
      m_list.set_selection_mode(Gtk::SelectionMode::SINGLE);
      m_list.set_activate_on_single_click(false);

      m_scrolled.set_policy(
        Gtk::PolicyType::AUTOMATIC,
        Gtk::PolicyType::AUTOMATIC
      );
      m_scrolled.set_vexpand(true);
      m_scrolled.set_child(m_list);

      m_open.set_label("Open");
      m_cancel.set_label("Cancel");
      m_clear.set_label("Clear history");
      m_close.set_label("Close");
      m_buttons.set_spacing(8);
      m_buttons.set_halign(Gtk::Align::END);
      m_buttons.set_margin_start(8);
      m_buttons.set_margin_end(8);
      m_buttons.set_margin_top(8);
      m_buttons.set_margin_bottom(8);
      m_buttons.append(m_open);
      m_buttons.append(m_cancel);
      m_buttons.append(m_clear);
      m_buttons.append(m_close);

      m_box.append(m_filter);
      m_box.append(m_help);
      m_box.append(m_scrolled);
      m_box.append(m_buttons);
      set_child(m_box);

      m_filter.signal_changed().connect(sigc::mem_fun(
        *this,
        &DownloadListDialog::rebuild
      ));
      m_list.signal_row_activated().connect(
        [this](Gtk::ListBoxRow*)
        {
          open_selected();
        }
      );
      m_open.signal_clicked().connect(sigc::mem_fun(
        *this,
        &DownloadListDialog::open_selected
      ));
      m_cancel.signal_clicked().connect(sigc::mem_fun(
        *this,
        &DownloadListDialog::cancel_or_remove_selected
      ));
      m_clear.signal_clicked().connect(sigc::mem_fun(
        *this,
        &DownloadListDialog::clear_history
      ));
      m_close.signal_clicked().connect(sigc::mem_fun(
        *this,
        &DownloadListDialog::close_dialog
      ));

      m_key_controller->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
      m_key_controller->signal_key_pressed().connect(
        sigc::mem_fun(*this, &DownloadListDialog::on_key_pressed),
        false
      );
      add_controller(m_key_controller);

      signal_close_request().connect(
        [this]() -> bool
        {
          close_dialog();
          return true;
        },
        false
      );

      m_changed = m_manager.signal_changed().connect(sigc::mem_fun(
        *this,
        &DownloadListDialog::rebuild
      ));
      rebuild();
    }

    ~DownloadListDialog() override
    {
      if (m_changed.connected())
      {
        m_changed.disconnect();
      }
      while (auto* child = m_box.get_first_child())
      {
        m_box.remove(*child);
      }
      if (g_download_list == this)
      {
        g_download_list = nullptr;
      }
    }

    void focus_list()
    {
      m_list.grab_focus();
    }

  private:
    const DownloadManager::Entry* selected_entry() const
    {
      auto* row = m_list.get_selected_row();
      auto* list_row = dynamic_cast<const DownloadRow*>(row);

      if (!list_row)
      {
        return nullptr;
      }
      for (const auto& entry : m_visible)
      {
        if (entry.id == list_row->id())
        {
          return &entry;
        }
      }

      return nullptr;
    }

    void rebuild()
    {
      const auto selected_id = selected_entry() ? selected_entry()->id : 0;
      const auto query = m_filter.get_text();
      const auto all = m_manager.entries();
      int selected_row = 0;

      gtk_compat::remove_all(m_list);
      m_visible.clear();
      for (const auto& entry : all)
      {
        const auto haystack =
          entry.filename + ' ' + entry.uri + ' ' + entry.destination + ' ' +
          status_label(entry);

        if (
          !query.empty() &&
          !utils::string::fuzzy_match_score(haystack, query)
        )
        {
          continue;
        }
        if (entry.id == selected_id)
        {
          selected_row = static_cast<int>(m_visible.size());
        }
        m_visible.push_back(entry);
        m_list.append(*Gtk::make_managed<DownloadRow>(entry));
      }

      if (!m_visible.empty())
      {
        select_index(selected_row);
      }
      update_buttons();
    }

    void select_index(int index)
    {
      if (m_visible.empty())
      {
        return;
      }

      const auto count = static_cast<int>(m_visible.size());
      const auto clamped = std::clamp(index, 0, count - 1);

      if (auto* row = m_list.get_row_at_index(clamped))
      {
        m_list.select_row(*row);
        if (!m_filter.has_focus())
        {
          row->grab_focus();
        }
      }
      update_buttons();
    }

    void move_selection(int delta)
    {
      auto* selected = m_list.get_selected_row();
      const int current = selected ? selected->get_index() : 0;
      const auto count = static_cast<int>(m_visible.size());

      if (count == 0)
      {
        return;
      }

      auto next = current + delta;

      if (next < 0)
      {
        next = count - 1;
      }
      else if (next >= count)
      {
        next = 0;
      }
      select_index(next);
    }

    void update_buttons()
    {
      const auto* entry = selected_entry();
      const bool has_entry = entry != nullptr;
      const bool active = has_entry && entry->is_active();
      const bool finished =
        has_entry && entry->status == DownloadManager::Status::FINISHED;

      m_open.set_sensitive(finished);
      m_cancel.set_sensitive(has_entry);
      m_cancel.set_label(active ? "Cancel" : "Remove");
    }

    void open_selected()
    {
      const auto* entry = selected_entry();

      if (!entry)
      {
        return;
      }
      if (entry->status != DownloadManager::Status::FINISHED)
      {
        m_parent.show_info("Download is not finished.");
        return;
      }
      if (!m_manager.open_file(entry->id))
      {
        m_parent.show_error("Cannot open downloaded file.");
      }
    }

    void cancel_or_remove_selected()
    {
      const auto* entry = selected_entry();

      if (!entry)
      {
        return;
      }
      if (entry->is_active())
      {
        m_manager.cancel(entry->id);
        return;
      }
      m_manager.remove(entry->id);
    }

    void clear_history()
    {
      m_manager.clear_history();
      m_parent.show_info("Download history cleared.");
    }

    bool on_key_pressed(guint keyval, guint, Gdk::ModifierType state)
    {
      const bool filter_focused = m_filter.has_focus();
      const bool ctrl =
        (state & Gdk::ModifierType::CONTROL_MASK) ==
        Gdk::ModifierType::CONTROL_MASK;

      switch (keyval)
      {
        case GDK_KEY_Escape:
          if (filter_focused)
          {
            m_filter.set_text({});
            m_list.grab_focus();
            return true;
          }
          close_dialog();
          return true;

        case GDK_KEY_slash:
          if (!filter_focused)
          {
            m_filter.grab_focus();
            return true;
          }
          return false;

        case GDK_KEY_j:
        case GDK_KEY_Down:
        case GDK_KEY_KP_Down:
          if (!filter_focused || keyval != GDK_KEY_j)
          {
            move_selection(1);
            return true;
          }
          return false;

        case GDK_KEY_k:
        case GDK_KEY_Up:
        case GDK_KEY_KP_Up:
          if (!filter_focused || keyval != GDK_KEY_k)
          {
            move_selection(-1);
            return true;
          }
          return false;

        case GDK_KEY_Return:
        case GDK_KEY_KP_Enter:
          if (filter_focused)
          {
            m_list.grab_focus();
            return true;
          }
          open_selected();
          return true;

        case GDK_KEY_x:
          if (!filter_focused)
          {
            cancel_or_remove_selected();
            return true;
          }
          return false;

        case GDK_KEY_C:
          if (!filter_focused && !ctrl)
          {
            clear_history();
            return true;
          }
          return false;

        default:
          return false;
      }
    }

    void close_dialog()
    {
      set_visible(false);
      Glib::signal_idle().connect_once([this]() {
        delete this;
      });
    }

  private:
    selain::ui::Window& m_parent;
    DownloadManager& m_manager;
    Gtk::Box m_box;
    Gtk::Box m_buttons;
    Gtk::Entry m_filter;
    Gtk::Label m_help;
    Gtk::ScrolledWindow m_scrolled;
    Gtk::ListBox m_list;
    Gtk::Button m_open;
    Gtk::Button m_cancel;
    Gtk::Button m_clear;
    Gtk::Button m_close;
    Glib::RefPtr<Gtk::EventControllerKey> m_key_controller;
    sigc::connection m_changed;
    std::vector<DownloadManager::Entry> m_visible;
  };

  namespace
  {
    void
    show_next_destination_prompt()
    {
      while (!g_destination_queue.empty())
      {
        const auto request = g_destination_queue.front();

        g_destination_queue.pop();
        if (!request.window || !request.manager)
        {
          continue;
        }
        if (!request.manager->find(request.id) ||
            !request.manager->find(request.id)->is_active())
        {
          continue;
        }

        auto* dialog = new DestinationDialog(
          *request.window,
          *request.manager,
          request.id
        );

        g_destination_prompt_open = true;
        dialog->present();
        dialog->focus_path();
        return;
      }
    }
  }

  void
  prompt_download_destination(
    Window& window,
    DownloadManager& manager,
    std::uint64_t id
  )
  {
    g_destination_queue.push(DestinationRequest{
      .window = &window,
      .manager = &manager,
      .id = id,
    });
    if (!g_destination_prompt_open)
    {
      show_next_destination_prompt();
    }
  }

  void
  show_download_list(Window& window, DownloadManager& manager)
  {
    if (g_download_list)
    {
      g_download_list->present();
      g_download_list->focus_list();
      return;
    }

    g_download_list = new DownloadListDialog(window, manager);
    g_download_list->present();
    g_download_list->focus_list();
  }
}
