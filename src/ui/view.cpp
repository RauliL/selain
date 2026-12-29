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
#include <format>

#include <selain/config.hpp>

#include <selain/core/theme.hpp>
#include <selain/format/mime.hpp>
#include <selain/ui/tab.hpp>
#include <selain/ui/window.hpp>
#include <selain/utils/string.hpp>
#include <selain/utils/url.hpp>

namespace selain::keyboard
{
  bool on_tab_key_pressed(
    guint keyval,
    Gdk::ModifierType state,
    ui::Tab* tab
  );
}

namespace selain::ui
{
  namespace
  {
    struct CustomDocumentJob
    {
      WebKitWebView* web_view = nullptr;
      Glib::ustring uri;
      unsigned load_id = 0;
      const format::mime::Renderer* renderer = nullptr;
    };
  }

  static void on_load_changed(
    WebKitWebView*,
    WebKitLoadEvent,
    View*
  );
  static gboolean on_load_failed(
    WebKitWebView*,
    WebKitLoadEvent,
    gchar*,
    GError*,
    View*
  );
  static gboolean on_decide_policy(
    WebKitWebView*,
    WebKitPolicyDecision*,
    WebKitPolicyDecisionType,
    View*
  );
  static void on_mouse_target_changed(
    WebKitWebView*,
    WebKitHitTestResult*,
    guint,
    View*
  );
  gboolean on_context_menu(
    WebKitWebView*,
    WebKitContextMenu*,
    WebKitHitTestResult*,
    View*
  );
  static void on_submit_form(
    WebKitWebView*,
    WebKitFormSubmissionRequest*,
    View*
  );
  static void on_notify_title(
    WebKitWebView*,
    GParamSpec*,
    View*
  );
  static void on_notify_favicon(
    WebKitWebView*,
    GParamSpec*,
    View*
  );
  static gboolean on_web_process_terminated(
    WebKitWebView*,
    WebKitWebProcessTerminationReason,
    View*
  );

  static constexpr const char* view_quark = "selain-view";

  View::View(
    const Glib::RefPtr<webkit::Context>& context,
    const Glib::RefPtr<webkit::Settings>& settings
  )
    : Gtk::Box(Gtk::Orientation::VERTICAL)
    , m_key_controller(Gtk::EventControllerKey::create())
    , m_click_gesture(Gtk::GestureClick::create())
    , m_web_view(context->create_web_view())
  {
    g_object_set_data(G_OBJECT(m_web_view), view_quark, this);
    g_signal_connect(
      G_OBJECT(m_web_view),
      "load-changed",
      G_CALLBACK(on_load_changed),
      static_cast<gpointer>(this)
    );
    g_signal_connect(
      G_OBJECT(m_web_view),
      "load-failed",
      G_CALLBACK(on_load_failed),
      static_cast<gpointer>(this)
    );
    // TODO: Override "load-failed-with-tls-errors".
    g_signal_connect(
      G_OBJECT(m_web_view),
      "decide-policy",
      G_CALLBACK(on_decide_policy),
      static_cast<gpointer>(this)
    );
    g_signal_connect(
      G_OBJECT(m_web_view),
      "mouse-target-changed",
      G_CALLBACK(on_mouse_target_changed),
      static_cast<gpointer>(this)
    );
    g_signal_connect(
      G_OBJECT(m_web_view),
      "context-menu",
      G_CALLBACK(on_context_menu),
      static_cast<gpointer>(this)
    );
    g_signal_connect(
      G_OBJECT(m_web_view),
      "submit-form",
      G_CALLBACK(on_submit_form),
      static_cast<gpointer>(this)
    );
    m_key_controller->signal_key_pressed().connect(
      sigc::mem_fun(*this, &View::on_key_pressed),
      false
    );
    // Capture phase is required so shortcuts still work when focus moves to
    // WebKit's internal GtkTextView (e.g. PDF.js). Bubble-phase handlers on
    // the web view never see those key events.
    m_key_controller->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    gtk_widget_add_controller(
      GTK_WIDGET(m_web_view),
      GTK_EVENT_CONTROLLER(m_key_controller->gobj())
    );
    // Capture phase so clicks on focused form controls are still seen before
    // WebKit consumes them. Do not claim the gesture so the page still gets
    // the click (focus, caret placement, etc.).
    m_click_gesture->set_button(GDK_BUTTON_PRIMARY);
    m_click_gesture->set_propagation_phase(Gtk::PropagationPhase::CAPTURE);
    m_click_gesture->signal_pressed().connect(
      sigc::mem_fun(*this, &View::on_click_pressed)
    );
    gtk_widget_add_controller(
      GTK_WIDGET(m_web_view),
      GTK_EVENT_CONTROLLER(m_click_gesture->gobj())
    );
    g_signal_connect(
      G_OBJECT(m_web_view),
      "notify::title",
      G_CALLBACK(on_notify_title),
      static_cast<gpointer>(this)
    );
    g_signal_connect(
      G_OBJECT(m_web_view),
      "notify::favicon",
      G_CALLBACK(on_notify_favicon),
      static_cast<gpointer>(this)
    );
    g_signal_connect(
      G_OBJECT(m_web_view),
      "web-process-terminated",
      G_CALLBACK(on_web_process_terminated),
      static_cast<gpointer>(this)
    );

    // append() sinks the floating ref from create_web_view(); the box owns it.
    gtk_widget_set_hexpand(GTK_WIDGET(m_web_view), TRUE);
    gtk_widget_set_vexpand(GTK_WIDGET(m_web_view), TRUE);
    gtk_box_append(GTK_BOX(gobj()), GTK_WIDGET(m_web_view));

    set_hexpand(true);
    set_vexpand(true);
    add_css_class("selain-view");

    settings->install(m_web_view);
  }

