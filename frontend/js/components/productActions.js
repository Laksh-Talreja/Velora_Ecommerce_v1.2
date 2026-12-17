// Add to Cart, wishlist heart and compare buttons, used by cards on every page.
import { icon, render, page, $$ } from "../core/dom.js";
import { state } from "../core/state.js";
import { goToLogin, currentPage } from "../core/router.js";
import { productsApi } from "../api/products.js";
import { cartApi } from "../api/cart.js";
import { wishlistApi } from "../api/wishlist.js";
import { compareApi } from "../api/compare.js";
import { toast } from "./toast.js";
import { setLoading } from "./forms.js";
import { openVariantPicker } from "./variantPicker.js";
import { cartDrawer } from "./cartDrawer.js";

export async function addProductToCart(productId, button) {
  setLoading(button, true);
  try {
    const { product } = await productsApi.get(productId, { track: false });
    if (product.variants.length === 1) {
      cartDrawer.open(await cartApi.add({ productId, variantId: product.variants[0].id, quantity: 1 }));
    } else {
      openVariantPicker(product, {
        async onChoose(variantId, quantity, close) {
          const cart = await cartApi.add({ productId, variantId, quantity });
          close();
          cartDrawer.open(cart);
        }
      });
    }
  } catch (error) {
    toast.fromError(error);
  } finally {
    setLoading(button, false);
  }
}

export async function toggleWishlist(productId) {
  if (!state.get("customer")) { goToLogin(currentPage()); return; }
  const saved = state.get("wishlistIds").includes(productId);
  try {
    if (saved) {
      await wishlistApi.remove(productId);
      toast.success("Removed from wishlist");
    } else {
      await wishlistApi.add(productId);
      toast.success("Added to wishlist", { label: "View", href: page("wishlist.html") });
    }
  } catch (error) {
    toast.fromError(error);
  }
}

export async function toggleCompare(productId) {
  try {
    if (state.get("compareIds").includes(productId)) await compareApi.remove(productId);
    else await compareApi.add(productId);
  } catch (error) {
    toast.fromError(error);
  }
}

/** Keeps every heart and compare button in step with the shared state. */
function syncButtons() {
  const wished = state.get("wishlistIds"), compared = state.get("compareIds");
  $$('[data-action="wishlist"]').forEach((b) => {
    const on = wished.includes(b.dataset.id);
    b.classList.toggle("is-saved", on);
    b.setAttribute("aria-pressed", String(on));
    const label = b.querySelector("[data-label]");
    if (label) label.textContent = on ? "Saved to Wishlist" : "Add to Wishlist";
    else b.setAttribute("aria-label", on ? "Remove from wishlist" : "Add to wishlist");
  });
  $$('[data-action="compare"]').forEach((b) => {
    const on = compared.includes(b.dataset.id);
    b.classList.toggle("is-on", on);
    b.setAttribute("aria-pressed", String(on));
    const label = b.querySelector("[data-label]");
    if (label) label.textContent = on ? "In Compare ✓" : "Add to Compare";
    else {
      b.setAttribute("aria-label", on ? "Remove from compare" : "Add to compare");
      render(b, icon(on ? "check" : "columns-3"));
    }
  });
}

export function initProductActions() {
  document.addEventListener("click", (event) => {
    const button = event.target.closest("[data-action][data-id]");
    if (!button) return;
    const { action, id } = button.dataset;
    if (action === "add-cart") addProductToCart(id, button);
    else if (action === "wishlist") toggleWishlist(id);
    else if (action === "compare") toggleCompare(id);
  });
  window.addEventListener("wishlist:updated", syncButtons);
  window.addEventListener("compare:updated", syncButtons);
}
