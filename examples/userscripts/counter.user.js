// ==UserScript==
// @name         Selain visit counter
// @namespace    https://github.com/RauliL/selain
// @match        https://example.com/*
// @grant        GM.getValue
// @grant        GM.setValue
// @run-at       document-end
// ==/UserScript==

const visits = (await GM.getValue("visits", 0)) + 1;

await GM.setValue("visits", visits);

const note = document.createElement("p");

note.id = "selain-visit-counter";
note.textContent = "Selain visits: " + visits;
document.body.prepend(note);
