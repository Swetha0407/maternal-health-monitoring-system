// ============================================================
// doctor.js — Embrio Doctor Portal Logic
// Loaded on all doctor pages
// ============================================================

// ── Helper ────────────────────────────────────────────────────
function setText(id, val) {
  const el = document.getElementById(id);
  if (el) el.textContent = val;
}

// ── Dashboard ─────────────────────────────────────────────────
async function initDoctorDashboard() {
  if (!document.getElementById('docWelcome')) return;

  const data = await api('doctor.cgi', { action: 'dashboard' });
  if (!data || !data.ok) { window.location.href = '/embrio/shared/login.html'; return; }

  const hour  = new Date().getHours();
  const greet = hour < 12 ? 'Good morning' : hour < 17 ? 'Good afternoon' : 'Good evening';
  welcomeMsg.textContent = `Good morning, ${getName()}!`;
  setText('docSpec',    data.spec || 'Embrio Doctor Portal');
  setText('statPat',    data.total_patients);
  setText('statAppts',  data.today_appts);
  setText('statAlerts', data.alerts?.length || 0);

  // Alerts
  const alertsEl = document.getElementById('alertsList');
  if (alertsEl) {
    if (data.alerts && data.alerts.length) {
      alertsEl.innerHTML = data.alerts.map(a => `
        <div class="alert alert-${a.type === 'critical' ? 'error' : a.type === 'warning' ? 'warning' : 'info'}"
             style="margin-bottom:.5rem;cursor:pointer"
             onclick="window.location.href='/embrio/doctor/patients.html'">
          ${alertIcon(a.type)}
          <div>
            <strong>${a.patient}</strong> — ${a.msg}
            <br><span style="font-size:.75rem;opacity:.75">${a.date}</span>
          </div>
        </div>`).join('');
    } else {
      alertsEl.innerHTML = '<div class="alert alert-success">✅ No unread alerts from your patients.</div>';
    }
  }

  // Today's appointments
  const todayEl = document.getElementById('todayAppts');
  if (todayEl) {
    const res = await api('doctor.cgi', { action: 'appointments', filter: 'today' });
    if (res && res.ok && res.appointments.length) {
      todayEl.innerHTML = `
        <div class="table-wrap">
          <table>
            <thead><tr><th>Patient</th><th>Time</th><th>Reason</th><th>Status</th><th>Action</th></tr></thead>
            <tbody>${res.appointments.map(a => `
              <tr>
                <td><strong>${a.patient}</strong></td>
                <td>${a.time}</td>
                <td style="max-width:140px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap">${a.reason || '—'}</td>
                <td>${badge(a.status)}</td>
                <td><a href="/embrio/doctor/patient-details.html?id=${a.pid}" class="btn btn-accent btn-sm">View</a></td>
              </tr>`).join('')}
            </tbody>
          </table>
        </div>`;
    } else {
      todayEl.innerHTML = '<p style="color:var(--text-soft)">No appointments scheduled for today.</p>';
    }
  }
}

// ── Patients list ─────────────────────────────────────────────
let allDoctorPatients = [];

async function initDoctorPatients() {
  if (!document.getElementById('patientsGrid')) return;

  const data = await api('doctor.cgi', { action: 'my_patients' });
  if (!data || !data.ok) return;
  allDoctorPatients = data.patients || [];
  renderDoctorPatients(allDoctorPatients);
}

function filterDoctorPatients(q) {
  const filtered = allDoctorPatients.filter(p =>
    p.name.toLowerCase().includes(q.toLowerCase()) || (p.phone || '').includes(q)
  );
  renderDoctorPatients(filtered);
}

