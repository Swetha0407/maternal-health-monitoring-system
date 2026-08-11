// ============================================================
// admin.js — Embrio Admin Portal Logic
// Loaded on all admin pages
// ============================================================

// ── Helper ────────────────────────────────────────────────────
function setText(id, val) {
  const el = document.getElementById(id);
  if (el) el.textContent = val;
}

// ── Dashboard ─────────────────────────────────────────────────
async function initAdminDashboard() {
  if (!document.getElementById('statPat')) return;

  const data = await api('admin.cgi', { action: 'dashboard' });
  if (!data || !data.ok) { window.location.href = '/embrio/shared/login.html'; return; }

  setText('statPat',        data.total_patients);
  setText('statDoc',        data.total_doctors);
  setText('statAppt',       data.total_appointments);
  setText('statToday',      data.today_appts);
  setText('statUnassigned', data.unassigned);

  // Show unassigned warning banner
  if (data.unassigned > 0) {
    const banner = document.getElementById('unassignedBanner');
    const count  = document.getElementById('unassignedCount');
    if (banner) banner.style.display = 'flex';
    if (count)  count.textContent    = data.unassigned;
  }

  // Recent patients table
  const tbody = document.getElementById('recentTbody');
  if (tbody) {
    if (data.recent && data.recent.length) {
      tbody.innerHTML = data.recent.map(p => `
        <tr>
          <td><strong>${p.name}</strong></td>
          <td>${p.age}</td>
          <td>${p.week} wks</td>
          <td>${p.doctor === 'Unassigned'
            ? '<span class="badge b-warning">⚠️ Unassigned</span>'
            : `<span class="badge b-confirmed">✓ ${p.doctor}</span>`}</td>
          <td>
            <a href="assignments.html?pid=${p.id}" class="btn btn-accent btn-sm">
              ${p.doctor === 'Unassigned' ? '🔗 Assign' : '🔗 Reassign'}
            </a>
          </td>
        </tr>`).join('');
    } else {
      tbody.innerHTML = '<tr><td colspan="5" style="text-align:center;color:var(--text-soft);padding:2rem">No patients registered yet.</td></tr>';
    }
  }
}

// ── Patients page ─────────────────────────────────────────────
let adminAllPatients = [];

async function initAdminPatients() {
  if (!document.getElementById('patTbody')) return;
  await loadAdminPatients();
}

async function loadAdminPatients(search = '') {
  const data = await api('admin.cgi', { action: 'all_patients', search });
  if (!data || !data.ok) return;
  adminAllPatients = data.patients || [];

  // Stats
  setText('totalPat',      adminAllPatients.length);
  setText('activePat',     adminAllPatients.filter(p => p.active == 1).length);
  setText('assignedPat',   adminAllPatients.filter(p => p.doctor !== 'Unassigned').length);
  setText('unassignedPat', adminAllPatients.filter(p => p.doctor === 'Unassigned').length);

  applyAdminPatientFilter();
}

function filterAdminPats(q) { applyAdminPatientFilter(q); }

function applyAdminPatientFilter(q = '') {
  const statusFilter = document.getElementById('filterStatus')?.value || '';
  q = q || document.getElementById('patSearch')?.value || '';
  q = q.toLowerCase();

  let list = adminAllPatients.filter(p =>
    p.name.toLowerCase().includes(q) || (p.phone || '').includes(q)
  );
  if (statusFilter === 'assigned')   list = list.filter(p => p.doctor !== 'Unassigned');
  if (statusFilter === 'unassigned') list = list.filter(p => p.doctor === 'Unassigned');
  if (statusFilter === 'active')     list = list.filter(p => p.active == 1);
  if (statusFilter === 'inactive')   list = list.filter(p => p.active == 0);

  renderAdminPatients(list);
}

function renderAdminPatients(list) {
  const tbody = document.getElementById('patTbody');
  if (!tbody) return;

  if (!list.length) {
    tbody.innerHTML = '<tr><td colspan="10" style="text-align:center;color:var(--text-soft);padding:2rem">No patients found.</td></tr>';
    return;
  }

  tbody.innerHTML = list.map((p, i) => `
    <tr>
      <td style="color:var(--text-soft);font-size:.82rem">${i + 1}</td>
      <td><strong>${p.name}</strong></td>
      <td>${p.age}</td>
      <td>${p.blood_group || '—'}</td>
      <td><span style="font-weight:600;color:var(--brand-dark)">${p.week} wks</span></td>
      <td>${p.phone || '—'}</td>
      <td style="font-size:.8rem;color:var(--text-soft)">${p.email}</td>
      <td>${p.doctor === 'Unassigned'
        ? `<span class="badge b-warning">⚠️ Unassigned</span>
           <a href="assignments.html?pid=${p.id}" style="font-size:.75rem;color:var(--accent);display:block;margin-top:.2rem">Assign →</a>`
        : `<span class="badge b-confirmed">✓ ${p.doctor}</span>`}</td>
      <td>${p.active == 1
        ? '<span class="badge b-active">Active</span>'
        : '<span class="badge b-inactive">Inactive</span>'}</td>
      <td>
        <div style="display:flex;gap:.35rem;flex-wrap:wrap">
          <a href="assignments.html?pid=${p.id}" class="btn btn-accent btn-sm">🔗</a>
          <button class="btn btn-sm ${p.active == 1 ? 'btn-danger' : 'btn-success'}"
            onclick="adminToggleUser(${p.id}, ${p.active == 1 ? 0 : 1}, this)">
            ${p.active == 1 ? 'Deactivate' : 'Activate'}
          </button>
        </div>
      </td>
    </tr>`).join('');
}