  View::~View()
  {
    prepare_close();
  }

  void
  View::prepare_close()
  {
    if (!m_web_view)
    {
      return;
    }

    if (const auto window = get_main_window())
    {
      window->cancel_prompt_for(this);
    }
    g_object_set_data(G_OBJECT(m_web_view), view_quark, nullptr);
    g_signal_handlers_disconnect_by_data(m_web_view, this);
    if (gtk_widget_get_parent(GTK_WIDGET(m_web_view)) == GTK_WIDGET(gobj()))
    {
      // Drops the box's ref; web view is destroyed with that last ref.
      gtk_box_remove(GTK_BOX(gobj()), GTK_WIDGET(m_web_view));
    }
    m_web_view = nullptr;
  }

  void
  View::note_load_started()
  {
    ++m_load_id;
  }

  unsigned
  View::get_load_id() const
  {
    return m_load_id;
  }

  static inline bool
  custom_load_is_current(
    View* view,
    const Glib::ustring& uri,
    unsigned load_id
  )
  {
    return view
      && view->get_load_id() == load_id
      && view->get_uri() == uri;
  }

  static void
  on_custom_resource_data(
    GObject* resource_object,
    GAsyncResult* result,
    gpointer user_data
  )
  {
    const auto job = std::unique_ptr<CustomDocumentJob>(
      static_cast<CustomDocumentJob*>(user_data)
    );
    GError* error = nullptr;
    gsize length = 0;
    auto* data = webkit_web_resource_get_data_finish(
      WEBKIT_WEB_RESOURCE(resource_object),
      result,
      &length,
      &error
    );
    auto* view = View::from_web_view(job->web_view);

    if (error)
    {
      g_error_free(error);
    } else if (
      data &&
      job->renderer &&
      custom_load_is_current(view, job->uri, job->load_id)
    )
    {
      const auto html = job->renderer->render(
        std::string_view(reinterpret_cast<const char*>(data), length),
        job->uri.raw()
      );

      if (html)
      {
        const auto uri = job->uri;
        const auto load_id = job->load_id;
        auto* web_view = job->web_view;
        const auto rendered = *html;

        // Apply after this callback returns so WebKit is not asked to
        // start a new load while it is still finishing the resource.
        g_object_ref(web_view);
        Glib::signal_idle().connect_once(
          [web_view, uri, load_id, rendered]() {
            if (auto* current = View::from_web_view(web_view))
            {
              current->apply_rendered_document(uri, load_id, rendered);
            }
            g_object_unref(web_view);
          }
        );
      }
    }
    if (data)
    {
      g_free(data);
    }
    g_object_unref(job->web_view);
  }