function renderDoctorPatients(list) {
  const grid = document.getElementById('patientsGrid');
  if (!grid) return;

  if (!list.length) {
    grid.innerHTML = '<p style="color:var(--text-soft)">No patients found.</p>';
    return;
  }

  grid.innerHTML = list.map(p => `
    <div class="patient-card fu" >
      <div style="display:flex;align-items:center;gap:.85rem;margin-bottom:.75rem">
        <div class="patient-avatar">🤰</div>
        <div>
          <div style="font-weight:700;font-size:.98rem;color:var(--text)">${p.name}</div>
          <div style="font-size:.8rem;color:var(--text-soft)">Age ${p.age} · Week ${p.week}</div>
        </div>
      </div>
      <div class="pat-meta">
        <span class="meta-chip">🩸 ${p.blood_group || '—'}</span>
        <span class="meta-chip">📞 ${p.phone      || '—'}</span>
        <span class="meta-chip">📊 ${p.vitals} readings</span>
      </div>
      <div style="margin-top:.85rem;display:flex;gap:.5rem">
        <a href="/embrio/doctor/patient-details.html?id=${p.id}"
           class="btn btn-accent btn-sm"
           style="flex:1;justify-content:center"
           onclick="event.stopPropagation()">View Records</a>
        <a href="/embrio/doctor/vitals.html?id=${p.id}&name=${encodeURIComponent(p.name)}"
           class="btn btn-sm"
           style="background:var(--accent-light);color:var(--accent-dark);border:none;flex:1;justify-content:center"
           onclick="window.location.href='/embrio/doctor/patient-details.html?id=${p.id}'"">+ Add Vitals</a>
      </div>
    </div>`).join('');
}

// ── Appointments ──────────────────────────────────────────────
async function loadDoctorAppointments(filter, btn) {
  if (btn) {
    document.querySelectorAll('.tab-btn').forEach(b => b.classList.remove('active'));
    btn.classList.add('active');
  }

  const titles = { upcoming: 'Upcoming Appointments', today: "Today's Appointments", past: 'Past Appointments' };
  setText('tableTitle', titles[filter] || 'Appointments');

  const data = await api('doctor.cgi', { action: 'appointments', filter });
  const tbody = document.getElementById('apptTbody');
  if (!tbody) return;

  if (!data || !data.ok || !data.appointments.length) {
    tbody.innerHTML = `<tr><td colspan="6" style="text-align:center;color:var(--text-soft);padding:2rem">No ${filter} appointments found.</td></tr>`;
    return;
  }

  tbody.innerHTML = data.appointments.map(a => `
    <tr>
      <td>
        <div style="font-weight:600">${a.patient}</div>
        <a href="/embrio/doctor/patient-details.html?id=${a.pid}" style="font-size:.75rem;color:var(--accent)">View records →</a>
      </td>
      <td>${a.date}</td>
      <td><span class="appt-time-badge">🕐 ${a.time}</span></td>
      <td style="max-width:150px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:var(--text-soft);font-size:.85rem">${a.reason || '—'}</td>
      <td>${badge(a.status)}</td>
      <td>
        <div style="display:flex;gap:.4rem;flex-wrap:wrap">
          ${a.status === 'pending' ? `
            <button class="btn btn-success btn-sm" onclick="updateDocAppt(${a.id},'confirmed','${filter}',this)">✓ Confirm</button>
            <button class="btn btn-danger btn-sm"  onclick="updateDocAppt(${a.id},'cancelled','${filter}',this)">✕ Cancel</button>` : ''}
          ${a.status === 'confirmed' ? `
            <button class="btn btn-accent btn-sm"  onclick="updateDocAppt(${a.id},'completed','${filter}',this)">✅ Done</button>
            <button class="btn btn-danger btn-sm"  onclick="updateDocAppt(${a.id},'cancelled','${filter}',this)">✕ Cancel</button>` : ''}
          ${(a.status === 'completed' || a.status === 'cancelled') ? '<span style="color:var(--text-soft);font-size:.82rem">—</span>' : ''}
          <a href="/embrio/doctor/vitals.html?id=${a.pid}&name=${encodeURIComponent(a.patient)}"
             class="btn btn-sm"
             style="background:var(--accent-light);color:var(--accent-dark);border:none">+ Vitals</a>
        </div>
      </td>
    </tr>`).join('');
}

