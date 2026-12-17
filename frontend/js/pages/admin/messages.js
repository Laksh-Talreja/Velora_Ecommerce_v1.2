// Contact messages: list on the left, full message on the right (Section 6.10).
import { $, html, icon, render, delegate } from "../../core/dom.js";
import { formatDate, formatDateTime } from "../../core/format.js";
import { CONFIG } from "../../config.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin, refreshBadges } from "../../components/adminSidebar.js";
import { loadInto, skeletons } from "../../components/skeleton.js";
import { emptyState } from "../../components/emptyState.js";
import { renderPagination } from "../../components/pagination.js";
import { confirmDialog } from "../../components/modal.js";
import { toast } from "../../components/toast.js";

let items = [], current = null, status = "", pageNumber = 1;

function drawList() {
  const list = $("#list");
  if (!items.length) {
    render(list, emptyState({ icon: "inbox", title: status ? "No unread messages" : "No messages yet.", level: 3, action: status ? { label: "Show all", name: "all" } : { label: "Refresh", name: "refresh" } }));
    return;
  }
  render(list, items.map((m) => html`<button type="button" class="message-row" data-open="${m.id}" aria-current="${current?.id === m.id}">
    <span class="row-between"><span>${m.read ? "" : html`<span class="unread-dot" title="Unread"></span><span class="sr-only">Unread</span>`}<strong>${m.name}</strong></span><span class="small muted">${formatDate(m.createdAt)}</span></span>
    <span class="small">${m.subject}</span><span class="preview">${m.message}</span></button>`));
}

function drawDetail() {
  const box = $("#detail");
  if (!current) { render(box, html`<p class="muted center">Select a message to read it.</p>`); return; }
  const m = current;
  render(box, html`<h3>${m.subject}</h3><p><strong>${m.name}</strong><br><a class="link" href="mailto:${m.email}">${m.email}</a><br><span class="small muted">${formatDateTime(m.createdAt)}</span></p>
    <p class="pre-wrap">${m.message}</p><div class="row">
      <a class="btn btn-primary" href="mailto:${m.email}?subject=${encodeURIComponent("Re: " + m.subject)}">${icon("mail", 18)} Reply by email</a>
      <button type="button" class="btn btn-outline" data-unread>Mark as unread</button>
      <button type="button" class="btn btn-ghost danger" data-delete>${icon("trash-2", 18)} Delete</button></div>`);
}

function load() {
  const list = $("#list");
  list.innerHTML = "";
  loadInto(list, {
    skeleton: skeletons.rows(4), errorTitle: "Couldn't load messages",
    load: () => adminApi.messages.list({ status, page: pageNumber, pageSize: CONFIG.ADMIN_PAGE_SIZE }),
    show(data) {
      items = data.items;
      pageNumber = data.page;
      drawList();
      renderPagination($("#pages"), data, (n) => { pageNumber = n; load(); });
    }
  });
}

async function setRead(message, read) {
  try {
    await adminApi.messages.setRead(message.id, read);
    message.read = read;
    drawList();
    refreshBadges();
    return true;
  } catch (error) { toast.fromError(error); return false; }
}

async function init() {
  await initAdmin({ title: "Messages", active: "messages" });
  render($("#page"), html`<div class="toolbar"><label>Status<select class="select" id="status"><option value="">All</option><option value="unread">Unread</option></select></label></div>
    <div class="inbox"><div><div class="card" id="list" style="padding:0"></div><div id="pages"></div></div><article class="card" id="detail"></article></div>`);
  drawDetail();
  $("#status").addEventListener("change", (e) => { status = e.target.value; pageNumber = 1; load(); });
  delegate($("#list"), "click", "[data-open]", (e, b) => {
    current = items.find((m) => m.id === b.dataset.open);
    drawDetail();
    drawList();
    if (!current.read) setRead(current, true); // opening marks it read
    if (window.innerWidth < 900) $("#detail").scrollIntoView({ behavior: "smooth" });
  });
  delegate($("#list"), "click", "[data-action]", (e, b) => {
    if (b.dataset.action === "all") { status = ""; $("#status").value = ""; }
    load();
  });
  delegate($("#detail"), "click", "[data-unread]", async () => { if (await setRead(current, false)) toast.success("Marked as unread"); });
  delegate($("#detail"), "click", "[data-delete]", async () => {
    if (!(await confirmDialog({ title: "Delete message?", message: `Delete the message from ${current.name}?`, confirmLabel: "Delete", danger: true }))) return;
    try {
      await adminApi.messages.delete(current.id);
      toast.success("Message deleted");
      current = null;
      drawDetail();
      load();
      refreshBadges();
    } catch (error) { toast.fromError(error); }
  });
  load();
}

init();
