// Chart helpers. They use the Chart.js style API: new Chart(canvas, config).
import { el, html, render } from "../core/dom.js";

const token = (name) => getComputedStyle(document.documentElement).getPropertyValue(name).trim();
const charts = new WeakMap();

function draw(box, config, empty, summary) {
  charts.get(box)?.destroy();
  charts.delete(box);
  if (empty) { render(box, html`<p class="muted center">No data for this period</p>`); return; }
  box.innerHTML = "";
  const canvas = el("canvas", { role: "img", "aria-label": summary });
  box.append(canvas);
  charts.set(box, new window.Chart(canvas, config));
}

const base = (extra = {}) => ({ responsive: true, maintainAspectRatio: false, animation: false, ...extra });
const legend = (show) => ({ display: show, position: window.innerWidth < 700 ? "bottom" : "top" });

/** series: [{ label, data, color }] */
export function lineChart(box, { labels, series, format = String, summary = "Line chart" }) {
  const datasets = series.map((s) => ({ label: s.label, data: s.data, borderColor: token(s.color), backgroundColor: token(s.color), borderWidth: 2, tension: .25, pointRadius: 3 }));
  draw(box, {
    type: "line", data: { labels, datasets },
    options: base({ interaction: { mode: "index", intersect: false }, scales: { y: { beginAtZero: true } },
      plugins: { legend: legend(series.length > 1), tooltip: { callbacks: { label: (c) => `${c.dataset.label}: ${format(c.raw)}` } } } })
  }, !labels.length || series.every((s) => s.data.every((n) => !n)), summary);
}

export function barChart(box, { labels, series, horizontal = true, format = String, summary = "Bar chart" }) {
  const datasets = series.map((s) => ({ label: s.label, data: s.data, backgroundColor: token(s.color), borderRadius: 4 }));
  const axis = horizontal ? "x" : "y";
  draw(box, {
    type: "bar", data: { labels, datasets },
    options: base({ indexAxis: horizontal ? "y" : "x", scales: { [axis]: { beginAtZero: true } },
      plugins: { legend: legend(series.length > 1), tooltip: { callbacks: { label: (c) => `${c.dataset.label}: ${format(c.raw)}` } } } })
  }, !labels.length || series.every((s) => s.data.every((n) => !n)), summary);
}
