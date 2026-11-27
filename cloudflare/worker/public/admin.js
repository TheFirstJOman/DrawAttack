(() => {
  const $ = (id) => document.getElementById(id);
  const state = { token: "", timer: null, busy: false };
  const login = $("login");
  const dashboard = $("dashboard");
  const loginMessage = $("login-message");
  const dashboardMessage = $("dashboard-message");

  function escapeHtml(value) {
    return String(value ?? "").replace(/[&<>"']/g, (char) => ({
      "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;",
    })[char]);
  }

  function formatTime(value) {
    if (!value) return "Never";
    const date = new Date(Number(value) * 1000);
    return Number.isNaN(date.getTime()) ? "—" : date.toLocaleString([], { month: "short", day: "numeric", hour: "numeric", minute: "2-digit" });
  }

  function formatDuration(value) {
    const n = Number(value || 0);
    return n < 1000 ? `${Math.round(n)} ms` : `${(n / 1000).toFixed(2)} s`;
  }

  function showLogin(message = "") {
    clearInterval(state.timer);
    state.timer = null;
    state.token = "";
    sessionStorage.removeItem("drawattack_admin_token");
    dashboard.hidden = true;
    login.hidden = false;
    loginMessage.textContent = message;
    $("token").value = "";
  }

  function showDashboard() {
    login.hidden = true;
    dashboard.hidden = false;
    loginMessage.textContent = "";
    if (!state.timer) state.timer = setInterval(() => loadDashboard(true), 30000);
  }

  async function api(path, options = {}) {
    const headers = new Headers(options.headers || {});
    headers.set("Authorization", `Bearer ${state.token}`);
    if (options.body && !headers.has("Content-Type")) headers.set("Content-Type", "application/json");
    const response = await fetch(path, { ...options, headers, cache: "no-store" });
    const payload = await response.json().catch(() => ({}));
    if (response.status === 401) {
      showLogin("That token was rejected. Rotate or re-enter the Worker admin secret.");
      throw new Error("Unauthorized");
    }
    if (!response.ok) throw new Error(payload.error || `Request failed (${response.status})`);
    return payload;
  }

  function setMessage(message, error = false) {
    dashboardMessage.textContent = message;
    dashboardMessage.classList.toggle("error", error);
    dashboardMessage.hidden = !message;
  }

  function renderChart(series) {
    const host = $("traffic-chart");
    if (!series?.length) {
      host.innerHTML = '<div class="empty-state">No request telemetry yet. Traffic will appear here after the dashboard is deployed.</div>';
      return;
    }
    const max = Math.max(1, ...series.map((row) => Number(row.requests || 0)));
    host.innerHTML = series.map((row) => {
      const count = Number(row.requests || 0);
      const errors = Number(row.errors || 0);
      const height = Math.max(2, (count / max) * 100);
      const errorHeight = count ? Math.max(2, (errors / max) * 100) : 0;
      const label = `${formatTime(row.bucket)} · ${count} requests · ${errors} errors`;
      return `<div class="chart-column" data-tip="${escapeHtml(label)}"><div class="chart-bar" style="height:${height}%"></div>${errors ? `<div class="chart-bar error" style="height:${errorHeight}%"></div>` : ""}</div>`;
    }).join("");
  }

  function renderRoutes(routes) {
    const host = $("routes-list");
    if (!routes?.length) {
      host.innerHTML = '<div class="empty-state">No route activity recorded in this window yet.</div>';
      return;
    }
    const max = Math.max(1, ...routes.map((r) => Number(r.requests || 0)));
    host.innerHTML = routes.map((route) => {
      const percent = Math.max(1, Number(route.requests || 0) / max * 100);
      return `<div class="route-item"><span class="route-name">${escapeHtml(route.route)}</span><span class="route-count">${Number(route.requests || 0).toLocaleString()} · ${Number(route.errors || 0)} errors</span><div class="route-meter"><span style="width:${percent}%"></span></div></div>`;
    }).join("");
  }

  function renderSubmissionBreakdown(counts) {
    const values = ["pending", "approved", "rejected"];
    $("submission-breakdown").innerHTML = values.map((key) => `<div class="breakdown-item"><strong>${Number(counts?.[key] || 0).toLocaleString()}</strong><span>${key}</span></div>`).join("");
  }

  function renderSubmissions(rows) {
    const body = $("submissions-body");
    if (!rows?.length) {
      body.innerHTML = '<tr><td colspan="6" class="empty-state">Nothing in this submission view.</td></tr>';
      return;
    }
    body.innerHTML = rows.map((row) => {
      const status = String(row.status || "pending");
      const actions = status === "pending"
        ? `<div class="row-actions"><button class="small-button approve" data-action="approve" data-id="${escapeHtml(row.id)}">Approve</button><button class="small-button reject" data-action="reject" data-id="${escapeHtml(row.id)}">Reject</button></div>`
        : '<span class="muted">Reviewed</span>';
      return `<tr><td>${escapeHtml(row.address)}</td><td>${escapeHtml(row.platform)}</td><td>${escapeHtml(row.client_version)}</td><td><span class="status-pill ${escapeHtml(status)}">${escapeHtml(status)}</span></td><td>${escapeHtml(formatTime(row.submitted_at))}</td><td>${actions}</td></tr>`;
    }).join("");
  }

  function renderServers(rows) {
    const body = $("servers-body");
    $("directory-label").textContent = `${rows?.length || 0} shown`;
    if (!rows?.length) {
      body.innerHTML = '<tr><td colspan="4" class="empty-state">No published servers found.</td></tr>';
      return;
    }
    body.innerHTML = rows.map((row) => {
      const protectedEntry = row.source === "pbj-global";
      const action = protectedEntry ? '<span class="muted">Core service</span>' : `<button class="small-button remove" data-action="remove-server" data-id="${Number(row.id)}">Remove</button>`;
      return `<tr><td>${escapeHtml(row.address)}</td><td>${escapeHtml(row.source)}</td><td>${escapeHtml(formatTime(row.added_at))}</td><td>${action}</td></tr>`;
    }).join("");
  }

  function renderErrors(rows) {
    const body = $("errors-body");
    if (!rows?.length) {
      body.innerHTML = '<tr><td colspan="5" class="empty-state">No HTTP 5xx errors recorded. Good sign.</td></tr>';
      return;
    }
    body.innerHTML = rows.map((row) => `<tr><td>${escapeHtml(formatTime(row.occurred_at))}</td><td>${escapeHtml(row.route)}</td><td>${escapeHtml(row.method)}</td><td>${Number(row.status)}</td><td>${escapeHtml(formatDuration(row.duration_ms))}</td></tr>`).join("");
  }

  function renderOverview(data) {
    const rooms = data.rooms || {};
    const global = rooms.global;
    const telemetry = data.telemetry || {};
    $("global-players").textContent = global ? `${Number(global.players || 0)} / ${Number(global.maxPlayers || 16)}` : "—";
    $("global-ready").textContent = global ? `${Number(global.ready || 0)} Ready · ${global.phase === "play" ? "Round active" : "Lobby"}` : "Global room unavailable";
    $("global-phase").textContent = global ? (global.phase === "play" ? "ROUND ACTIVE" : "LOBBY") : "UNAVAILABLE";
    $("active-rooms").textContent = Number(rooms.active || 0).toLocaleString();
    $("room-breakdown").textContent = `${Number(rooms.public || 0)} public · ${Number(rooms.private || 0)} private`;
    $("pending-count").textContent = Number(data.submissions?.pending || 0).toLocaleString();
    $("server-count").textContent = Number(data.servers?.total || 0).toLocaleString();
    $("server-breakdown").textContent = `${Number(data.servers?.community || 0)} community · ${Number(data.servers?.global || 0)} core`;
    $("request-count").textContent = Number(telemetry.requestCount || 0).toLocaleString();
    $("server-errors").textContent = Number(telemetry.serverErrors || 0).toLocaleString();
    $("client-errors").textContent = Number(telemetry.clientErrors || 0).toLocaleString();
    $("latency").textContent = formatDuration(telemetry.averageLatencyMs || 0);
    $("last-request").textContent = formatTime(telemetry.lastRequestAt);
    $("updated").textContent = `Updated ${new Date().toLocaleTimeString([], { hour: "numeric", minute: "2-digit", second: "2-digit" })}`;
    renderChart(telemetry.series);
    renderRoutes(telemetry.routes);
    renderSubmissionBreakdown(data.submissions);
    renderErrors(telemetry.recentErrors);
  }

  async function loadDashboard(silent = false) {
    if (state.busy || !state.token) return;
    state.busy = true;
    if (!silent) setMessage("");
    try {
      const range = $("range").value;
      const filter = $("submission-filter").value;
      const [overview, submissions, servers] = await Promise.all([
        api(`/api/admin/overview?range=${encodeURIComponent(range)}`),
        api(`/api/admin/submissions?status=${encodeURIComponent(filter)}`),
        api("/api/admin/servers"),
      ]);
      renderOverview(overview);
      renderSubmissions(submissions);
      renderServers(servers);
      $("connection-label").textContent = "AUTHENTICATED · LIVE";
    } catch (error) {
      if (error.message !== "Unauthorized") setMessage(error.message || "Dashboard refresh failed", true);
    } finally {
      state.busy = false;
    }
  }

  async function authenticate(token) {
    state.token = token.trim();
    if (!state.token) throw new Error("Enter the admin token.");
    await api("/api/admin/session");
    sessionStorage.setItem("drawattack_admin_token", state.token);
    showDashboard();
    await loadDashboard();
  }

  $("login-form").addEventListener("submit", async (event) => {
    event.preventDefault();
    loginMessage.textContent = "Checking token…";
    try {
      await authenticate($("token").value);
    } catch (error) {
      showLogin(error.message || "Authentication failed.");
    }
  });

  $("refresh").addEventListener("click", () => loadDashboard());
  $("range").addEventListener("change", () => loadDashboard());
  $("submission-filter").addEventListener("change", () => loadDashboard());
  $("logout").addEventListener("click", () => showLogin("Dashboard locked."));

  document.addEventListener("click", async (event) => {
    const button = event.target.closest("button[data-action]");
    if (!button || button.disabled) return;
    const action = button.dataset.action;
    const id = button.dataset.id;
    if (!id) return;
    if (action === "reject" && !confirm("Reject this server submission?")) return;
    if (action === "remove-server" && !confirm("Remove this server from the public directory?")) return;
    button.disabled = true;
    try {
      if (action === "remove-server") {
        await api(`/api/admin/servers/${encodeURIComponent(id)}`, { method: "DELETE" });
        setMessage("Server removed from the public directory.");
      } else {
        await api(`/api/admin/submissions/${encodeURIComponent(id)}/${action}`, { method: "POST" });
        setMessage(`Submission ${action === "approve" ? "approved" : "rejected"}.`);
      }
      await loadDashboard(true);
    } catch (error) {
      setMessage(error.message || "Action failed.", true);
      button.disabled = false;
    }
  });

  const existingToken = sessionStorage.getItem("drawattack_admin_token");
  if (existingToken) {
    authenticate(existingToken).catch((error) => showLogin(error.message || "Please sign in again."));
  }
})();
