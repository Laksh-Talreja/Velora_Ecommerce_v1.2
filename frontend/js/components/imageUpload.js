// Upload / replace a single image from the admin (hero banner, category tiles). Uses the same protected upload route as products:
// JPEG, PNG or WebP, up to 5 MB, checked again by the server. The returned path is written into the form's image field;
// it is stored when the section is saved.
import { html, icon, asset } from "../core/dom.js";
import { adminApi } from "../api/admin.js";
import { toast } from "./toast.js";

const OK_TYPES = ["image/jpeg", "image/png", "image/webp"], MAX_BYTES = 5 * 1024 * 1024;

/** The button + status line. Put it next to the image path field. */
export const imageUploadButton = (label = "Upload / replace image") => html`<div class="row" data-image-upload>
  <label class="btn btn-outline btn-sm upload-pick">${icon("upload", 16)} ${label}<input type="file" accept="image/jpeg,image/png,image/webp" hidden data-image-file></label>
  <span class="small muted" data-image-status role="status"></span></div>`;

/** Wires every [data-image-file] inside `root`: after a successful upload `pathInput.value` is the new path and `previewImg` shows it. */
export function bindImageUpload(root, pathInput, previewImg, onChange) {
  root.addEventListener("change", async (event) => {
    const input = event.target.closest?.("[data-image-file]");
    if (!input || !root.contains(input) || !input.files?.length) return;
    const file = input.files[0], status = input.closest("[data-image-upload]").querySelector("[data-image-status]");
    input.value = "";
    if (!OK_TYPES.includes(file.type)) { status.textContent = ""; toast.error("Only JPEG, PNG or WebP images are allowed."); return; }
    if (file.size > MAX_BYTES) { status.textContent = ""; toast.error("That image is larger than 5 MB."); return; }
    status.textContent = `Uploading ${file.name}…`;
    try {
      const data = await adminApi.upload(file);
      pathInput.value = data.path || data.url;
      if (previewImg) { delete previewImg.dataset.fallback; previewImg.src = asset(pathInput.value); }
      status.textContent = "Uploaded. Press Save to publish it.";
      onChange?.(pathInput.value);
    } catch (error) { status.textContent = ""; toast.fromError(error); }
  });
}
