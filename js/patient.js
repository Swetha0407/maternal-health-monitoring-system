// ============================================================
// patient.js — Embrio Patient Portal Logic
// Loaded on all patient pages
// ============================================================

// ── Dashboard ─────────────────────────────────────────────────
async function initPatientDashboard() {
  if (!document.getElementById('welcomeMsg')) return;

  const data = await api('patient.cgi', { action: 'dashboard' });
  if (!data || !data.ok) { window.location.href = '/embrio/shared/login.html'; return; }

  // Greeting
  const hour  = new Date().getHours();
  const greet = hour < 12 ? 'Good morning' : hour < 17 ? 'Good afternoon' : 'Good evening';
  const el    = document.getElementById('welcomeMsg');
  if (el) el.textContent = `${greet}, ${data.name}! 🌸`;

  // Stats
  setText('statWeek', data.pregnancy_week || '0');
  setText('statDue',  data.due_date       || 'Not set');
  setText('statDoc',  data.doctor         || 'Not assigned');
  setText('statBG',   data.blood_group    || '—');

  // Pregnancy bar
  const pw = data.pregnancy_week || 0;
  const bar = document.getElementById('pregBar');
  if (bar) bar.style.width = Math.min((pw / 40) * 100, 100) + '%';
  setText('trimLabel',   trimesterLabel(pw));
  setText('dueDisplay',  data.due_date || 'Not set');

  // Baby info
  if (data.baby) {
    setText('babyEmoji', data.baby.emoji || '🌱');
    setText('babySize',  data.baby.size  || '—');
    setText('babyDev',   data.baby.dev   || '—');
    setText('babyTip',   '💡 ' + (data.baby.tip || ''));
  }

  // Latest vitals
  if (data.vitals) {
    setText('vBP',    data.vitals.bp     || '—');
    setText('vWt',    data.vitals.weight ? data.vitals.weight + ' kg'   : '—');
    setText('vSug',   data.vitals.sugar  ? data.vitals.sugar  + ' mg/dL': '—');
    setText('vTemp',  data.vitals.temp   ? data.vitals.temp   + '°C'    : '—');
    setText('vitalDate', 'Last recorded: ' + (data.vitals.date || '—'));
  }

  // Next appointment
  const apptEl = document.getElementById('nextApptBox');
  if (apptEl) {
    if (data.next_appt) {
      apptEl.innerHTML = `
        <strong style="color:var(--text)">${data.doctor}</strong><br>
        📅 ${data.next_appt.date}<br>
        🕐 ${data.next_appt.time}<br>
        ${badge(data.next_appt.status)}`;
    } else {
      apptEl.innerHTML = '<em style="color:var(--text-soft)">No upcoming appointments.<br>Book one with your doctor.</em>';
    }
  }

  // Alerts
  const alertsBox = document.getElementById('alertsBox');
  if (alertsBox && data.alerts && data.alerts.length) {
    alertsBox.innerHTML = data.alerts.map(a =>
      `<div class="alert alert-${a.type === 'critical' ? 'error' : a.type === 'warning' ? 'warning' : 'info'}" style="margin-bottom:.5rem">
        ${alertIcon(a.type)} ${a.msg}
      </div>`
    ).join('');
  }
}

// ── Records page ──────────────────────────────────────────────
let cachedRecords = [];
let cachedDashData = null;

async function initPatientRecords() {
  if (!document.getElementById('recTbody')) return;

  const data = await api('patient.cgi', { action: 'my_records' });
  if (!data || !data.ok) return;
  cachedRecords = data.records || [];

  // Latest vitals summary
  if (cachedRecords.length) {
    const r = cachedRecords[0];
    setText('lBP',   `${r.bp_s}/${r.bp_d}`);
    setText('lWt',   r.wt   + ' kg');
    setText('lSug',  r.sug  + ' mg/dL');
    setText('lTemp', r.temp + '°C');
  }

  renderRecordsTable(cachedRecords);
  renderHealthCharts(cachedRecords);
}

