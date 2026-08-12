// Shared fetch helper: talks JSON to the {success, code, message, data} envelope.
async function apiRequest(path, options = {}) {
    const opts = { headers: { "Content-Type": "application/json" }, ...options };
    if (opts.body && typeof opts.body !== "string") {
        opts.body = JSON.stringify(opts.body);
    }
    const res = await fetch(path, opts);
    const body = await res.json().catch(() => ({ success: false, message: "Invalid JSON response" }));
    if (!body.success) {
        const err = new Error(body.message || "Request failed");
        err.code = body.code || res.status;
        throw err;
    }
    return body.data;
}

function escapeHtml(value) {
    return String(value ?? "").replace(/[&<>"']/g, (c) => ({
        "&": "&amp;",
        "<": "&lt;",
        ">": "&gt;",
        '"': "&quot;",
        "'": "&#39;",
    }[c]));
}

function formatDateTime(value) {
    return value ? value.replace("T", " ") : "-";
}
