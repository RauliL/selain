// ==UserScript==
// @name         Selain xhr
// @namespace    https://github.com/RauliL/selain
// @match        https://example.com/*
// @grant        GM.xmlHttpRequest
// @grant        GM.notification
// @connect      example.com
// ==/UserScript==

const response = await GM.xmlHttpRequest({
  method: "GET",
  url: "https://example.com/",
  responseType: "text",
});

GM.notification("example.com replied " + response.status);
