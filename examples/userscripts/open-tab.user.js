// ==UserScript==
// @name         Selain open tab
// @namespace    https://github.com/RauliL/selain
// @match        https://example.com/*
// @grant        GM.openInTab
// @grant        GM.notification
// @grant        GM.registerMenuCommand
// @grant        GM.setClipboard
// ==/UserScript==

GM.registerMenuCommand("Copy page title", () => {
  GM.setClipboard(document.title);
  GM.notification("Copied the page title");
}, "c");

GM.registerMenuCommand("Open Selain homepage", () => {
  GM.openInTab("https://github.com/RauliL/selain", true);
}, "o");