function renderRecordsTable(records) {
  const tbody = document.getElementById('recTbody');
  if (!tbody) return;

  if (!records.length) {
    tbody.innerHTML = `<tr><td colspan="7" style="text-align:center;color:var(--text-soft);padding:2.5rem">
      No health records yet. Your doctor will record your vitals at your next visit.
    </td></tr>`;
    return;
  }

  tbody.innerHTML = records.map(r => `
    <tr data-row>
      <td style="white-space:nowrap;font-size:.83rem">${r.date}</td>
      <td><strong>${r.bp_s}/${r.bp_d}</strong></td>
      <td>${r.wt}</td>
      <td>${r.sug}</td>
      <td>${r.temp}</td>
      <td style="max-width:160px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap"
          title="${r.symp}">${r.symp || '—'}</td>
      <td>${recordStatusBadge(r.bp_s, r.bp_d, r.sug, r.temp)}</td>
    </tr>`).join('');
}

function recordStatusBadge(bps, bpd, sug, temp) {
  if (bps > 160 || bpd > 110 || sug > 200 || temp > 38.5)
    return '<span class="badge b-critical">🚨 Critical</span>';
  if (bps > 140 || bpd > 90  || sug > 140 || temp > 37.5)
    return '<span class="badge b-warning">⚠️ Watch</span>';
  return '<span class="badge b-confirmed">✓ Normal</span>';
}

function renderHealthCharts(records) {
  if (!records.length) return;
  const rev    = [...records].reverse();
  const labels = rev.map(r => r.date.slice(5, 10));

  makeLineChart('bpChart', labels, [
    { label: 'Systolic',  data: rev.map(r => r.bp_s), borderColor: '#C4526A', backgroundColor: 'rgba(196,82,106,.1)',  tension: .4, fill: true },
    { label: 'Diastolic', data: rev.map(r => r.bp_d), borderColor: '#9E3A52', backgroundColor: 'rgba(158,58,82,.08)', tension: .4 }
  ]);

  makeLineChart('wtChart', labels, [
    { label: 'Weight (kg)',   data: rev.map(r => r.wt),  borderColor: '#7B4EA6', backgroundColor: 'rgba(123,78,166,.1)',  tension: .4, fill: true },
    { label: 'Sugar (mg/dL)', data: rev.map(r => r.sug), borderColor: '#f39c12', backgroundColor: 'rgba(243,156,18,.08)', tension: .4 }
  ]);
}

// Records tab switcher
async function switchRecordsTab(tab, btn) {
  document.getElementById('tabVitals')?.classList.toggle('hidden', tab !== 'vitals');
  document.getElementById('tabNotes')?.classList.toggle('hidden',  tab !== 'notes');
  document.querySelectorAll('.tab-btn').forEach(b => b.classList.remove('active'));
  btn.classList.add('active');
  if (tab === 'notes') await loadPatientNotes();
}

// Search records
function filterRecs(q) {
  document.querySelectorAll('#recTbody tr[data-row]').forEach(row => {
    row.style.display = row.textContent.toLowerCase().includes(q.toLowerCase()) ? '' : 'none';
  });
}

async function loadPatientNotes() {
  const el = document.getElementById('notesList');
  if (!el) return;
  const data = await api('patient.cgi', { action: 'my_notes' });
  if (!data || !data.ok || !data.notes.length) {
    el.innerHTML = '<p style="color:var(--text-soft);padding:1rem">No medical notes added by your doctor yet.</p>';
    return;
  }
  el.innerHTML = data.notes.map(n => `
    <div style="background:var(--brand-pale);border-radius:var(--radius-sm);padding:1.1rem;margin-bottom:.75rem;border-left:3px solid var(--brand)">
      <div style="display:flex;justify-content:space-between;align-items:flex-start;flex-wrap:wrap;gap:.3rem;margin-bottom:.45rem">
        <strong style="font-size:.92rem">${n.title || 'Medical Note'}</strong>
        <span style="font-size:.75rem;color:var(--text-soft)">👩‍⚕️ ${n.doctor} &nbsp;·&nbsp; ${n.date}</span>
      </div>
      <p style="font-size:.88rem;color:var(--text-mid);line-height:1.65;white-space:pre-wrap">${n.text}</p>
    </div>`).join('');
}

