(function () {
  if (window.__selainAdblockInstalled) {
    return;
  }
  window.__selainAdblockInstalled = true;

  const handlers = window.webkit && window.webkit.messageHandlers;
  const handler = handlers && handlers.selainAdblock;
  if (!handler || typeof handler.postMessage !== "function") {
    return;
  }

  const applied = new Set();
  let styleEl = null;

  const documentRoot = () => document.documentElement || document.head;

  const ensureStyle = () => {
    if (styleEl && styleEl.isConnected) {
      return styleEl;
    }
    const root = documentRoot();
    if (!root) {
      return null;
    }
    styleEl = document.createElement("style");
    styleEl.setAttribute("data-selain-adblock", "1");
    root.appendChild(styleEl);
    return styleEl;
  };

  const addSelectors = (selectors) => {
    if (!Array.isArray(selectors) || selectors.length === 0) {
      return;
    }
    const el = ensureStyle();
    if (!el) {
      return;
    }
    let css = "";
    for (const selector of selectors) {
      if (!selector || applied.has(selector)) {
        continue;
      }
      applied.add(selector);
      css += selector + "{display:none !important;}\n";
    }
    if (css) {
      el.appendChild(document.createTextNode(css));
    }
  };

  const collectTokens = (seenClasses, seenIds) => {
    const classes = [];
    const ids = [];
    const nodes = document.querySelectorAll("[class],[id]");
    for (const node of nodes) {
      if (node.id && !seenIds.has(node.id)) {
        seenIds.add(node.id);
        ids.push(node.id);
      }
      if (!node.classList) {
        continue;
      }
      for (const name of node.classList) {
        if (!seenClasses.has(name)) {
          seenClasses.add(name);
          classes.push(name);
        }
      }
    }
    return { classes, ids };
  };

  const waitForRoot = () => {
    if (documentRoot()) {
      return Promise.resolve();
    }
    return new Promise((resolve) => {
      const ready = () => {
        if (documentRoot() || document.readyState !== "loading") {
          document.removeEventListener("readystatechange", ready);
          resolve();
        }
      };
      document.addEventListener("readystatechange", ready);
      ready();
    });
  };

  const queryResources = async () => {
    for (let attempt = 0; attempt < 20; ++attempt) {
      const resources = await handler.postMessage({
        op: "resources",
        url: location.href,
      });
      if (!resources || resources.enabled === false) {
        return resources;
      }
      if (!resources.pending) {
        return resources;
      }
      await new Promise((resolve) => setTimeout(resolve, 100));
    }
    return { enabled: false };
  };

  const apply = async () => {
    let resources;
    try {
      resources = await queryResources();
    } catch (error) {
      return;
    }
    if (!resources || resources.enabled === false) {
      return;
    }

    await waitForRoot();
    addSelectors(resources.hide_selectors || []);
    if (resources.generichide) {
      return;
    }

    const exceptions = resources.exceptions || [];
    const seenClasses = new Set();
    const seenIds = new Set();
    let pending = false;

    const scan = async () => {
      const tokens = collectTokens(seenClasses, seenIds);
      if (tokens.classes.length === 0 && tokens.ids.length === 0) {
        return;
      }
      try {
        const selectors = await handler.postMessage({
          op: "generic",
          classes: tokens.classes,
          ids: tokens.ids,
          exceptions: exceptions,
        });
        addSelectors(selectors || []);
      } catch (error) {
        // Ignore cosmetic query failures; network blocking still applies.
      }
    };

    const scheduleScan = () => {
      if (pending) {
        return;
      }
      pending = true;
      requestAnimationFrame(() => {
        pending = false;
        scan();
      });
    };

    await scan();
    const observer = new MutationObserver(scheduleScan);
    const observeRoot = () => {
      const root = documentRoot();
      if (!root) {
        return false;
      }
      observer.observe(root, {
        childList: true,
        subtree: true,
        attributes: true,
        attributeFilter: ["class", "id"],
      });
      return true;
    };
    if (!observeRoot()) {
      document.addEventListener("readystatechange", () => {
        if (observeRoot()) {
          scheduleScan();
        }
      });
    }
  };

  apply();
})();