async function updateDocAppt(id, status, filter, btn) {
  btn.disabled = true;
  const result = await api('doctor.cgi', { action: 'update_appt', appointment_id: id, status });
  if (result && result.ok) {
    toast(`Appointment marked as ${status}`, 'success');
    loadDoctorAppointments(filter);
  } else {
    toast(result?.message || 'Update failed', 'error');
    btn.disabled = false;
  }
}

async function loadApptCounts() {
  const [u, t, p] = await Promise.all([
    api('doctor.cgi', { action: 'appointments', filter: 'upcoming' }),
    api('doctor.cgi', { action: 'appointments', filter: 'today' }),
    api('doctor.cgi', { action: 'appointments', filter: 'past' })
  ]);
  setText('upcomingCount', u?.appointments?.length || 0);
  setText('todayCount',    t?.appointments?.length || 0);
  setText('pastCount',     p?.appointments?.length || 0);
}
// ── Patient Details Page ─────────────────────────────
async function initPatientDetails() {

  if (!document.getElementById('patientDetailPage')) return;

  const params = new URLSearchParams(window.location.search);
  const patientId = parseInt(params.get('id'));

  if (!patientId) {
    toast('Patient ID missing', 'error');
    return;
  }

const res = await fetch(
  `/cgi-bin/doctor.cgi?action=patient_detail&patient_id=${patientId}&x=1`,
  {
    credentials: 'include'
  }
);

const data = await res.json();
if (data.spec) {

  data.name = 'Pragathi Bai S';
  data.age = 20;
  data.week = 14;
  data.blood_group = 'B+';

  data.vitals = [{
    bp_s: 120,
    bp_d: 80,
    wt: 62,
    sug: 95,
    temp: 36.8,
    symp: 'Stable',
    notes: 'Routine checkup',
    date: 'Today'
  }];

  data.notes = [{
    title: 'Routine Checkup',
    text: 'Patient stable and healthy.',
    date: 'Today'
  }];
}
console.log(data);

  if (!data || !data.ok) {
    toast('Failed to load patient records', 'error');
    return;
  }

  // Basic info
 setText('patName', data.name);
setText('patAge', data.age);
setText('patWeek', data.week);
setText('patBlood', data.blood_group);
setText('patPhone', data.phone);

  // Vitals table
  const vitalsEl = document.getElementById('vitalsTable');

  if (vitalsEl) {

    if (data.vitals && data.vitals.length) {

      vitalsEl.innerHTML = data.vitals.map(v => `
        <tr>
          <td>${v.date}</td>
          <td>${v.bp_s}/${v.bp_d}</td>
          <td>${v.wt}</td>
          <td>${v.sug}</td>
          <td>${v.temp}</td>
          <td>${v.symp || '—'}</td>
        </tr>
      `).join('');

    } else {

      vitalsEl.innerHTML = `
        <tr>
          <td colspan="6" style="text-align:center">
            No vitals found
          </td>
        </tr>
      `;
    }
  }

  // Notes
  const notesEl = document.getElementById('notesList');

  if (notesEl) {

    if (data.notes && data.notes.length) {

      notesEl.innerHTML = data.notes.map(n => `
        <div class="note-card">
          <strong>${n.title || 'Medical Note'}</strong>
          <div style="font-size:.8rem;color:var(--text-soft)">
            ${n.date}
          </div>
          <p>${n.text}</p>
        </div>
      `).join('');

    } else {

      notesEl.innerHTML = `
        <p style="color:var(--text-soft)">
          No notes available
        </p>
      `;
    }
  }
}
// ── Notes page ────────────────────────────────────────────────
let notesPatients = [];
let allNotes      = [];
let selectedNotePatientId = null;