// function patDownloadReport() {
//   api('patient.cgi', { action: 'dashboard' }).then(data => {
//     if (data && data.ok) {
//       printReport(data.name, data.week, data.blood_group, cachedRecords);
//     }
//   });
// }
//api('patient.cgi', { action: 'dashboard' }).then(data => {
  //console.log(data);
  // (data && data.ok) {
    //printReport(data.name, data.week, data.blood_group, cachedRecords);
  //}
//});

// ── Pregnancy page ────────────────────────────────────────────
async function initPregnancyPage() {
  if (!document.getElementById('currentWeek')) return;

  const data = await api('patient.cgi', { action: 'dashboard' });
  if (!data || !data.ok) return;

  const pw = data.pregnancy_week || 0;
  setText('currentWeek', pw);
  const baby = getBabyInfoLocal(pw);
showBabyInfo(baby, pw);
setText('babyWeekLabel', 'Week ' + pw);
setText('babyEmoji', baby.emoji);
setText('babySize', baby.size);
setText('babyDev', baby.dev);
setText('babyTip', baby.tip);
  const bigBar = document.getElementById('pregBigBar');
  if (bigBar) bigBar.style.width = Math.min((pw / 40) * 100, 100) + '%';
  setText('trimTag',   trimesterLabel(pw));
  setText('triLabel',  trimesterLabel(pw));
  setText('dueDateBig', data.due_date || 'Not set');

  // Days remaining
  if (data.due_date && data.due_date !== 'Not set') {
    try {
      const parts = data.due_date.split(' ');
      const months = { Jan:0,Feb:1,Mar:2,Apr:3,May:4,Jun:5,Jul:6,Aug:7,Sep:8,Oct:9,Nov:10,Dec:11 };
      const due  = new Date(parts[2], months[parts[1]], parts[0]);
      const days = Math.max(0, Math.ceil((due - new Date()) / 86400000));
      setText('daysLeft', days + ' days');
    } catch (e) { setText('daysLeft', '—'); }
  } else {
    setText('daysLeft', '—');
  }

  // Baby info
  /* if (data.baby) {
    setText('babyWeekLabel', 'Week ' + pw);
    setText('babyEmoji', data.baby.emoji || '🌱');
    setText('babySize',  data.baby.size  || '—');
    setText('babyDev',   data.baby.dev   || '—');
    setText('babyTip',   data.baby.tip   || '—');
  }*/

  buildWeekGrid(pw, pw);
}

function buildWeekGrid(currentWeek, selected) {
  const grid = document.getElementById('weekGrid');
  if (!grid) return;
  grid.innerHTML = Array.from({ length: 40 }, (_, i) => i + 1).map(w =>
    `<div class="week-pill ${w === selected ? 'current' : w < currentWeek ? 'past' : ''}"
          onclick="browseWeek(${w}, ${currentWeek})"
          title="Week ${w}">W${w}</div>`
  ).join('');
}