async function adminToggleUser(userId, newActive, btn) {
  btn.disabled = true;
  const result = await api('admin.cgi', { action: 'toggle_user', user_id: userId, active: newActive });
  if (result && result.ok) {
    toast(`Account ${newActive ? 'activated' : 'deactivated'}`, 'success');
    loadAdminPatients();
  } else {
    toast('Update failed', 'error');
    btn.disabled = false;
  }
}

// ── Doctors page ──────────────────────────────────────────────
async function initAdminDoctors() {
  if (!document.getElementById('docGrid')) return;
  loadAdminDoctors();

  // Add doctor form submit
  const form = document.getElementById('addDocForm');
  if (form) {
    form.addEventListener('submit', async e => {
      e.preventDefault();
      const data   = Object.fromEntries(new FormData(form));
      data.action  = 'add_doctor';
      const alertEl = document.getElementById('addDocAlert');
      if (alertEl) alertEl.innerHTML = '';

      const result = await api('admin.cgi', data);
      if (result && result.ok) {
        if (alertEl) alertEl.innerHTML = '<div class="alert alert-success">✅ Doctor registered successfully!</div>';
        toast('Doctor added!', 'success');
        form.reset();
        loadAdminDoctors();
        setTimeout(() => { if (alertEl) alertEl.innerHTML = ''; }, 3500);
      } else {
        if (alertEl) alertEl.innerHTML = `<div class="alert alert-error">❌ ${result?.message || 'Registration failed'}</div>`;
      }
    });
  }
}

async function loadAdminDoctors() {
  const data = await api('admin.cgi', { action: 'all_doctors' });
  if (!data || !data.ok) return;
  const grid = document.getElementById('docGrid');
  if (!grid) return;

  if (!data.doctors.length) {
    grid.innerHTML = '<p style="color:var(--text-soft)">No doctors registered yet. Add the first doctor above.</p>';
    return;
  }

  grid.innerHTML = data.doctors.map(d => `
    <div class="doc-card fu">
      <div style="display:flex;align-items:center;gap:.85rem;margin-bottom:.85rem">
        <div class="doc-avatar-admin">👩‍⚕️</div>
        <div style="flex:1">
          <div style="font-weight:700;font-size:.98rem">${d.name}</div>
          <div style="font-size:.8rem;color:var(--text-soft)">${d.spec || '—'}</div>
        </div>
        ${d.active == 1
          ? '<span class="badge b-active">Active</span>'
          : '<span class="badge b-inactive">Inactive</span>'}
      </div>
      <div style="display:flex;flex-direction:column;gap:.28rem;font-size:.83rem;color:var(--text-soft);margin-bottom:.9rem">
        <div>🎓 ${d.qual  || '—'}</div>
        <div>📞 ${d.phone || '—'}</div>
        <div>📧 ${d.email}</div>
        <div>🕐 ${d.avail || '—'}</div>
        <div>👥 <strong>${d.patients}</strong> patient(s) assigned</div>
      </div>
      <div style="display:flex;gap:.45rem;flex-wrap:wrap">
        <a href="assignments.html?did=${d.id}" class="btn btn-accent btn-sm">🔗 Assign Patient</a>
        <button class="btn btn-sm ${d.active == 1 ? 'btn-danger' : 'btn-success'}"
          onclick="adminToggleUser(${d.id}, ${d.active == 1 ? 0 : 1}, this)">
          ${d.active == 1 ? 'Deactivate' : 'Activate'}
        </button>
      </div>
    </div>`).join('');
}

function toggleAddDoctorForm() {
  const panel = document.getElementById('addDoctorPanel');
  if (!panel) return;
  panel.classList.toggle('hidden');
  if (!panel.classList.contains('hidden')) panel.scrollIntoView({ behavior: 'smooth' });
}

