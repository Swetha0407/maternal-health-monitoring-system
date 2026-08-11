const API = '/cgi-bin';

// ── Loader ───────────────────────────────────────────────────
function showLoader() {
  if (document.getElementById('globalLoader')) return;
  const d = document.createElement('div');
  d.id = 'globalLoader';
  d.className = 'loader-overlay';
  d.innerHTML = '<div class="loader-ring"></div>';
  document.body.appendChild(d);
}
function hideLoader() {
  const el = document.getElementById('globalLoader');
  if (el) el.remove();
}

// ── Toast ─────────────────────────────────────────────────────
function toast(msg, type = 'info', duration = 4000) {
  let wrap = document.querySelector('.toast-wrap');
  if (!wrap) {
    wrap = document.createElement('div');
    wrap.className = 'toast-wrap';
    document.body.appendChild(wrap);
  }
  const icons = { success: '✅', error: '❌', warning: '⚠️', info: 'ℹ️' };
  const t = document.createElement('div');
  t.className = `toast ${type}`;
  t.innerHTML = `<span>${icons[type] || 'ℹ️'}</span><span>${msg}</span>`;
  wrap.appendChild(t);
  setTimeout(() => {
    t.style.animation = 'toastIn .3s ease reverse';
    setTimeout(() => t.remove(), 280);
  }, duration);
}

// ── API call ─────────────────────────────────────────────────
async function api(endpoint, data = {}, method = 'POST') {
  showLoader();
  try {
    const body = new URLSearchParams(data).toString();
    const res = await fetch(`${API}/${endpoint}`, {
      method,
      headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
      body: method === 'POST' ? body : undefined,
      credentials: 'include'
    });
    if (!res.ok) {
  hideLoader();

  return {
    ok: false,
    message: 'Server error'
  };
}
    let json;

try {
  json = await res.json();
} catch (e) {
  hideLoader();

  toast('Server returned invalid response', 'error');

  console.error('Invalid JSON:', e);

  return {
    ok: false,
    message: 'Invalid server response'
  };
}
    // Auto redirect if unauthorized
    if (json.auth === false) {
      window.location.href = '/embrio/shared/login.html';
      return null;
    }
    return json;
  } catch (e) {
    toast('Network error. Please check your connection.', 'error');
    return { ok: false, message: 'Network error' };
  } finally {
    hideLoader();
  }
}

// ── Form helpers ─────────────────────────────────────────────
function clearErrors(form) {
  form.querySelectorAll('.form-error').forEach(el => el.classList.remove('show'));
  form.querySelectorAll('.input-error').forEach(el => el.classList.remove('input-error'));
}
function fieldError(input, msg) {
  input.classList.add('input-error');
  const e = input.closest('.form-group')?.querySelector('.form-error');
  if (e) { e.textContent = msg; e.classList.add('show'); }
}
function isValidEmail(e) { return /^[^\s@]+@[^\s@]+\.[^\s@]+$/.test(e); }
function isValidPhone(p) { return /^\d{10,15}$/.test(p.replace(/\s/g, '')); }

// ── Session helpers ──────────────────────────────────────────
function saveSession(data) {
  sessionStorage.setItem('embrio_role',   data.role);
  sessionStorage.setItem('embrio_name',   data.name);
  sessionStorage.setItem('embrio_ref_id', data.ref_id);
}
function getRole()   { return sessionStorage.getItem('embrio_role'); }
function getName()   { return sessionStorage.getItem('embrio_name'); }
function getRefId()  { return sessionStorage.getItem('embrio_ref_id'); }

function clearSession() {
  sessionStorage.removeItem('embrio_role');
  sessionStorage.removeItem('embrio_name');
  sessionStorage.removeItem('embrio_ref_id');
}

async function logout() {
  await api('auth.cgi', { action: 'logout' });
  clearSession();
  window.location.href = '/embrio/shared/login.html';
}

// ── Sidebar user info ────────────────────────────────────────
function setSidebarUser() {
  const name = getName();
  const role = getRole();
  document.querySelectorAll('.sidebar-user-name').forEach(el => el.textContent = name || '');
  document.querySelectorAll('.sidebar-role-tag').forEach(el => {
    el.textContent = role ? role.charAt(0).toUpperCase() + role.slice(1) + ' Portal' : '';
  });
}

// ── Active nav highlight ─────────────────────────────────────
function highlightNav() {
  const page = window.location.pathname.split('/').pop();
  document.querySelectorAll('.sidebar-nav a').forEach(a => {
    const href = a.getAttribute('href') || '';
    if (href.includes(page)) a.classList.add('active');
    else a.classList.remove('active');
  });
  // Mobile nav
  document.querySelectorAll('.mob-nav-inner a').forEach(a => {
    const href = a.getAttribute('href') || '';
    if (href.includes(page)) a.classList.add('active');
  });
}

// ── Health status color ──────────────────────────────────────
function vitalClass(val, low, warnLow, warnHigh, high) {
  if (val <= 0) return '';
  if (val > high || val < low) return 'v-bad';
  if (val > warnHigh || val < warnLow) return 'v-warn';
  return 'v-ok';
}