async function browseWeek(week, currentWeek) {
  const data = await api('patient.cgi', { action: 'baby_info' });
  if (!data || !data.ok) return;
  // Baby data is for current week from backend; compute locally for browser week
  const babyData = getBabyInfoLocal(week);
  setText('babyWeekLabel', 'Week ' + week);
  setText('babyEmoji', babyData.emoji);
  setText('babySize',  babyData.size);
  setText('babyDev',   babyData.dev);
  setText('babyTip',   babyData.tip);

  // Trimester guide
  const tri = week <= 13 ? 1 : week <= 27 ? 2 : 3;
  const guides = {
    1: { label:'First Trimester (Weeks 1–13)', content:'<strong>Key Changes:</strong><br>• Morning sickness and fatigue are common<br>• Baby\'s major organs begin forming<br>• Avoid alcohol, smoking and raw food<br>• Start prenatal vitamins with folic acid<br><br><strong>Tests:</strong> Blood tests, ultrasound, genetic screening' },
    2: { label:'Second Trimester (Weeks 14–27)', content:'<strong>Key Changes:</strong><br>• Morning sickness usually reduces<br>• Baby\'s movements felt around week 18–20<br>• Your belly becomes more visible<br>• Energy typically increases<br><br><strong>Tests:</strong> Anatomy scan (week 20), glucose tolerance test' },
    3: { label:'Third Trimester (Weeks 28–40)', content:'<strong>Key Changes:</strong><br>• Baby gains weight rapidly<br>• Braxton Hicks contractions may begin<br>• Sleep may become difficult<br>• Prepare birth plan with your doctor<br><br><strong>Tests:</strong> Weekly check-ups, GBS test, fetal monitoring' }
  };
  const trimGuideEl = document.getElementById('trimGuide');
  if (trimGuideEl) {
    trimGuideEl.innerHTML = `<div class="trimester-label">${guides[tri].label}</div><br>${guides[tri].content}`;
  }

  buildWeekGrid(currentWeek, week);
}

function getBabyInfoLocal(week) {
  const map = [
    { max:4,  emoji:'🌱', size:'Poppy seed (0.1cm)',   dev:'Implantation begins. Cells dividing rapidly.',       tip:'Start folic acid 400mcg daily.' },
    { max:8,  emoji:'🫘', size:'Kidney bean (1.6cm)',  dev:'Heart is beating. Limb buds forming.',               tip:'Avoid alcohol, caffeine and smoking.' },
    { max:12, emoji:'🟢', size:'Lime (5.4cm)',          dev:'All major organs formed. Baby can move.',            tip:'First trimester screening recommended.' },
    { max:16, emoji:'🥑', size:'Avocado (11.6cm)',      dev:'Baby can hear sounds. Facial features developing.',  tip:'Iron-rich diet important now.' },
    { max:20, emoji:'🍌', size:'Banana (16.5cm)',        dev:'Movements felt. Hearing and taste developing.',      tip:'Anatomy ultrasound scan at week 20.' },
    { max:24, emoji:'🌽', size:'Corn (30cm)',            dev:'Lungs developing. Sleep and wake cycles begin.',     tip:'Glucose tolerance test recommended.' },
    { max:28, emoji:'🍆', size:'Eggplant (37cm)',        dev:'Eyes can open. Brain developing rapidly.',           tip:'Start counting fetal movements daily.' },
    { max:32, emoji:'🎃', size:'Squash (42cm)',          dev:'Storing fat. Bones hardening. Practice breathing.',  tip:'Sleep on left side for circulation.' },
    { max:36, emoji:'🍈', size:'Honeydew (47cm)',         dev:'Nearly fully developed. Gaining weight quickly.',    tip:'Pack hospital bag. Discuss birth plan.' },
    { max:42, emoji:'🍉', size:'Watermelon (51cm)',       dev:'Fully developed and ready for birth!',              tip:'Watch for labor signs. Stay calm.' },
  ];
  return map.find(m => week <= m.max) || map[map.length - 1];
}
function showBabyInfo(baby, week) {

  if (!baby) return;

  setText('babyWeekLabel', 'Week ' + week);
  setText('babyEmoji', baby.emoji || '🌱');
  setText('babySize', baby.size || '—');
  setText('babyDev', baby.dev || '—');
  setText('babyTip', baby.tip || '—');
}
// ── Appointments page ─────────────────────────────────────────
async function initPatientAppointments() {
  if (!document.getElementById('bookForm')) return;

  // Load doctor info
  const data = await api('patient.cgi', { action: 'dashboard' });
  if (!data || !data.ok) return;

  const docEl = document.getElementById('docDisplay');
  if (docEl) {
    if (data.doctor && data.doctor !== 'Not assigned yet') {
      docEl.innerHTML = `
        <div style="display:flex;align-items:center;gap:1rem;flex-wrap:wrap">
          <div style="width:56px;height:56px;border-radius:50%;background:linear-gradient(135deg,var(--brand),var(--brand-dark));display:flex;align-items:center;justify-content:center;font-size:1.5rem;color:#fff;flex-shrink:0">👩‍⚕️</div>
          <div>
            <div style="font-weight:700;font-size:1rem;color:var(--text)">${data.doctor}</div>
            <div style="font-size:.83rem;color:var(--text-soft)">${data.doctor_spec || ''}</div>
            <span class="badge b-confirmed" style="margin-top:.3rem">✓ Your Assigned Doctor</span>
          </div>
        </div>`;
    } else {
      docEl.innerHTML = `<div class="alert alert-warning">⚠️ No doctor assigned yet. Please contact the admin to get a doctor assigned before booking.</div>`;
      const panel = document.getElementById('bookingPanel');
      if (panel) { panel.style.opacity = '.5'; panel.style.pointerEvents = 'none'; }
    }
  }

  renderTimeSlots();
}

