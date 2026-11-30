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
#include <filesystem>

#include <selain/application.hpp>

/**
 * WebKitGTK on NVIDIA proprietary drivers SIGSEGVs in
 * AcceleratedBackingStore when entering accelerated compositing (reproduced
 * reliably on google.fi). Disable DMA-BUF and compositing before any
 * WebKitWebView is constructed, unless the user already overrode them.
 */
static void
maybe_workaround_nvidia_webkit()
{
  if (
    Glib::getenv("GLX_VENDOR_LIBRARY_NAME").find("nvidia") != Glib::ustring::npos ||
    Glib::getenv("__GLX_VENDOR_LIBRARY_NAME").find("nvidia") != Glib::ustring::npos ||
    std::filesystem::exists("/proc/driver/nvidia/version") ||
    std::filesystem::exists("/dev/nvidia0")
  )
  {
    // We do not want to override any values that the user has already exported.
    Glib::setenv("WEBKIT_DISABLE_DMABUF_RENDERER", "1", false);
    Glib::setenv("WEBKIT_DISABLE_COMPOSITING_MODE", "1", false);
  }
}

int
main(int argc, char** argv)
{
  Glib::RefPtr<Gtk::Application> app;

  maybe_workaround_nvidia_webkit();
  app = selain::Application::create();

  return app->run(argc, argv);
}