// ── Assignments page ──────────────────────────────────────────
let assignAllPatients = [];
let assignAllDoctors  = [];
let pickedPatId  = null;
let pickedDocId  = null;
let assignCurrentTab = 'assigned';

async function initAdminAssignments() {
  if (!document.getElementById('patPickList')) return;
  await loadAssignmentData();

  // Pre-select from URL param
  const params   = new URLSearchParams(window.location.search);
  const prePatId = params.get('pid');
  const preDocId = params.get('did');

  if (prePatId) {
    const pat = assignAllPatients.find(p => p.id == prePatId);
    if (pat) pickAssignPat(pat.id, pat.name, pat.doctor);
  }
  if (preDocId) {
    const doc = assignAllDoctors.find(d => d.id == preDocId);
    if (doc) pickAssignDoc(doc.id, doc.name, doc.spec);
  }
}

async function loadAssignmentData() {
  const [pd, dd] = await Promise.all([
    api('admin.cgi', { action: 'all_patients' }),
    api('admin.cgi', { action: 'all_doctors' })
  ]);
  assignAllPatients = pd?.patients || [];
  assignAllDoctors  = dd?.doctors  || [];

  renderAssignPatPick(assignAllPatients);
  renderAssignDocPick(assignAllDoctors);
  renderAssignmentTable();

  const assigned   = assignAllPatients.filter(p => p.doctor !== 'Unassigned').length;
  const unassigned = assignAllPatients.filter(p => p.doctor === 'Unassigned').length;
  setText('assignedCount',   `${assigned} assigned`);
  setText('unassignedCount', `${unassigned} unassigned`);
}

// Patient picker
function filterAssignPatPick(q) {
  renderAssignPatPick(assignAllPatients.filter(p => p.name.toLowerCase().includes(q.toLowerCase())));
}
function filterAssignDocPick(q) {
  renderAssignDocPick(assignAllDoctors.filter(d => d.name.toLowerCase().includes(q.toLowerCase())));
}

function renderAssignPatPick(list) {
  const el = document.getElementById('patPickList');
  if (!el) return;
  if (!list.length) { el.innerHTML = '<p style="color:var(--text-soft);padding:.5rem;font-size:.85rem">No patients found.</p>'; return; }

  el.innerHTML = list.map(p => `
    <div class="patient-select-item ${pickedPatId === p.id ? 'active' : ''}"
         onclick="pickAssignPat(${p.id},'${p.name.replace(/'/g,"\\'")}','${p.doctor}')">
      <div class="${p.doctor === 'Unassigned' ? 'unassigned-dot' : 'assigned-dot'}"></div>
      <div style="flex:1">
        <div style="font-weight:600;font-size:.88rem">${p.name}</div>
        <div style="font-size:.75rem;color:var(--text-soft)">
          Week ${p.week} ·
          ${p.doctor === 'Unassigned'
            ? '<span style="color:#d68910">Unassigned</span>'
            : `<span style="color:#1e8449">${p.doctor}</span>`}
        </div>
      </div>
    </div>`).join('');
}

function renderAssignDocPick(list) {
  const el = document.getElementById('docPickList');
  if (!el) return;
  if (!list.length) { el.innerHTML = '<p style="color:var(--text-soft);padding:.5rem;font-size:.85rem">No doctors found.</p>'; return; }

  el.innerHTML = list.map(d => `
    <div class="doctor-option ${pickedDocId === d.id ? 'active' : ''}"
         onclick="pickAssignDoc(${d.id},'${d.name.replace(/'/g,"\\'")}','${d.spec || ''}')">
      <div style="width:34px;height:34px;border-radius:50%;background:var(--accent-light);display:flex;align-items:center;justify-content:center;font-size:1rem;flex-shrink:0">👩‍⚕️</div>
      <div>
        <div style="font-weight:600;font-size:.88rem">${d.name}</div>
        <div style="font-size:.75rem;color:var(--text-soft)">${d.spec || '—'} · ${d.patients} patient(s)</div>
      </div>
    </div>`).join('');
}

function pickAssignPat(id, name, currentDoc) {
  pickedPatId = id;
  setText('selectedPatInfo', `✓ Selected: ${name} (current: ${currentDoc})`);
  checkAssignBtnState();
  renderAssignPatPick(assignAllPatients);
}

function pickAssignDoc(id, name, spec) {
  pickedDocId = id;
  setText('selectedDocInfo', `✓ Selected: ${name}${spec ? ` (${spec})` : ''}`);
  checkAssignBtnState();
  renderAssignDocPick(assignAllDoctors);
}

function checkAssignBtnState() {
  const btn = document.getElementById('assignBtn');
  if (btn) btn.disabled = !(pickedPatId && pickedDocId);
}

