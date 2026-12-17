// Analytics & Reports: six tabs with CSV export (Section 6.12).
import { $, html, icon, render, delegate, downloadBlob } from "../../core/dom.js";
import { readQuery, updateQuery } from "../../core/router.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin } from "../../components/adminSidebar.js";
import { createDateRange } from "../../components/dateRange.js";
import { tabsHtml, bindTabs } from "../../components/tabs.js";
import { showSkeleton, skeletons } from "../../components/skeleton.js";
import { renderError } from "../../components/emptyState.js";
import { setLoading } from "../../components/forms.js";
import { toast } from "../../components/toast.js";
import { REPORTS } from "../../components/reportViews.js";

const box = $("#page");
let range = { range: "month" };
let tab = "sales";
let sequence = 0;
let sortBy = null; // { key, direction } for the sortable products table

function draw(data) {
  const view = $("#view");
  const report = REPORTS[tab];
  render(view, report.html(data, sortBy));
  report.charts?.(view, data);
  view.reportData = data;
}

async function load() {
  const mine = ++sequence;
  const view = $("#view");
  view.innerHTML = "";
  const stop = showSkeleton(view, skeletons.block());
  try {
    const data = await adminApi.analytics.get(REPORTS[tab].endpoint, range);
    stop();
    if (mine === sequence) draw(data);
  } catch (error) {
    stop();
    if (mine === sequence && error.code !== "UNAUTHORIZED") renderError(view, error, load);
  }
}

async function exportCsv(button) {
  setLoading(button, true);
  try {
    const blob = await adminApi.exportReport({ report: tab, ...range });
    downloadBlob(blob, `velora-${tab}-${new Date().toLocaleDateString("en-CA")}.csv`);
    toast.success("CSV downloaded");
  } catch (error) { toast.fromError(error); }
  setLoading(button, false);
}

async function checkAbandoned(button) {
  setLoading(button, true);
  try {
    const { marked } = await adminApi.analytics.checkAbandoned();
    toast.success(`${marked} cart${marked === 1 ? "" : "s"} marked as abandoned`);
    load();
  } catch (error) { toast.fromError(error); setLoading(button, false); }
}

async function init() {
  await initAdmin({ title: "Analytics & Reports", active: "analytics" });
  const wanted = readQuery().tab;
  tab = REPORTS[wanted] ? wanted : "sales";
  render(box, html`<div class="admin-actions"><div id="range"></div><button type="button" class="btn btn-outline push" data-export>${icon("download", 18)} Export CSV</button></div>
    <div data-tabs>${tabsHtml(Object.entries(REPORTS).map(([key, r]) => [key, r.title]), tab, "Reports")}</div><div id="view"></div>`);
  createDateRange($("#range"), (value) => { range = value; load(); });
  // Analytics opens on This Month so every chart has a shape.
  $('#range [data-range="week"]').setAttribute("aria-pressed", "false");
  $('#range [data-range="month"]').setAttribute("aria-pressed", "true");
  bindTabs(box.querySelector("[data-tabs]"), (key) => { tab = key; sortBy = null; updateQuery({ tab: key }, { replace: true }); load(); });
  delegate(box, "click", "[data-export]", (e, b) => exportCsv(b));
  delegate(box, "click", "[data-check-abandoned]", (e, b) => checkAbandoned(b));
  delegate(box, "click", "[data-column]", (e, b) => {
    const key = b.dataset.column;
    sortBy = { key, direction: sortBy?.key === key && sortBy.direction === "desc" ? "asc" : "desc" };
    draw($("#view").reportData);
    $(`[data-column="${key}"]`).focus();
  });
  delegate(box, "click", "[data-formula]", (e, b) => {
    const note = b.closest(".stat-card").querySelector("[data-note]");
    note.hidden = !note.hidden;
    b.setAttribute("aria-expanded", String(!note.hidden));
  });
  load();
}

init();