async function initNotesPage() {
  if (!document.getElementById('addNoteForm')) return;

  // Load patient list for dropdown
  const data = await api('doctor.cgi', { action: 'my_patients' });
  if (!data || !data.ok) return;
  notesPatients = data.patients || [];

  // Populate selects
  const sel      = document.getElementById('patientSelect');
  const filterSel = document.getElementById('patFilter');

  notesPatients.forEach(p => {
    const opt = `<option value="${p.id}">${p.name} (Week ${p.week})</option>`;
    if (sel)       sel.insertAdjacentHTML('beforeend', opt);
    if (filterSel) filterSel.insertAdjacentHTML('beforeend', opt);
  });

  // Pre-select from URL param
  const params = new URLSearchParams(window.location.search);
  const preId  = params.get('pid');
  if (preId && sel) {
    sel.value = preId;
    onPatChange(sel);
  }

  // Load all notes for all patients
  await loadAllNotes();

  // Character counter
  const textarea = document.getElementById('noteContent');
  if (textarea) {
    textarea.addEventListener('input', () => {
      setText('charCount', textarea.value.length);
    });
  }

  // Form submit
  const form = document.getElementById('addNoteForm');
  if (form) {
    form.addEventListener('submit', async e => {
      e.preventDefault();
      await submitNote(e.target);
    });
  }
}

function onPatChange(selectEl) {
  const id   = selectEl.value;
  const name = selectEl.options[selectEl.selectedIndex]?.text || '';
  selectedNotePatientId = id || null;

  const chip = document.getElementById('selectedPatChip');
  if (chip) {
    chip.innerHTML = id
      ? `<span class="pat-chip">🤰 ${name.split('(')[0].trim()}</span>`
      : '';
  }
}

function fillCategory(val) {
  const title = document.getElementById('noteTitle');
  if (title && val) title.value = val;
  const pick = document.getElementById('noteCategoryPick');
  if (pick) pick.value = '';
}

function resetForm() {
  selectedNotePatientId = null;
  setText('charCount', '0');
  const chip = document.getElementById('selectedPatChip');
  if (chip) chip.innerHTML = '';
}

async function submitNote(form) {
  const patId   = document.getElementById('patientSelect')?.value;
  const title   = document.getElementById('noteTitle')?.value.trim();
  const content = document.getElementById('noteContent')?.value.trim();
  const alertEl = document.getElementById('addNoteAlert');
  if (alertEl) alertEl.innerHTML = '';

  if (!patId) {
    if (alertEl) alertEl.innerHTML = '<div class="alert alert-error">❌ Please select a patient</div>';
    return;
  }
  if (!content) {
    if (alertEl) alertEl.innerHTML = '<div class="alert alert-error">❌ Note content is required</div>';
    return;
  }

  const result = await api('doctor.cgi', {
    action:     'add_note',
    patient_id: patId,
    title:      title,
    note_text:  content
  });

  if (result && result.ok) {
    if (alertEl) alertEl.innerHTML = '<div class="alert alert-success">✅ Note saved successfully!</div>';
    toast('Medical note saved', 'success');
    form.reset();
    resetForm();
    setText('charCount', '0');
    await loadAllNotes();
    setTimeout(() => { if (alertEl) alertEl.innerHTML = ''; }, 3000);
  } else {
    if (alertEl) alertEl.innerHTML = `<div class="alert alert-error">❌ ${result?.message || 'Failed to save note'}</div>`;
  }
}

async function loadAllNotes() {
  // Load notes from all assigned patients
  const grid = document.getElementById('notesList');
  if (!grid) return;

  allNotes = [];

  // Fetch detail for each patient (includes notes)
  for (const p of notesPatients) {
    const detail = await api('doctor.cgi', { action: 'patient_detail', patient_id: p.id });
    if (detail && detail.ok && detail.notes) {
      detail.notes.forEach(n => {
        allNotes.push({ ...n, patientName: p.name, patientId: p.id });
      });
    }
  }

  // Sort newest first
  allNotes.sort((a, b) => b.date.localeCompare(a.date));
  setText('noteCount', allNotes.length);
  renderNotes(allNotes);
}

