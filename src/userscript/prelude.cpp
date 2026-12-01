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
#include <inja/json.hpp>

#include <selain/userscript/prelude.hpp>

namespace selain::userscript
{
  namespace
  {
    constexpr const char* call_helper = R"JS(
const __selainCallbacks = new Map();
globalThis.__selainGmInvoke = function (name) {
  const fn = __selainCallbacks.get(String(name));
  if (typeof fn === "function") {
    fn();
  }
};
function __selainCall(method, args) {
  const handlers = globalThis.webkit && globalThis.webkit.messageHandlers;
  const handler = handlers && handlers[__selainHandler];
  if (!handler || typeof handler.postMessage !== "function") {
    return Promise.reject(new Error("Selain GM bridge is unavailable"));
  }
  return handler.postMessage({ method: method, args: args }).then(function (reply) {
    if (!reply || reply.ok === false) {
      throw new Error((reply && reply.error) || "GM call failed");
    }
    return reply;
  });
}
)JS";

    constexpr const char* xhr_api = R"JS(
GM.xmlHttpRequest = function (details) {
  if (!details || typeof details !== "object") {
    return Promise.reject(new Error("GM.xmlHttpRequest requires a details object"));
  }
  let absolute = details.url == null ? "" : String(details.url);
  let pageUrl = "";
  try {
    pageUrl = String(location.href || "");
    absolute = new URL(absolute, location.href).href;
  } catch (error) {
  }
  let data = details.data;
  if (data != null && typeof data !== "string") {
    try {
      data = JSON.stringify(data);
    } catch (error) {
      return Promise.reject(error);
    }
  }
  const headers = {};
  if (details.headers && typeof details.headers === "object") {
    Object.keys(details.headers).forEach(function (key) {
      const value = details.headers[key];
      if (value != null) {
        headers[key] = String(value);
      }
    });
  }
  return __selainCall("xmlHttpRequest", [{
    method: details.method || "GET",
    url: absolute,
    headers: headers,
    data: data == null ? null : String(data),
    responseType: details.responseType || "text",
    timeout: Number(details.timeout) || 0,
    anonymous: details.anonymous === true,
    pageUrl: pageUrl
  }]).then(function (reply) {
    const result = reply.result || {};
    const response = {
      readyState: 4,
      status: result.status || 0,
      statusText: result.statusText || "",
      responseHeaders: result.responseHeaders || "",
      responseText: result.responseText || "",
      finalUrl: result.finalUrl || absolute,
      response: result.responseText || ""
    };
    if ((details.responseType || "text") === "json") {
      response.response = response.responseText ? JSON.parse(response.responseText) : null;
    } else if (details.responseType === "arraybuffer") {
      const binary = atob(result.responseBase64 || "");
      const bytes = new Uint8Array(binary.length);
      for (let index = 0; index < binary.length; index += 1) {
        bytes[index] = binary.charCodeAt(index);
      }
      response.response = bytes.buffer;
      response.responseText = "";
    }
    if (result.timedOut) {
      if (typeof details.ontimeout === "function") {
        details.ontimeout(response);
      }
      throw new Error("GM.xmlHttpRequest timed out");
    }
    if (result.networkError) {
      if (typeof details.onerror === "function") {
        details.onerror(response);
      }
      throw new Error(result.networkError);
    }
    if (typeof details.onload === "function") {
      details.onload(response);
    }
    return response;
  });
};
)JS";

    std::string
    js_json(const inja::json& value)
    {
      auto dumped = value.dump();
      std::string encoded;

      encoded.reserve(dumped.size());
      for (std::size_t index = 0; index < dumped.size();)
      {
        const auto lead = static_cast<unsigned char>(dumped[index]);

        if (
          index + 2 < dumped.size() &&
          lead == 0xE2 &&
          static_cast<unsigned char>(dumped[index + 1]) == 0x80 &&
          (
            static_cast<unsigned char>(dumped[index + 2]) == 0xA8 ||
            static_cast<unsigned char>(dumped[index + 2]) == 0xA9
          )
        )
        {
          encoded += static_cast<unsigned char>(dumped[index + 2]) == 0xA8
            ? "\\u2028"
            : "\\u2029";
          index += 3;
          continue;
        }
        encoded.push_back(dumped[index]);
        ++index;
      }

      return encoded;
    }

    void
    append_alias(
      std::string& source,
      std::string_view canonical,
      std::string_view alias
    )
    {
      source += "const ";
      source += alias;
      source += " = ";
      source += canonical;
      source += ";\nglobalThis.";
      source += alias;
      source += " = ";
      source += canonical;
      source += ";\n";
    }

    void
    append_requires(
      std::string& source,
      const std::vector<std::string>& requires_source
    )
    {
      for (const auto& require : requires_source)
      {
        source.append(require);
        if (require.empty() || require.back() != '\n')
        {
          source.push_back('\n');
        }
      }
    }

    inja::json
    info_object(
      const ParsedScript& script,
      std::string_view script_id,
      std::string_view browser_version
    )
    {
      inja::json resources = inja::json::object();

      for (const auto& resource : script.resources)
      {
        resources[resource.name] = resource.url;
      }

      inja::json meta = {
        { "name", script.name },
        { "namespace", script.script_namespace },
        { "description", script.description },
        { "version", script.version },
        { "author", script.author },
        { "homepage", script.homepage },
        { "supportURL", script.support_url },
        { "matches", script.allow_list },
        { "excludes", script.block_list },
        { "grants", script.grant_names },
        { "requires", script.require_urls },
        { "resources", std::move(resources) },
        { "connect", script.connect },
      };
      inja::json info = {
        { "scriptHandler", "Selain" },
        { "version", std::string(browser_version) },
        { "scriptMetaStr", script.script_meta_str },
        { "uuid", std::string(script_id) },
        { "script", std::move(meta) },
      };

      return info;
    }
  }

  std::string
  script_world_name(std::string_view script_id)
  {
    return std::string("selain-gm-") + std::string(script_id);
  }

  std::string
  script_handler_name(std::string_view script_id)
  {
    return std::string("selainGM_") + std::string(script_id);
  }

  std::string
  build_injection_source(
    const ParsedScript& script,
    std::string_view script_id,
    std::string_view browser_version,
    const std::vector<std::string>& requires_source,
    const std::vector<std::pair<std::string, std::string>>& resource_urls
  )
  {
    if (!script.is_sandboxed())
    {
      std::string source;

      append_requires(source, requires_source);
      source.append(script.source);

      return source;
    }

    std::string source;

    source += "(async function () {\n\"use strict\";\n";
    source += "const __selainHandler = ";
    source += js_json(std::string(script_handler_name(script_id)));
    source += ";\n";
    source += call_helper;
    source += "const GM = {};\nGM.info = ";
    source += js_json(info_object(script, script_id, browser_version));
    source += ";\nconst GM_info = GM.info;\nglobalThis.GM = GM;\n";
    source += "globalThis.GM_info = GM_info;\n";
    source += "const unsafeWindow = globalThis;\n";
    source += "globalThis.unsafeWindow = unsafeWindow;\n";

    if (script.has_grant(Grant::GetValue))
    {
      source += "GM.getValue = function (key, defaultValue) {\n";
      source += "  return __selainCall(\"getValue\", [String(key)]).then(function (reply) {\n";
      source += "    return reply.found ? reply.result : defaultValue;\n";
      source += "  });\n};\n";
      append_alias(source, "GM.getValue", "GM_getValue");
    }
    if (script.has_grant(Grant::SetValue))
    {
      source += "GM.setValue = function (key, value) {\n";
      source += "  return __selainCall(\"setValue\", [String(key), value]).then(function () {});\n";
      source += "};\n";
      append_alias(source, "GM.setValue", "GM_setValue");
    }
    if (script.has_grant(Grant::DeleteValue))
    {
      source += "GM.deleteValue = function (key) {\n";
      source += "  return __selainCall(\"deleteValue\", [String(key)]).then(function () {});\n";
      source += "};\n";
      append_alias(source, "GM.deleteValue", "GM_deleteValue");
    }
    if (script.has_grant(Grant::ListValues))
    {
      source += "GM.listValues = function () {\n";
      source += "  return __selainCall(\"listValues\", []).then(function (reply) {\n";
      source += "    return reply.result || [];\n";
      source += "  });\n};\n";
      append_alias(source, "GM.listValues", "GM_listValues");
    }
    if (script.has_grant(Grant::GetResourceUrl))
    {
      inja::json urls = inja::json::object();

      for (const auto& [name, url] : resource_urls)
      {
        urls[name] = url;
      }
      source += "const __selainResources = ";
      source += js_json(urls);
      source += ";\n";
      source += "GM.getResourceUrl = function (name) {\n";
      source += "  const key = String(name);\n";
      source += "  if (!Object.prototype.hasOwnProperty.call(__selainResources, key)) {\n";
      source += "    return Promise.reject(new Error(\"Unknown resource: \" + key));\n";
      source += "  }\n";
      source += "  return Promise.resolve(__selainResources[key]);\n};\n";
      append_alias(source, "GM.getResourceUrl", "GM_getResourceURL");
      append_alias(source, "GM.getResourceUrl", "GM_getResourceUrl");
    }
    if (script.has_grant(Grant::XmlHttpRequest))
    {
      source += xhr_api;
      append_alias(source, "GM.xmlHttpRequest", "GM_xmlhttpRequest");
    }
    if (script.has_grant(Grant::Notification))
    {
      source += "GM.notification = function (text, title) {\n";
      source += "  let body = text;\n  let heading = title;\n";
      source += "  if (text && typeof text === \"object\") {\n";
      source += "    body = text.text;\n    heading = text.title;\n  }\n";
      source += "  return __selainCall(\"notification\", [\n";
      source += "    body == null ? \"\" : String(body),\n";
      source += "    heading == null ? \"\" : String(heading)\n";
      source += "  ]).then(function () {});\n};\n";
      append_alias(source, "GM.notification", "GM_notification");
    }
    if (script.has_grant(Grant::OpenInTab))
    {
      source += "GM.openInTab = function (url, options) {\n";
      source += "  let absolute = url == null ? \"\" : String(url);\n";
      source += "  try { absolute = new URL(absolute, location.href).href; } catch (error) {}\n";
      source += "  let focus = true;\n";
      source += "  if (typeof options === \"boolean\") { focus = !options; }\n";
      source += "  else if (options && typeof options === \"object\" && options.active === false) {\n";
      source += "    focus = false;\n  }\n";
      source += "  return __selainCall(\"openInTab\", [absolute, focus]).then(function () {});\n};\n";
      append_alias(source, "GM.openInTab", "GM_openInTab");
    }
    if (script.has_grant(Grant::RegisterMenuCommand))
    {
      source += "GM.registerMenuCommand = function (name, callback, accessKey) {\n";
      source += "  if (typeof callback !== \"function\") {\n";
      source += "    return Promise.reject(new Error(\"GM.registerMenuCommand requires a function\"));\n";
      source += "  }\n";
      source += "  const caption = String(name);\n";
      source += "  __selainCallbacks.set(caption, callback);\n";
      source += "  return __selainCall(\"registerMenuCommand\", [\n";
      source += "    caption,\n    accessKey == null ? \"\" : String(accessKey)\n";
      source += "  ]).then(function () {});\n};\n";
      append_alias(source, "GM.registerMenuCommand", "GM_registerMenuCommand");
    }
    if (script.has_grant(Grant::SetClipboard))
    {
      source += "GM.setClipboard = function (text) {\n";
      source += "  return __selainCall(\"setClipboard\", [text == null ? \"\" : String(text)]).then(function () {});\n";
      source += "};\n";
      append_alias(source, "GM.setClipboard", "GM_setClipboard");
    }

    append_requires(source, requires_source);

    if (script.run_at == RunAt::DocumentIdle)
    {
      source += "async function __selainRunUserScript() {\n";
      source += script.source;
      source += "\n}\n";
      source += "if (document.readyState === \"complete\") {\n";
      source += "  setTimeout(__selainRunUserScript, 0);\n";
      source += "} else {\n";
      source += "  window.addEventListener(\"load\", function () {\n";
      source += "    setTimeout(__selainRunUserScript, 0);\n";
      source += "  });\n}\n";
    } else {
      source += script.source;
      if (script.source.empty() || script.source.back() != '\n')
      {
        source.push_back('\n');
      }
    }

    source += "})();\n";

    return source;
  }
}