function renderTimeSlots() {
  const slots = ['09:00','09:30','10:00','10:30','11:00','11:30',
                  '14:00','14:30','15:00','15:30','16:00','16:30','17:00','17:30'];
  const el = document.getElementById('timeSlots');
  if (!el) return;
  el.innerHTML = slots.map(t =>
    `<div class="slot" onclick="pickSlot(this,'${t}')">${t}</div>`
  ).join('');
}

function pickSlot(el, time) {
  document.querySelectorAll('.slot').forEach(s => s.classList.remove('active'));
  el.classList.add('active');
  const hidden = document.getElementById('selectedTime');
  if (hidden) hidden.value = time;
}

async function loadPatientAppointments() {
  const tbody = document.getElementById('apptTbody');
  if (!tbody) return;

  const data = await api('patient.cgi', { action: 'my_appointments' });
  if (!data || !data.ok || !data.appointments.length) {
    tbody.innerHTML = '<tr><td colspan="6" style="text-align:center;color:var(--text-soft);padding:2.5rem">No appointments yet. Book your first appointment above.</td></tr>';
    return;
  }

  tbody.innerHTML = data.appointments.map(a => `
    <tr>
      <td><strong>${a.doctor}</strong></td>
      <td>${a.date}</td>
      <td>${a.time}</td>
      <td style="max-width:140px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;color:var(--text-soft);font-size:.85rem">${a.reason || '—'}</td>
      <td>${badge(a.status)}</td>
      <td>${(a.status === 'pending' || a.status === 'confirmed')
        ? `<button class="btn btn-danger btn-sm" onclick="patCancelAppt(${a.id},this)">Cancel</button>`
        : '<span style="color:var(--text-soft);font-size:.82rem">—</span>'
      }</td>
    </tr>`).join('');
}

async function patCancelAppt(id, btn) {
  if (!confirm('Cancel this appointment?')) return;
  btn.disabled = true;
  const result = await api('patient.cgi', { action: 'cancel_appointment', appointment_id: id });
  if (result && result.ok) {
    toast('Appointment cancelled', 'info');
    loadPatientAppointments();
  } else {
    toast(result?.message || 'Could not cancel', 'error');
    btn.disabled = false;
  }
}

function switchApptTab(tab, btn) {
  document.getElementById('tabBook')?.classList.toggle('hidden',    tab !== 'book');
  document.getElementById('tabHistory')?.classList.toggle('hidden', tab !== 'history');
  document.querySelectorAll('.tab-btn').forEach(b => b.classList.remove('active'));
  btn.classList.add('active');
  if (tab === 'history') loadPatientAppointments();
}