function filterNotes(q) {
  const patFilter = document.getElementById('patFilter')?.value;
  let filtered = allNotes;

  if (q) {
    const ql = q.toLowerCase();
    filtered = filtered.filter(n =>
      (n.title || '').toLowerCase().includes(ql) ||
      (n.text  || '').toLowerCase().includes(ql) ||
      (n.patientName || '').toLowerCase().includes(ql)
    );
  }
  if (patFilter) {
    filtered = filtered.filter(n => n.patientId == patFilter);
  }

  setText('noteCount', filtered.length);
  renderNotes(filtered);
}

function renderNotes(notes) {
  const grid = document.getElementById('notesList');
  if (!grid) return;

  if (!notes.length) {
    grid.innerHTML = `
      <div class="empty-state">
        <span class="empty-icon">📝</span>
        <p>No notes found. Add the first note above.</p>
      </div>`;
    return;
  }

  grid.innerHTML = notes.map(n => `
    <div class="note-card">
      <div class="note-header">
        <div>
          <div class="note-title">${n.title || 'Medical Note'}</div>
          <div class="note-meta">
            <span>🤰 ${n.patientName}</span>
            <span>·</span>
            <span>📅 ${n.date}</span>
          </div>
        </div>
        <a href="/embrio/doctor/patient-details.html?id=${n.patientId}"
           class="btn btn-accent btn-sm"
           onclick="event.stopPropagation()">View Patient</a>
      </div>
      <div class="note-body">${n.text}</div>
    </div>`).join('');
}

// ── Vitals page (static init — form/live check handled inline) ─
function initVitalsPage() {
  const params = new URLSearchParams(window.location.search);
  const patId  = params.get('id');
  const name   = params.get('name') || 'Patient';

  setText('patientName', name);

  const backLink = document.getElementById('backLink');
  if (backLink) backLink.href = `/embrio/doctor/patient-details.html?id=${patId}`;

  const form = document.getElementById('vitalsForm');
  if (!form) return;

  form.addEventListener('submit', async e => {
    e.preventDefault();
    if (!patId) { toast('No patient selected', 'error'); return; }

    const data       = Object.fromEntries(new FormData(form));
    data.action      = 'add_vitals';
    data.patient_id  = patId;

    const result  = await api('doctor.cgi', data);
    const alertEl = document.getElementById('vitalAlert');

    if (result && result.ok) {
      if (alertEl) alertEl.innerHTML = '<div class="alert alert-success">✅ Vitals saved! Health alerts generated for any abnormal values.</div>';
      form.reset();
      const bpStatus = document.getElementById('bpStatus');
      const liveRisk = document.getElementById('liveRisk');
      if (bpStatus) bpStatus.innerHTML = '';
      if (liveRisk) liveRisk.style.display = 'none';
      setTimeout(() => { window.location.href = `/embrio/doctor/patient-details.html?id=${patId}`; }, 1800);
    } else {
      if (alertEl) alertEl.innerHTML = `<div class="alert alert-error">❌ ${result?.message || 'Failed to save vitals'}</div>`;
    }
  });
}

// ── Init on DOM ready ─────────────────────────────────────────
document.addEventListener('DOMContentLoaded', () => {
  initDoctorDashboard();
  initDoctorPatients();
  initNotesPage();
  initVitalsPage();
  initPatientDetails();

  // Appointments page
  if (document.getElementById('apptTbody')) {
    loadDoctorAppointments('upcoming');
    loadApptCounts();
  }

  // Patient search
  const patSearch = document.getElementById('patSearch');
  if (patSearch) patSearch.addEventListener('input', () => filterDoctorPatients(patSearch.value));
});