async function doAssign() {
  if (!pickedPatId || !pickedDocId) return;
  const result  = await api('admin.cgi', { action: 'assign_doctor', doctor_id: pickedDocId, patient_id: pickedPatId });
  const alertEl = document.getElementById('assignAlert');
  if (alertEl) alertEl.innerHTML = '';

  if (result && result.ok) {
    if (alertEl) alertEl.innerHTML = '<div class="alert alert-success">✅ Doctor assigned successfully! The patient has been notified.</div>';
    toast('Assignment saved!', 'success');

    // Reset picks
    pickedPatId = null; pickedDocId = null;
    setText('selectedPatInfo', '');
    setText('selectedDocInfo', '');
    checkAssignBtnState();

    await loadAssignmentData();
    setTimeout(() => { if (alertEl) alertEl.innerHTML = ''; }, 4000);
  } else {
    if (alertEl) alertEl.innerHTML = `<div class="alert alert-error">❌ ${result?.message || 'Assignment failed'}</div>`;
  }
}

function showAssignTab(tab, btn) {
  assignCurrentTab = tab;
  document.querySelectorAll('.tab-btn').forEach(b => b.classList.remove('active'));
  if (btn) btn.classList.add('active');
  renderAssignmentTable();
}

function renderAssignmentTable() {
  let list = assignAllPatients;
  if (assignCurrentTab === 'assigned')   list = assignAllPatients.filter(p => p.doctor !== 'Unassigned');
  if (assignCurrentTab === 'unassigned') list = assignAllPatients.filter(p => p.doctor === 'Unassigned');

  const tbody = document.getElementById('assignTbody');
  if (!tbody) return;

  if (!list.length) {
    tbody.innerHTML = `<tr><td colspan="6" style="text-align:center;color:var(--text-soft);padding:2rem">No ${assignCurrentTab} patients found.</td></tr>`;
    return;
  }

  tbody.innerHTML = list.map(p => {
    const doc = assignAllDoctors.find(d => d.name === p.doctor);
    return `<tr>
      <td><strong>${p.name}</strong></td>
      <td>${p.age}</td>
      <td>${p.week} wks</td>
      <td>${p.doctor === 'Unassigned'
        ? '<span class="badge b-warning">⚠️ Unassigned</span>'
        : `<span class="badge b-confirmed">✓ ${p.doctor}</span>`}</td>
      <td style="font-size:.82rem;color:var(--text-soft)">${doc?.spec || '—'}</td>
      <td>
        <button class="btn btn-accent btn-sm"
          onclick="adminQuickSelect(${p.id},'${p.name.replace(/'/g,"\\'")}','${p.doctor}')">
          🔗 ${p.doctor === 'Unassigned' ? 'Assign' : 'Reassign'}
        </button>
      </td>
    </tr>`;
  }).join('');
}

function adminQuickSelect(pid, pname, currentDoc) {
  pickAssignPat(pid, pname, currentDoc);
  document.querySelector('.assign-card')?.scrollIntoView({ behavior: 'smooth' });
  renderAssignPatPick(assignAllPatients);
}

// ── All appointments (admin view) ─────────────────────────────
async function loadAdminAppointments() {
  const el = document.getElementById('adminApptTbody');
  if (!el) return;

  const data = await api('admin.cgi', { action: 'all_appointments' });
  if (!data || !data.ok || !data.appointments.length) {
    el.innerHTML = '<tr><td colspan="6" style="text-align:center;color:var(--text-soft);padding:2rem">No appointments found.</td></tr>';
    return;
  }

  el.innerHTML = data.appointments.map(a => `
    <tr>
      <td><strong>${a.patient}</strong></td>
      <td>${a.doctor}</td>
      <td>${a.date}</td>
      <td>${a.time}</td>
      <td>${badge(a.status)}</td>
    </tr>`).join('');
}

// ── Init on DOM ready ─────────────────────────────────────────
document.addEventListener('DOMContentLoaded', () => {
  initAdminDashboard();
  initAdminPatients();
  initAdminDoctors();
  initAdminAssignments();
  loadAdminAppointments();

  // Search & filter listeners
  const patSearch = document.getElementById('patSearch');
  if (patSearch) patSearch.addEventListener('input', () => filterAdminPats(patSearch.value));

  const filterStatus = document.getElementById('filterStatus');
  if (filterStatus) filterStatus.addEventListener('change', () => applyAdminPatientFilter());

  // Assignment search listeners
  const patPickSearch = document.getElementById('patPickSearch');
  if (patPickSearch) patPickSearch.addEventListener('input', () => filterAssignPatPick(patPickSearch.value));

  const docPickSearch = document.getElementById('docPickSearch');
  if (docPickSearch) docPickSearch.addEventListener('input', () => filterAssignDocPick(docPickSearch.value));

  // Doctor form hash trigger
  if (window.location.hash === '#add') toggleAddDoctorForm();
});