  void
  View::apply_rendered_document(
    const Glib::ustring& uri,
    unsigned load_id,
    const std::string& html
  )
  {
    if (!m_web_view || !custom_load_is_current(this, uri, load_id))
    {
      return;
    }

    webkit_web_view_load_html(m_web_view, html.c_str(), uri.c_str());
  }

  void
  View::render_custom_document_if_needed()
  {
    if (!m_web_view)
    {
      return;
    }

    auto* resource = webkit_web_view_get_main_resource(m_web_view);

    if (!resource)
    {
      return;
    }

    auto* response = webkit_web_resource_get_response(resource);

    if (!response)
    {
      return;
    }

    const auto* mime_type = webkit_uri_response_get_mime_type(response);
    const auto* renderer = mime_type
      ? format::mime::find(mime_type)
      : nullptr;

    if (!renderer)
    {
      return;
    }

    const auto content_length = webkit_uri_response_get_content_length(response);

    if (content_length > renderer->max_body_bytes)
    {
      return;
    }

    const auto uri = get_uri();

    if (!uri)
    {
      return;
    }

    auto job = std::make_unique<CustomDocumentJob>();

    job->web_view = m_web_view;
    job->uri = *uri;
    job->load_id = m_load_id;
    job->renderer = renderer;
    g_object_ref(m_web_view);
    webkit_web_resource_get_data(
      resource,
      nullptr,
      on_custom_resource_data,
      job.release()
    );
  }

  View*
  View::from_web_view(::WebKitWebView* web_view)
  {
    if (!web_view)
    {
      return nullptr;
    }

    return static_cast<View*>(
      g_object_get_data(G_OBJECT(web_view), view_quark)
    );
  }

  void
  View::request_prompt(
    const Glib::ustring& prompt,
    bool sensitive,
    prompt_callback_type on_submit
  )
  {
    if (const auto window = get_main_window())
    {
      window->prompt(this, prompt, sensitive, std::move(on_submit));
    }
  }

  bool
  View::consume_gemini_redirect_hop()
  {
    constexpr int max_gemini_redirects = 5;

    if (m_gemini_redirect_hops >= max_gemini_redirects)
    {
      return false;
    }

    ++m_gemini_redirect_hops;

    return true;
  }

  void
  View::reset_gemini_redirect_hops()
  {
    m_gemini_redirect_hops = 0;
  }

  Tab*
  View::get_tab()
  {
    for (
      Gtk::Widget* widget = get_parent();
      widget;
      widget = widget->get_parent()
    )
    {
      if (auto* tab = dynamic_cast<Tab*>(widget))
      {
        return tab;
      }
    }

    return nullptr;
  }

  const Tab*
  View::get_tab() const
  {
    for (
      const Gtk::Widget* widget = get_parent();
      widget;
      widget = widget->get_parent()
    )
    {
      if (const auto* tab = dynamic_cast<const Tab*>(widget))
      {
        return tab;
      }
    }

    return nullptr;
  }

  Window*
  View::get_main_window()
  {
    if (const auto tab = get_tab())
    {
      return tab->get_main_window();
    }

    return nullptr;
  }

  const Window*
  View::get_main_window() const
  {
    if (const auto tab = get_tab())
    {
      return tab->get_main_window();
    }

    return nullptr;
  }

  std::optional<Glib::ustring>
  View::get_uri() const
  {
    if (m_web_view)
    {
      const auto uri = webkit_web_view_get_uri(m_web_view);

      if (uri && *uri)
      {
        return uri;
      }
    }

    return std::nullopt;
  }

  std::optional<Glib::ustring>
  View::get_host() const
  {
    if (const auto uri = get_uri())
    {
      return utils::url::get_host(*uri);
    }

    return std::nullopt;
  }

  std::optional<Glib::ustring>
  View::get_title() const
  {
    if (m_web_view)
    {
      const auto title = webkit_web_view_get_title(m_web_view);

      if (title && *title)
      {
        return title;
      }
    }

    return std::nullopt;
  }