// ── Badge HTML ───────────────────────────────────────────────
function badge(status) {
  const map = {
    pending:   'b-pending',
    confirmed: 'b-confirmed',
    cancelled: 'b-cancelled',
    completed: 'b-completed',
    warning:   'b-warning',
    critical:  'b-critical',
    info:      'b-info',
  };
  return `<span class="badge ${map[status] || 'b-info'}">${status}</span>`;
}

// ── Alert icon ───────────────────────────────────────────────
function alertIcon(type) {
  return type === 'critical' ? '🚨' : type === 'warning' ? '⚠️' : 'ℹ️';
}

// ── Date min setter ──────────────────────────────────────────
function setDateMin(id, offset = 0) {
  const el = document.getElementById(id);
  if (!el) return;
  const d = new Date();
  d.setDate(d.getDate() + offset);
  el.min = d.toISOString().split('T')[0];
}

// ── Chart helper ─────────────────────────────────────────────
function makeLineChart(canvasId, labels, datasets) {
  const el = document.getElementById(canvasId);
  if (!el) return;

  if (el._chart) el._chart.destroy();

  el._chart = new Chart(el.getContext('2d'), {
    type: 'line',
    data: {
      labels,
      datasets
    },
    options: {
      responsive: true,
      maintainAspectRatio: false,

      plugins: {
        legend: {
          display: false
        }
      },

      scales: {
        y: {
          beginAtZero: false,
          grid: { color: 'rgba(0,0,0,.05)' }
        },
        x: {
          grid: { display: false }
        }
      },

      elements: {
        point: {
          radius: 3,
          hoverRadius: 5
        }
      }
    }
  });
}

// ── Pregnancy trimester label ────────────────────────────────
function trimesterLabel(week) {
  if (week <= 0)  return 'Not started';
  if (week <= 13) return 'First Trimester';
  if (week <= 26) return 'Second Trimester';
  if (week <= 40) return 'Third Trimester';
  return 'Full Term';
}

// ── Print / download report ──────────────────────────────────
function printReport(name, week, bloodGroup, records) {
  const rows = (records || []).slice(0, 20).map(r =>
    `<tr><td>${r.date}</td><td>${r.bp_s}/${r.bp_d}</td><td>${r.wt}</td><td>${r.sug}</td><td>${r.temp}</td><td>${r.symp || '—'}</td></tr>`
  ).join('');
  const win = window.open('', '_blank');
  win.document.write(`<!DOCTYPE html><html><head><title>Health Report — ${name}</title>
  <style>
    body{font-family:serif;padding:2rem;color:#2A1F25}
    h1{color:#9E3A52;font-size:1.5rem}
    .header{display:flex;justify-content:space-between;border-bottom:2px solid #C4526A;padding-bottom:1rem;margin-bottom:1.5rem}
    table{width:100%;border-collapse:collapse;margin-top:1rem;font-size:.85rem}
    th,td{border:1px solid #ddd;padding:.5rem .75rem;text-align:left}
    th{background:#F7E8ED;font-weight:700}
    .logo{font-size:1.2rem;font-weight:bold;color:#9E3A52}
    .meta{font-size:.85rem;color:#5C4A52;margin-top:.25rem}
    .footer{margin-top:2rem;font-size:.75rem;color:#8A7280;border-top:1px solid #eee;padding-top:.75rem}
  </style></head><body>
  <div class="header">
    <div><div class="logo">🌸 Embrio — Maternal Health System</div><div class="meta">Health Report</div></div>
    <div style="text-align:right">
      <div><strong>Patient:</strong> ${name}</div>
      <div><strong>Blood Group:</strong> ${bloodGroup || '—'}</div>
      <div><strong>Pregnancy Week:</strong> ${week}</div>
      <div><strong>Generated:</strong> ${new Date().toLocaleDateString('en-IN')}</div>
    </div>
  </div>
  <h2 style="font-size:1rem;margin-bottom:.5rem">Health Monitoring Records (Last 20)</h2>
  <table><thead><tr><th>Date</th><th>BP (mmHg)</th><th>Weight (kg)</th><th>Sugar (mg/dL)</th><th>Temp (°C)</th><th>Symptoms</th></tr></thead>
  <tbody>${rows || '<tr><td colspan="6">No records</td></tr>'}</tbody></table>
  <div class="footer">Generated by Embrio Maternal Health System. This report is for informational purposes only. Always consult your doctor.</div>
  <script>window.print();<\/script></body></html>`);
}

// ── Init on every page ───────────────────────────────────────
document.addEventListener('DOMContentLoaded', () => {
  setSidebarUser();
  highlightNav();
  setDateMin('apptDate', 1);

  // Logout buttons
  document.querySelectorAll('[data-logout]').forEach(btn => {
    btn.addEventListener('click', () => {
      if (confirm('Log out of Embrio?')) logout();
    });
  });
});