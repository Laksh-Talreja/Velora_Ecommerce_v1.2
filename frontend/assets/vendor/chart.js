/*
 * Velora mini chart library (NOT the official Chart.js).
 * It supports only what the admin dashboard needs, using the same
 * new Chart(canvas, config) format: "line" and "bar" (vertical, horizontal,
 * grouped), a legend and hover tooltips.
 * To use the official library, replace this file with chart.umd.js from Chart.js 4.
 */
(function () {
  const FONT = '12px Inter, system-ui, sans-serif';

  const css = (name, fallback) => getComputedStyle(document.documentElement).getPropertyValue(name).trim() || fallback;
  const short = (n) => (n >= 1e6 ? +(n / 1e6).toFixed(1) + "M" : n >= 1e3 ? +(n / 1e3).toFixed(1) + "k" : String(n));

  function niceMax(max) {
    if (max <= 4) return 4;
    const step = Math.pow(10, Math.floor(Math.log10(max / 4)));
    const unit = [1, 2, 2.5, 5, 10].find((m) => m * step * 4 >= max);
    return unit * step * 4;
  }

  function trim(ctx, text, width) {
    let out = String(text);
    if (ctx.measureText(out).width <= width) return out;
    while (out.length > 1 && ctx.measureText(out + "…").width > width) out = out.slice(0, -1);
    return out + "…";
  }

  class Chart {
    constructor(canvas, config) {
      this.canvas = canvas;
      this.config = config;
      this.options = config.options || {};
      this.hover = null;
      const box = canvas.parentElement;
      this.tip = document.createElement("div");
      this.tip.style.cssText = "position:absolute;pointer-events:none;display:none;background:#1E1C17;color:#F5EFE0;border:1px solid #C9A23F;padding:6px 10px;border-radius:6px;font:" + FONT + ";white-space:nowrap;z-index:5";
      box.appendChild(this.tip);
      canvas.style.display = "block";
      this.onMove = (e) => this.move(e);
      this.onLeave = () => { this.hover = null; this.tip.style.display = "none"; this.draw(); };
      canvas.addEventListener("mousemove", this.onMove);
      canvas.addEventListener("click", this.onMove);
      canvas.addEventListener("mouseleave", this.onLeave);
      this.observer = new ResizeObserver(() => this.draw());
      this.observer.observe(box);
      this.draw();
    }

    destroy() {
      this.observer.disconnect();
      this.tip.remove();
      this.canvas.removeEventListener("mousemove", this.onMove);
      this.canvas.removeEventListener("click", this.onMove);
      this.canvas.removeEventListener("mouseleave", this.onLeave);
    }

    draw() {
      const box = this.canvas.parentElement;
      const width = box.clientWidth, height = box.clientHeight || 280;
      if (!width) return;
      const ratio = window.devicePixelRatio || 1;
      this.canvas.width = width * ratio;
      this.canvas.height = height * ratio;
      this.canvas.style.width = width + "px";
      this.canvas.style.height = height + "px";
      const ctx = this.canvas.getContext("2d");
      ctx.scale(ratio, ratio);
      ctx.font = FONT;
      ctx.textBaseline = "middle";
      this.hits = [];

      const { labels, datasets } = this.config.data;
      const horizontal = this.options.indexAxis === "y";
      const text = css("--text-muted", "#5E5A52"), grid = css("--border", "#E7E2D8");
      const legend = (this.options.plugins || {}).legend || {};
      const area = { left: 44, right: width - 12, top: 10, bottom: height - 26 };

      if (legend.display !== false) this.drawLegend(ctx, datasets, width, height, legend.position, area, text);
      if (horizontal) area.left = Math.min(150, width * 0.34);

      const max = niceMax(Math.max(0, ...datasets.flatMap((d) => d.data)));
      ctx.strokeStyle = grid;
      ctx.fillStyle = text;
      ctx.lineWidth = 1;
      for (let i = 0; i <= 4; i++) {
        ctx.beginPath();
        if (horizontal) {
          const x = area.left + ((area.right - area.left) * i) / 4;
          ctx.moveTo(x, area.top); ctx.lineTo(x, area.bottom);
          ctx.textAlign = i === 4 ? "right" : "center";
          ctx.fillText(short((max * i) / 4), x, area.bottom + 14);
        } else {
          const y = area.bottom - ((area.bottom - area.top) * i) / 4;
          ctx.moveTo(area.left, y); ctx.lineTo(area.right, y);
          ctx.textAlign = "right";
          ctx.fillText(short((max * i) / 4), area.left - 6, y);
        }
        ctx.stroke();
      }

      if (this.config.type === "line") this.drawLines(ctx, labels, datasets, area, max, text);
      else this.drawBars(ctx, labels, datasets, area, max, text, horizontal);
    }

    drawLegend(ctx, datasets, width, height, position, area, text) {
      const sizes = datasets.map((d) => ctx.measureText(d.label || "").width + 32);
      let x = Math.max(0, (width - sizes.reduce((a, b) => a + b, 0)) / 2);
      const y = position === "bottom" ? height - 10 : 10;
      datasets.forEach((d, i) => {
        ctx.fillStyle = d.backgroundColor;
        ctx.fillRect(x, y - 5, 10, 10);
        ctx.fillStyle = text;
        ctx.textAlign = "left";
        ctx.fillText(d.label || "", x + 16, y);
        x += sizes[i];
      });
      if (position === "bottom") area.bottom -= 22;
      else area.top += 24;
    }

    drawLines(ctx, labels, datasets, area, max, text) {
      const x = (i) => (labels.length === 1 ? (area.left + area.right) / 2 : area.left + 4 + ((area.right - area.left - 8) * i) / (labels.length - 1));
      const y = (v) => area.bottom - ((area.bottom - area.top) * v) / max;
      const every = Math.max(1, Math.ceil(labels.length / Math.max(2, Math.floor((area.right - area.left) / 64))));
      ctx.fillStyle = text;
      labels.forEach((label, i) => {
        if (i % every) return;
        ctx.textAlign = i === 0 ? "left" : x(i) > area.right - 30 ? "right" : "center";
        ctx.fillText(label, x(i), area.bottom + 14);
      });
      datasets.forEach((set) => {
        ctx.strokeStyle = set.borderColor;
        ctx.lineWidth = set.borderWidth || 2;
        ctx.beginPath();
        set.data.forEach((v, i) => (i ? ctx.lineTo(x(i), y(v)) : ctx.moveTo(x(i), y(v))));
        ctx.stroke();
        ctx.fillStyle = set.borderColor;
        set.data.forEach((v, i) => {
          ctx.beginPath();
          ctx.arc(x(i), y(v), this.hover && this.hover.index === i ? 5 : labels.length > 20 ? 2 : 3, 0, Math.PI * 2);
          ctx.fill();
        });
      });
      const half = (area.right - area.left) / Math.max(1, labels.length - 1) / 2;
      labels.forEach((label, i) => this.hits.push({ x1: x(i) - half, x2: x(i) + half, y1: area.top, y2: area.bottom, index: i, sets: datasets.map((_, s) => s) }));
    }

    drawBars(ctx, labels, datasets, area, max, text, horizontal) {
      const length = horizontal ? area.bottom - area.top : area.right - area.left;
      const group = length / Math.max(1, labels.length);
      const thick = Math.min(28, (group * 0.7) / datasets.length);
      labels.forEach((label, i) => {
        const start = (horizontal ? area.top : area.left) + group * i + (group - thick * datasets.length) / 2;
        ctx.fillStyle = text;
        if (horizontal) { ctx.textAlign = "right"; ctx.fillText(trim(ctx, label, area.left - 10), area.left - 6, start + (thick * datasets.length) / 2); }
        else { ctx.textAlign = "center"; ctx.fillText(trim(ctx, label, group - 4), area.left + group * i + group / 2, area.bottom + 14); }
        datasets.forEach((set, s) => {
          const value = set.data[i], offset = start + thick * s;
          ctx.fillStyle = set.backgroundColor;
          ctx.globalAlpha = this.hover && this.hover.index === i && this.hover.sets[0] === s ? 0.75 : 1;
          if (horizontal) {
            const w = ((area.right - area.left) * value) / max;
            ctx.fillRect(area.left, offset, w, thick - 1);
            this.hits.push({ x1: area.left, x2: area.right, y1: offset, y2: offset + thick, index: i, sets: [s] });
          } else {
            const h = ((area.bottom - area.top) * value) / max;
            ctx.fillRect(offset, area.bottom - h, thick - 1, h);
            this.hits.push({ x1: offset, x2: offset + thick, y1: area.top, y2: area.bottom, index: i, sets: [s] });
          }
          ctx.globalAlpha = 1;
        });
      });
    }

    move(event) {
      const rect = this.canvas.getBoundingClientRect();
      const px = event.clientX - rect.left, py = event.clientY - rect.top;
      const hit = (this.hits || []).find((h) => px >= h.x1 && px <= h.x2 && py >= h.y1 && py <= h.y2);
      if (!hit) { if (this.hover) this.onLeave(); return; }
      this.hover = hit;
      this.draw();
      const { labels, datasets } = this.config.data;
      const callback = this.options.plugins?.tooltip?.callbacks?.label;
      this.tip.textContent = "";
      const title = document.createElement("strong");
      title.textContent = labels[hit.index];
      this.tip.appendChild(title);
      hit.sets.forEach((s) => {
        const set = datasets[s], raw = set.data[hit.index];
        const line = document.createElement("div");
        line.textContent = callback ? callback({ dataset: set, raw, label: labels[hit.index] }) : `${set.label}: ${raw}`;
        this.tip.appendChild(line);
      });
      this.tip.style.display = "block";
      this.tip.style.left = Math.max(0, Math.min(px + 12, rect.width - this.tip.offsetWidth)) + "px";
      this.tip.style.top = Math.max(0, py - this.tip.offsetHeight - 8) + "px";
    }
  }

  window.Chart = Chart;
})();
