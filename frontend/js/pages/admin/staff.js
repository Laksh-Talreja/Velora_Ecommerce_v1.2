// Staff & Permissions: placeholder for a future commercial feature. No API calls.
import { $, html, icon, render } from "../../core/dom.js";
import { initAdmin } from "../../components/adminSidebar.js";

const ROLES = [["Manager", "Everything except store ownership settings"], ["Product/Inventory Staff", "Products, categories and stock"], ["Order Staff", "Orders, customers and messages"]];

async function init() {
  await initAdmin({ title: "Staff & Permissions", active: "staff", check: false });
  render($("#page"), html`<div class="card narrow center"><span class="stat-icon" style="margin:0 auto 12px">${icon("lock", 24)}</span><h2>Coming soon</h2>
    <p>A production version of Velora will let the store owner create staff logins and give each person a role, so everyone sees only the tools they need.</p>
    <div class="table-wrap" style="text-align:left"><table class="table" aria-label="Preview of roles"><thead><tr><th>Role</th><th>Can manage</th></tr></thead><tbody>${ROLES.map(([role, can]) => html`<tr><td><strong>${role}</strong></td><td>${can}</td></tr>`)}</tbody></table></div></div>`);
}

init();