  void
  View::record_history_visit()
  {
    const auto window = get_main_window();
    const auto history =
      window
        ? window->get_application().get_history_manager()
        : nullptr;
    const auto uri = get_uri();

    if (!history || !uri)
    {
      return;
    }
    if (*uri == m_last_history_uri)
    {
      return;
    }

    Glib::ustring title;

    if (const auto page_title = get_title())
    {
      title = *page_title;
    }

    history->record(*uri, title);
    m_last_history_uri = *uri;
  }

  void
  View::collect_history_uris(std::vector<Glib::ustring>& uris) const
  {
    const auto append_item = [&uris](::WebKitBackForwardListItem* item) {
      if (!item)
      {
        return;
      }
      if (const auto* uri = webkit_back_forward_list_item_get_uri(item))
      {
        if (*uri)
        {
          uris.emplace_back(uri);
        }
      }
    };

    auto* list = webkit_web_view_get_back_forward_list(m_web_view);

    if (!list)
    {
      return;
    }

    append_item(webkit_back_forward_list_get_current_item(list));

    if (auto* back = webkit_back_forward_list_get_back_list(list))
    {
      for (auto* node = back; node; node = node->next)
      {
        append_item(WEBKIT_BACK_FORWARD_LIST_ITEM(node->data));
      }
      g_list_free(back);
    }
    if (auto* forward = webkit_back_forward_list_get_forward_list(list))
    {
      for (auto* node = forward; node; node = node->next)
      {
        append_item(WEBKIT_BACK_FORWARD_LIST_ITEM(node->data));
      }
      g_list_free(forward);
    }
  }

  void
  View::load_uri(const Glib::ustring& uri)
  {
    std::optional<Glib::ustring> search_engine;
    std::optional<Glib::ustring> resolved;

    if (!m_web_view || utils::string::is_blank(uri))
    {
      return;
    }
    if (const auto window = get_main_window())
    {
      search_engine = window->get_application().get_setting("search-engine");
    }
    resolved = utils::url::resolve_navigation_uri(uri, search_engine);
    if (resolved && !resolved->empty())
    {
      webkit_web_view_load_uri(m_web_view, resolved->c_str());
    }
  }

  void
  View::reload(bool bypass_cache)
  {
    if (!m_web_view)
    {
      return;
    }
    if (bypass_cache)
    {
      webkit_web_view_reload_bypass_cache(m_web_view);
    } else {
      webkit_web_view_reload(m_web_view);
    }
  }

  void
  View::stop_loading()
  {
    if (m_web_view)
    {
      webkit_web_view_stop_loading(m_web_view);
    }
  }

  static void
  execute_script_callback(
    GObject* web_view_object,
    GAsyncResult* result,
    gpointer user_data
  )
  {
    const auto callback = std::unique_ptr<View::script_callback_type>(
      static_cast<View::script_callback_type*>(user_data)
    );
    GError* error = nullptr;
    const auto value = webkit_web_view_evaluate_javascript_finish(
      WEBKIT_WEB_VIEW(web_view_object),
      result,
      &error
    );

    if (callback && *callback)
    {
      (*callback)(value, error);
    }
    if (value)
    {
      g_object_unref(value);
    }
    if (error)
    {
      g_error_free(error);
    }
  }

  void
  View::execute_script(
    const Glib::ustring& script,
    const script_callback_type& callback,
    const Glib::RefPtr<Gio::Cancellable>& cancellable,
    const char* world_name
  ) const
  {
    if (!m_web_view)
    {
      return;
    }

    auto* callback_pointer = callback
      ? new script_callback_type(std::move(callback))
      : nullptr;

    webkit_web_view_evaluate_javascript(
      m_web_view,
      script.c_str(),
      static_cast<gssize>(script.bytes()),
      world_name,
      nullptr,
      cancellable ? cancellable->gobj() : nullptr,
      callback_pointer ? execute_script_callback : nullptr,
      static_cast<gpointer>(callback_pointer)
    );
  }

  WebKitUserContentManager*
  View::get_user_content_manager() const
  {
    return m_web_view
      ? webkit_web_view_get_user_content_manager(m_web_view)
      : nullptr;
  }

  WebKitFindController*
  View::get_find_controller() const
  {
    return m_web_view
      ? webkit_web_view_get_find_controller(m_web_view)
      : nullptr;
  }