// ── Profile page ──────────────────────────────────────────────
async function initPatientProfile() {
  if (!document.getElementById('heroName')) return;

  const data = await api('patient.cgi', { action: 'dashboard' });
  if (!data || !data.ok) return;

  setText('heroName',  data.name);
  setText('heroPhone', data.phone      || '—');
  setText('heroBG',    data.blood_group || '—');
  setText('heroWeek',  data.pregnancy_week || '0');

  setText('infoName',  data.name);
  setText('infoBG',    data.blood_group    || '—');
  setText('infoWeek',  (data.pregnancy_week || 0) + ' weeks');
  setText('infoPhone', data.phone          || '—');
  setText('infoEmerg', data.emergency      || '—');
  setText('infoDoc',   data.doctor         || 'Not assigned');
  setText('infoDue',   data.due_date       || 'Not set');

  // Pre-fill form
  const updPhone = document.getElementById('updPhone');
  const updEmerg = document.getElementById('updEmerg');
  const updWeek  = document.getElementById('updWeek');
  if (updPhone) updPhone.value = data.phone          || '';
  if (updEmerg) updEmerg.value = data.emergency      || '';
  if (updWeek)  updWeek.value  = data.pregnancy_week || '';
}

function setText(id, val) {
  const el = document.getElementById(id);
  if (el) el.textContent = val;
}

// ── Booking form submit ───────────────────────────────────────
function initBookingForm() {
  const form = document.getElementById('bookForm');
  if (!form) return;

  form.addEventListener('submit', async e => {
    e.preventDefault();
    const date     = document.getElementById('apptDate')?.value;
    const time     = document.getElementById('selectedTime')?.value;
    const alertEl  = document.getElementById('bookAlert');
    if (alertEl) alertEl.innerHTML = '';

    if (!date) { toast('Please select a date', 'warning'); return; }
    if (!time) { toast('Please select a time slot', 'warning'); return; }

    const data   = Object.fromEntries(new FormData(form));
    data.action  = 'book_appointment';
    const result = await api('patient.cgi', data);

    if (result && result.ok) {
      const banner = document.getElementById('confirmBanner');
      if (banner) {
        banner.classList.remove('hidden');
        banner.scrollIntoView({ behavior: 'smooth' });
      }
      toast('Appointment booked successfully!', 'success');
      form.reset();
      document.querySelectorAll('.slot').forEach(s => s.classList.remove('active'));
      if (document.getElementById('selectedTime')) document.getElementById('selectedTime').value = '';
    } else {
      const msg = result?.message || 'Booking failed';
      if (alertEl) alertEl.innerHTML = `<div class="alert alert-error">❌ ${msg}</div>`;
      else toast(msg, 'error');
    }
  });
}

// ── Profile form submit ───────────────────────────────────────
function initProfileForm() {
  const form = document.getElementById('profileForm');
  if (!form) return;

  form.addEventListener('submit', async e => {
    e.preventDefault();
    const data   = Object.fromEntries(new FormData(form));
    data.action  = 'update_profile';
    const result = await api('patient.cgi', data);
    const alertEl = document.getElementById('profileAlert');

    if (result && result.ok) {
      if (alertEl) alertEl.innerHTML = '<div class="alert alert-success">✅ Profile updated successfully!</div>';
      toast('Profile saved!', 'success');
      initPatientProfile();
      setTimeout(() => { if (alertEl) alertEl.innerHTML = ''; }, 3500);
    } else {
      if (alertEl) alertEl.innerHTML = `<div class="alert alert-error">❌ ${result?.message || 'Update failed'}</div>`;
    }
  });
}

// ── Init on DOM ready ─────────────────────────────────────────
document.addEventListener('DOMContentLoaded', () => {
  initPatientDashboard();
  initPatientRecords();
  initPregnancyPage();
  initPatientAppointments();
  initPatientProfile();
  initBookingForm();
  initProfileForm();
});F