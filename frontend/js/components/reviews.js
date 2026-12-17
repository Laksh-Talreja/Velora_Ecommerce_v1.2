// Reviews section on the product page: summary, list, load more and the review form.
import { html, icon, render, page, delegate } from "../core/dom.js";
import { formatDate, plural } from "../core/format.js";
import { getToken } from "../core/session.js";
import { currentPage } from "../core/router.js";
import { required, lengthBetween } from "../core/validators.js";
import { reviewsApi } from "../api/reviews.js";
import { starsHtml, starInput, bindStarInput } from "./stars.js";
import { skeletons, loadInto } from "./skeleton.js";
import { field, handleForm } from "./forms.js";
import { toast } from "./toast.js";

const reviewItem = (r) => html`<article class="review"><div class="row-between"><strong>${r.name}</strong><span class="small muted">${formatDate(r.createdAt)}</span></div>
  <div class="row">${starsHtml(r.rating, 16)} ${r.verified ? html`<span class="badge badge-success">${icon("badge-check", 14)} Verified purchase</span>` : ""}</div><p>${r.comment}</p></article>`;

function summaryHtml({ average, count, distribution }) {
  return html`<div class="big">${average.toFixed(1)}</div><div>${starsHtml(average, 20)}<div class="muted">Based on ${plural(count, "review")}</div></div>
    <div>${[5, 4, 3, 2, 1].map((n) => html`<div class="dist-row"><span>${n} star${n > 1 ? "s" : ""}</span>
      <div class="progress"><span style="width:${count ? (distribution[n] / count) * 100 : 0}%"></span></div><span>${distribution[n]}</span></div>`)}</div>`;
}

export function mountReviews(root, product, { onSummary }) {
  root.hidden = false;
  const loggedIn = !!getToken();
  render(root, html`<h2 id="reviews-title">Reviews</h2><div class="two-col">
    <div><div data-list></div><div class="center"><button type="button" class="btn btn-outline" data-more hidden>Load more</button></div></div>
    <aside class="card"><div class="rating-summary" data-summary></div><hr>
      ${loggedIn ? html`<button type="button" class="btn btn-outline btn-block" data-write>${icon("pencil", 18)} Write a review</button>`
        : html`<a class="btn btn-outline btn-block" href="${page(`login.html?next=${encodeURIComponent(currentPage())}`)}">Log in to write a review</a>`}
      <div data-form></div></aside></div>`);
  const list = root.querySelector("[data-list]"), more = root.querySelector("[data-more]");
  const summaryBox = root.querySelector("[data-summary]"), formBox = root.querySelector("[data-form]");
  let current = 1;
  const empty = html`<p class="muted" data-none>No reviews yet. Be the first to review this product.</p>`;

  function showSummary(summary) {
    render(summaryBox, summaryHtml(summary));
    onSummary(summary);
  }

  loadInto(list, {
    skeleton: skeletons.rows(3),
    load: () => reviewsApi.list(product.id, { page: 1, pageSize: 5 }),
    errorTitle: "Couldn't load reviews",
    show(data) {
      showSummary(data.summary);
      render(list, data.items.length ? data.items.map(reviewItem) : empty);
      more.hidden = data.page >= data.totalPages;
    }
  });

  more.addEventListener("click", async () => {
    more.disabled = true;
    try {
      const data = await reviewsApi.list(product.id, { page: current + 1, pageSize: 5 });
      current = data.page;
      list.insertAdjacentHTML("beforeend", data.items.map((r) => String(reviewItem(r))).join(""));
      more.hidden = data.page >= data.totalPages;
    } catch (error) { toast.fromError(error); }
    more.disabled = false;
  });

  delegate(root, "click", "[data-write]", (event, button) => {
    button.hidden = true;
    render(formBox, html`<form class="stack" id="review-form">
      <div class="field" data-field="rating"><span class="field-label">Rating <span class="req">*</span></span>${starInput()}</div>
      ${field({ name: "comment", label: "Comment", type: "textarea", required: true, counter: 500, hint: "10–500 characters" })}
      <button type="submit" class="btn btn-primary">Submit Review</button></form>`);
    const form = formBox.querySelector("form");
    bindStarInput(form);
    handleForm(form, {
      rating: (v) => (required(v) ? "" : "Please choose a rating."),
      comment: (v) => (lengthBetween(v, 10, 500) ? "" : "Your comment must be 10 to 500 characters.")
    }, async (values) => {
      const { review, summary } = await reviewsApi.create(product.id, { rating: Number(values.rating), comment: values.comment.trim() });
      toast.success("Thanks! Your review has been posted.");
      formBox.innerHTML = "";
      list.querySelector("[data-none]")?.remove();
      list.insertAdjacentHTML("afterbegin", String(reviewItem(review)));
      showSummary(summary);
    });
    form.querySelector("[data-star]").focus();
  });
}