  void
  View::go_back()
  {
    if (m_web_view)
    {
      webkit_web_view_go_back(m_web_view);
    }
  }

  void
  View::go_forward()
  {
    if (m_web_view)
    {
      webkit_web_view_go_forward(m_web_view);
    }
  }

  double
  View::get_zoom_level() const
  {
    return m_web_view ? webkit_web_view_get_zoom_level(m_web_view) : 1.0;
  }

  void
  View::set_zoom_level(double level)
  {
    if (m_web_view)
    {
      webkit_web_view_set_zoom_level(m_web_view, level);
    }
  }

  void
  View::get_selected_text(const get_selected_text_callback_type& callback) const
  {
    execute_script(
      "window.getSelection().toString()",
      [callback](JSCValue* value, GError* error)
      {
        char* text = nullptr;

        if (error || !value || !(text = jsc_value_to_string(value)) || !*text)
        {
          callback(std::nullopt);
        } else {
          callback(text);
        }
        if (text)
        {
          g_free(text);
        }
      }
    );
  }

  void
  View::toggle_inspector()
  {
    if (!m_web_view)
    {
      return;
    }
    if (auto* inspector = webkit_web_view_get_inspector(m_web_view))
    {
      if (webkit_web_inspector_is_attached(inspector))
      {
        webkit_web_inspector_close(inspector);
      } else {
        webkit_web_inspector_show(inspector);
      }
    }
  }

  void
  View::search(const Glib::ustring& text, bool forwards)
  {
    auto controller = get_find_controller();
    guint32 options = WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE;

    if (!controller || text.empty())
    {
      return;
    }
    if (!forwards)
    {
      options |= WEBKIT_FIND_OPTIONS_BACKWARDS;
    }
    webkit_find_controller_search(
      controller,
      text.c_str(),
      options,
      150
    );
  }

  void
  View::search_next()
  {
    if (const auto controller = get_find_controller())
    {
      webkit_find_controller_search_next(controller);
    }
  }

  void
  View::search_prev()
  {
    if (const auto controller = get_find_controller())
    {
      webkit_find_controller_search_previous(controller);
    }
  }

  void
  View::grab_focus()
  {
    const auto window = get_main_window();

    if (window
        && (window->get_mode() == Mode::COMMAND
            || window->get_mode() == Mode::PROMPT))
    {
      window->get_command_entry().grab_focus();
    }
    else if (m_web_view)
    {
      gtk_widget_grab_focus(GTK_WIDGET(m_web_view));
    }
  }

  const Glib::ustring&
  View::get_status() const
  {
    return m_status.empty() ? m_permanent_status : m_status;
  }

  void
  View::set_status(const Glib::ustring& status, bool permanent)
  {
    if (permanent)
    {
      m_permanent_status = status;
      if (m_status.empty())
      {
        if (const auto tab = get_tab())
        {
          tab->on_view_status_changed(*this, status);
        }
      }
    }
    else if (status.empty())
    {
      m_status.clear();
      if (const auto tab = get_tab())
      {
        tab->on_view_status_changed(*this, m_permanent_status);
      }
    } else {
      m_status = status;
      if (const auto tab = get_tab())
      {
        tab->on_view_status_changed(*this, status);
      }
    }
  }

  Glib::RefPtr<Gdk::Paintable>
  View::get_favicon() const
  {
    const auto texture = webkit_web_view_get_favicon(m_web_view);

    if (!texture)
    {
      return Glib::RefPtr<Gdk::Paintable>();
    }

    return Glib::wrap(texture, true);
  }

  bool
  View::on_key_pressed(guint keyval, guint, Gdk::ModifierType state)
  {
    if (const auto tab = get_tab())
    {
      tab->set_active_view(*this);

      return keyboard::on_tab_key_pressed(keyval, state, tab);
    }

    return false;
  }

  void
  View::on_click_pressed(int, double, double)
  {
    if (!m_mouse_over_editable)
    {
      return;
    }

    if (const auto tab = get_tab())
    {
      tab->set_active_view(*this);
    }

    if (const auto window = get_main_window())
    {
      if (window->get_mode() != Mode::INSERT)
      {
        window->set_mode(Mode::INSERT);
      }
    }
  }

