// DSA Insight: nine cards, one generic renderer (Section 6.13).
import { $, html, icon, render } from "../../core/dom.js";
import { titleCase } from "../../core/format.js";
import { adminApi } from "../../api/admin.js";
import { initAdmin, refreshBadges } from "../../components/adminSidebar.js";
import { loadInto, skeletons } from "../../components/skeleton.js";
import { setLoading } from "../../components/forms.js";
import { toast } from "../../components/toast.js";

const CARDS = [
  { section: "array", name: "Array", use: "Product storage that grows when full." },
  { section: "stack", name: "Stack", use: "Cart Undo.", inputs: ["session"] },
  { section: "linkedlist", name: "Linked List", use: "Cart items.", inputs: ["session"], chain: true },
  { section: "queue", name: "Queue", use: "Order processing.", inputs: ["process"], chain: true },
  { section: "bst", name: "BST", use: "Price ordering and range search.", inputs: ["range"] },
  { section: "hash", name: "Hash Table", use: "Product ID lookup.", inputs: ["productId"] },
  { section: "graph", name: "Graph", use: "Related products.", inputs: ["product"] },
  { section: "sorting", name: "Sorting", use: "Ordering the product list.", inputs: ["sort"] },
  { section: "counters", name: "Counters", use: "Analytics totals.", inputs: ["product"] }
];
let products = [];

const select = (name, label, options) => html`<div class="field"><label>${label}<select class="select" name="${name}">${options.map(([v, t]) => html`<option value="${v}">${t}</option>`)}</select></label></div>`;
const number = (name, label, value) => html`<div class="field"><label>${label}<input class="input" type="number" min="0" name="${name}" value="${value}"></label></div>`;

function inputs(kind) {
  const list = products.map((p) => [p.id, p.name]);
  if (kind === "session") return select("sessionId", "Session", [["", "No active carts yet"]]);
  if (kind === "range") return html`<div class="form-grid">${number("min", "Min price", 5000)}${number("max", "Max price", 20000)}</div>`;
  if (kind === "productId") return html`<div class="field"><label>Product ID<input class="input" name="productId" value="p002"></label></div>`;
  if (kind === "product") return select("productId", "Product", list);
  if (kind === "sort") return html`<div class="form-grid">${select("sortBy", "Sort field", [["price", "Price"], ["name", "Name"], ["score", "Score"]])}
    ${select("algorithm", "Algorithm", [["bubble", "Bubble"], ["insertion", "Insertion"], ["merge", "Merge"], ["quick", "Quick"], ["all", "Compare all"]])}</div>`;
  return html`<div class="field"><button type="button" class="btn btn-outline btn-sm" data-process>Process Next Order</button></div>`;
}

const statName = (key) => (/\s/.test(key) ? key : titleCase(key.replace(/([a-z])([A-Z0-9])/g, "$1_$2")));

/** One renderer for every section. */
function resultHtml(data, chain) {
  const item = (i) => html`<li><strong>${i.label}</strong> <span class="muted">${i.detail}</span></li>`;
  const items = !data.items.length ? html`<p class="muted">Nothing stored right now.</p>`
    : chain ? html`<ul class="dsa-items dsa-chain" tabindex="0">${data.items.map((i) => html`${item(i)}<li class="arrow" aria-hidden="true">→</li>`)}<li>null</li></ul>`
    : html`<ul class="dsa-items" tabindex="0">${data.items.map(item)}</ul>`;
  return html`<p class="small"><strong>${data.structure}</strong> — ${data.description}</p>
    <div class="stat-chips">${Object.entries(data.stats || {}).map(([k, v]) => html`<span class="chip chip-static">${statName(k)}: <strong>${v}</strong></span>`)}</div>
    ${items}<h4 style="margin-top:12px">How the backend did this</h4><ol class="steps-list">${(data.steps || []).map((s) => html`<li>${s}</li>`)}</ol>`;
}

function run(card, element) {
  const result = element.querySelector("[data-result]");
  const query = { section: card.section };
  element.querySelectorAll("[name]").forEach((n) => { query[n.name] = n.value.trim(); });
  result.innerHTML = "";
  return loadInto(result, {
    skeleton: skeletons.rows(2),
    load: () => adminApi.dsaInsight(query),
    show(data) {
      const sessions = element.querySelector('[name="sessionId"]');
      if (sessions && data.options) {
        const chosen = sessions.value;
        render(sessions, data.options.length ? data.options.map((o) => html`<option value="${o.value}">${o.label}</option>`) : html`<option value="">No active carts yet</option>`);
        if (data.options.some((o) => o.value === chosen)) sessions.value = chosen;
      }
      render(result, resultHtml(data, card.chain));
    }
  });
}

async function init() {
  await initAdmin({ title: "DSA Insight", active: "dsa" });
  try { products = (await adminApi.products.list({ pageSize: 100, sort: "name_asc" })).items; } catch (error) { toast.fromError(error); }
  render($("#page"), html`<p class="muted">See the data structures behind each feature.</p><div class="grid grid-3">${CARDS.map((c) => html`<section class="card" data-card="${c.section}">
    <span class="badge badge-gold">${c.name}</span><p style="margin-top:12px">Used for: ${c.use}</p>${(c.inputs || []).map(inputs)}
    <button type="button" class="btn btn-primary btn-sm" data-run>${icon("play", 16)} Run / Refresh</button><div class="dsa-result" data-result aria-live="polite"></div></section>`)}</div>`);
  CARDS.forEach((card) => {
    const element = $(`[data-card="${card.section}"]`);
    element.querySelector("[data-run]").addEventListener("click", () => run(card, element));
    element.querySelectorAll("select").forEach((n) => n.addEventListener("change", () => run(card, element)));
    element.querySelector("[data-process]")?.addEventListener("click", async (event) => {
      const button = event.currentTarget;
      setLoading(button, true);
      try { toast.success((await adminApi.orders.processNext()).message); }
      catch (error) { error.code === "QUEUE_EMPTY" ? toast.info("No orders are waiting.") : toast.fromError(error); }
      setLoading(button, false);
      run(card, element);
      refreshBadges();
    });
    run(card, element);
  });
}

init();
