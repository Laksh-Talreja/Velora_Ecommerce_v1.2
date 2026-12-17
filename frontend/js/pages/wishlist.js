// Wishlist (Section 5.6). Login required.
import { $, html, icon, render, page, delegate } from "../core/dom.js";
import { plural } from "../core/format.js";
import { initHeader } from "../components/header.js";
import { wishlistApi } from "../api/wishlist.js";
import { productsApi } from "../api/products.js";
import { loadInto, skeletons } from "../components/skeleton.js";
import { emptyState } from "../components/emptyState.js";
import { productCard } from "../components/productCard.js";
import { confirmDialog } from "../components/modal.js";
import { openVariantPicker } from "../components/variantPicker.js";
import { cartDrawer } from "../components/cartDrawer.js";
import { setLoading } from "../components/forms.js";
import { toast } from "../components/toast.js";

const box = $("#wishlist"), actions = $("#actions");
let items = [];

const footer = (p) => html`${p.stockStatus === "out_of_stock"
  ? html`<button type="button" class="btn btn-primary btn-sm" disabled>Out of Stock</button>`
  : html`<button type="button" class="btn btn-primary btn-sm" data-move="${p.id}">Move to Cart</button>`}
  <button type="button" class="btn btn-ghost btn-sm" data-remove-wish="${p.id}">Remove</button>`;

function draw() {
  $("#title").textContent = `Wishlist (${items.length})`;
  render(actions, items.length ? html`<button type="button" class="btn btn-outline" data-move-all>${icon("shopping-bag", 18)} Move All to Cart</button>
    <button type="button" class="btn btn-ghost" data-clear>Clear Wishlist</button>` : "");
  if (!items.length) {
    render(box, emptyState({ icon: "heart", title: "Your wishlist is empty", text: "Save the pieces you love and find them here.", action: { label: "Explore Products", href: page("catalog.html"), variant: "btn-gold" } }));
    return;
  }
  render(box, items.map((p) => productCard(p, { footer: footer(p) })));
}

const load = () => loadInto(box, { skeleton: skeletons.cards(4), load: () => wishlistApi.get(), show: (data) => { items = data.items; draw(); } });

/** Fades the card out, then redraws without it. */
function drop(ids) {
  ids.forEach((id) => box.querySelector(`[data-card="${id}"]`)?.classList.add("fade-out"));
  items = items.filter((p) => !ids.includes(p.id));
  setTimeout(draw, 300);
}

async function move(id, button) {
  setLoading(button, true);
  try {
    const { product } = await productsApi.get(id, { track: false });
    const send = async (variantId, quantity, close) => {
      const data = await wishlistApi.moveToCart({ productId: id, variantId });
      close?.();
      drop([id]);
      cartDrawer.open(data.cart);
    };
    if (product.variants.length === 1) await send(product.variants[0].id);
    else openVariantPicker(product, { withQuantity: false, onChoose: send });
  } catch (error) { toast.fromError(error); }
  setLoading(button, false);
}

async function remove(id) {
  try {
    await wishlistApi.remove(id);
    drop([id]);
    toast.success("Removed from wishlist");
  } catch (error) { toast.fromError(error); }
}

async function moveAll(button) {
  setLoading(button, true);
  try {
    const data = await wishlistApi.moveAllToCart();
    const moved = data.moved.length, skipped = data.skipped.length;
    let message = `${plural(moved, "item")} moved to your bag.`;
    if (skipped) {
      const needSize = data.skipped.filter((s) => /size|option|variant/i.test(s.reason)).length;
      if (needSize) message += ` ${plural(needSize, "item")} need${needSize === 1 ? "s" : ""} a size — open ${needSize === 1 ? "it" : "them"} to choose.`;
      if (skipped - needSize) message += ` ${plural(skipped - needSize, "item")} could not be moved.`;
    }
    toast[moved ? "success" : "info"](message);
    if (moved) { drop(data.moved); cartDrawer.open(data.cart); }
  } catch (error) { toast.fromError(error); }
  setLoading(button, false);
}

async function init() {
  await initHeader({ requireLogin: true });
  delegate(box, "click", "[data-move]", (event, button) => move(button.dataset.move, button));
  delegate(box, "click", "[data-remove-wish]", (event, button) => remove(button.dataset.removeWish));
  delegate(actions, "click", "[data-move-all]", (event, button) => moveAll(button));
  delegate(actions, "click", "[data-clear]", async () => {
    if (!(await confirmDialog({ title: "Clear wishlist?", message: "Remove all saved products?", confirmLabel: "Clear Wishlist", danger: true }))) return;
    try { await wishlistApi.clear(); items = []; draw(); } catch (error) { toast.fromError(error); }
  });
  // Un-hearting a card on this page removes it from the grid.
  window.addEventListener("wishlist:updated", (event) => {
    const ids = event.detail || [];
    const gone = items.filter((p) => !ids.includes(p.id)).map((p) => p.id);
    if (gone.length) drop(gone);
  });
  load();
}

init();