  void
  View::handle_mouse_target_changed(WebKitHitTestResult* hit_test_result)
  {
    const auto uri = webkit_hit_test_result_get_link_uri(hit_test_result);

    m_mouse_over_editable = webkit_hit_test_result_context_is_editable(
      hit_test_result
    );
    set_status(!uri || !*uri ? Glib::ustring() : uri);
  }

  static void
  on_load_changed(
    WebKitWebView* web_view,
    WebKitLoadEvent load_event,
    View* view
  )
  {
    const auto tab = view->get_tab();
    const auto window = view->get_main_window();
    bool is_active_view = tab && tab->get_active_view() == view;

    // Change away from insert mode to normal mode on page load, as long as the
    // view is currently active view.
    if (window && is_active_view && window->get_mode() == Mode::INSERT)
    {
      window->set_mode(Mode::NORMAL);
    }

    switch (load_event)
    {
      case WEBKIT_LOAD_STARTED:
        view->note_load_started();
        if (const auto uri = webkit_web_view_get_uri(web_view))
        {
          if (is_active_view)
          {
            tab->get_tab_label().set_text(uri);
          }
          view->set_status(uri, true);
          view->set_status(std::format("Loading {}…", uri));
        }
        break;

      case WEBKIT_LOAD_REDIRECTED:
        if (const auto uri = webkit_web_view_get_uri(web_view))
        {
          if (is_active_view)
          {
            tab->get_tab_label().set_text(uri);
          }
          view->set_status(std::format("Redirecting to {}…", uri));
        }
        break;

      case WEBKIT_LOAD_COMMITTED:
        if (const auto uri = webkit_web_view_get_uri(web_view))
        {
          view->set_status(uri, true);
        }
        view->record_history_visit();
        if (const auto window = view->get_main_window())
        {
          window->request_session_save();
        }
        break;

      case WEBKIT_LOAD_FINISHED:
        view->set_status(Glib::ustring());
        view->render_custom_document_if_needed();
        break;
    }
  }

  static gboolean
  on_load_failed(
    WebKitWebView* web_view,
    WebKitLoadEvent load_event,
    gchar* failing_uri,
    GError* error,
    View* view
  )
  {
    // Downloads interrupt the frame load; keep the current page instead of
    // replacing it with an error document.
    if (
      error &&
      error->domain == WEBKIT_POLICY_ERROR &&
      error->code ==
        WEBKIT_POLICY_ERROR_FRAME_LOAD_INTERRUPTED_BY_POLICY_CHANGE
    )
    {
      const auto* current_uri = webkit_web_view_get_uri(web_view);

      if (
        failing_uri &&
        current_uri &&
        g_strcmp0(current_uri, failing_uri) == 0 &&
        webkit_web_view_can_go_back(web_view)
      )
      {
        webkit_web_view_go_back(web_view);
      }
      else if (view)
      {
        const auto tab = view->get_tab();
        const auto window = view->get_main_window();
        const bool is_active_view =
          tab && tab->get_active_view() == view;
        const auto title = view->get_title();
        const auto uri = view->get_uri();

        if (tab && is_active_view)
        {
          tab->get_tab_label().set_text(
            title && !title->empty() ? *title : uri.value_or("Untitled")
          );
        }
        if (window && window->get_active_view() == view)
        {
          window->get_status_bar().set_status(uri.value_or(""));
        }
        view->set_status(Glib::ustring());
      }

      return TRUE;
    }

    // A cancelled load usually means another navigation already started, such
    // as YouTube reloading with ?themeRefresh=1. Replacing the view with an
    // error document would cancel that follow-up load.
    if (
      error &&
      error->domain == WEBKIT_NETWORK_ERROR &&
      error->code == WEBKIT_NETWORK_ERROR_CANCELLED
    )
    {
      return TRUE;
    }

    const auto html = theme::render_document(
      "Error",
      std::format(
        "<h1>Error</h1><p>{}</p>",
        selain::utils::string::html_escape(error->message)
      )
    );

    webkit_web_view_load_alternate_html(
      web_view,
      html.c_str(),
      failing_uri,
      nullptr
    );

    return TRUE;
  }

