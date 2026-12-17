// "Choose a colour / size" modal for products with several variants.
import { html, icon, asset } from "../core/dom.js";
import { openModal } from "./modal.js";
import { qtyStepper, bindQty, setQty } from "./qtyStepper.js";
import { setLoading } from "./forms.js";
import { toast } from "./toast.js";
import { priceHtml } from "./productCard.js";
import { mountVariantSelect, variantTitle, limitFor, variantImage, hasColors, hasOptions } from "./variantSelect.js";

export { variantTitle };

/** openVariantPicker(product, { onChoose(variantId, quantity, close), withQuantity }) */
export function openVariantPicker(product, { onChoose, withQuantity = true }) {
  const heading = hasColors(product) && hasOptions(product) ? "colour and size" : hasColors(product) ? "colour" : variantTitle(product.variantType).toLowerCase();
  const modal = openModal({
    title: `Choose ${heading}`,
    content: html`<div class="mini-item"><img class="thumb" data-thumb src="${asset(product.images[0])}" alt="${product.name}">
        <div><strong>${product.name}</strong><div>${priceHtml(product)}</div></div></div>
      <div data-picker></div>
      ${withQuantity ? html`<div class="field"><span class="field-label">Quantity</span><div>${qtyStepper({ value: 1, max: Math.max(1, limitFor(product, null)) })}</div></div>` : ""}
      <button type="button" class="btn btn-gold btn-block" data-add>${icon("shopping-bag", 18)} Add to Bag</button>`
  });
  const root = modal.element;
  bindQty(root);
  const picker = mountVariantSelect(root.querySelector("[data-picker]"), product, {
    onChange(sel, variant) {
      const thumb = root.querySelector("[data-thumb]");
      if (variant) thumb.src = asset(variantImage(product, variant));
      const box = root.querySelector(".qty");
      if (box && variant) setQty(box, Number(box.querySelector("input").value), limitFor(product, variant));
    }
  });
  root.addEventListener("click", async (event) => {
    const add = event.target.closest("[data-add]");
    if (!add) return;
    if (!picker.check()) return;
    const variant = picker.variant();
    setLoading(add, true);
    try {
      const quantity = Number(root.querySelector(".qty input")?.value || 1);
      await onChoose(variant.id, quantity, modal.close);
    } catch (problem) {
      setLoading(add, false);
      toast.fromError(problem);
    }
  });
}