  static gboolean
  open_uri_from_action(
    Window* window,
    WebKitPolicyDecision* decision,
    WebKitNavigationAction* action
  )
  {
    const auto uri = webkit_uri_request_get_uri(
      webkit_navigation_action_get_request(action)
    );
    // Copy before ignore(): the request (and this pointer) may be released
    // once the policy decision is completed.
    const Glib::ustring open_uri = (uri && *uri) ? uri : Glib::ustring();

    // Resolve the policy before creating another view; loading from inside
    // this callback can deadlock the web process.
    webkit_policy_decision_ignore(decision);

    if (window && !open_uri.empty())
    {
      Glib::signal_idle().connect_once([window, open_uri]() {
        window->open_tab(open_uri, false);
      });
    }

    return TRUE;
  }

  static gboolean
  on_decide_policy(
    WebKitWebView*,
    WebKitPolicyDecision* decision,
    WebKitPolicyDecisionType decision_type,
    View* view
  )
  {
    const auto window = view->get_main_window();

    if (!window)
    {
      return FALSE;
    }

    if (
      decision_type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION &&
      decision_type != WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION
    )
    {
      // RESPONSE etc.: let WebKit's default MIME / download handling run.
      return FALSE;
    }

    auto navigation_decision = WEBKIT_NAVIGATION_POLICY_DECISION(decision);
    auto action = webkit_navigation_policy_decision_get_navigation_action(
      navigation_decision
    );
    const auto action_type = webkit_navigation_action_get_navigation_type(
      action
    );

    // Middle-click: open in a background tab.
    if (
      decision_type == WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION &&
      webkit_navigation_action_get_mouse_button(action) == 2 &&
      action_type == WEBKIT_NAVIGATION_TYPE_LINK_CLICKED
    )
    {
      return open_uri_from_action(window, decision, action);
    }

    // target=_blank / window.open() with a concrete URL: open as a tab.
    // Do not intercept empty/about:blank popups — those need a related-view
    // via the "create" signal, and ignoring them can break sites like Google.
    if (decision_type == WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION)
    {
      const auto uri = webkit_uri_request_get_uri(
        webkit_navigation_action_get_request(action)
      );

      if (uri && *uri && std::strncmp(uri, "about:", 6) != 0)
      {
        return open_uri_from_action(window, decision, action);
      }
    }

    return FALSE;
  }

  static void
  on_mouse_target_changed(
    WebKitWebView*,
    WebKitHitTestResult* hit_test_result,
    guint,
    View* view
  )
  {
    view->handle_mouse_target_changed(hit_test_result);
  }

  static void
  on_submit_form(WebKitWebView*, WebKitFormSubmissionRequest*, View* view)
  {
    const auto window = view->get_main_window();

    // Switch back to normal mode if form is being submitted in currently
    // active view and the current mode is insert mode. Just a nice usability
    // improvement and nothing else.
    if (
      window &&
      window->get_active_view() == view &&
      window->get_mode() == Mode::INSERT
    )
    {
      window->set_mode(Mode::NORMAL);
    }
  }

  static void
  on_notify_title(WebKitWebView*, GParamSpec*, View* view)
  {
    const auto tab = view->get_tab();
    const auto window = view->get_main_window();

    if (window)
    {
      const auto history = window->get_application().get_history_manager();
      const auto uri = view->get_uri();
      const auto title = view->get_title();

      if (history && uri && title && !title->empty())
      {
        history->update_title(*uri, *title);
      }
    }
    if (tab)
    {
      tab->on_view_title_changed(*view);
    }
  }

  static void
  on_notify_favicon(WebKitWebView*, GParamSpec*, View* view)
  {
    if (const auto tab = view->get_tab())
    {
      tab->on_view_favicon_changed(*view);
    }
  }

  static gboolean
  on_web_process_terminated(
    WebKitWebView*,
    WebKitWebProcessTerminationReason,
    View* view
  )
  {
    view->set_status("Web process crashed", true);
    if (const auto window = view->get_main_window())
    {
      window->show_error("Web process crashed.");
    }

    return FALSE;
  }
}
