/* ============================================================================
   Student Management System (SMS) - Frontend Controller
   Communicates exclusively with the Pure C++ HTTP/JSON Backend
   ============================================================================ */

let selectedLoginRole = "admin";
let currentSession = null;
let currentFilter = "all";
let currentStudentRecord = null;
let cachedStudents = [];

function showToast(message) {
  const el = document.getElementById("toast");
  el.textContent = message;
  el.classList.remove("hidden");
  clearTimeout(window.__toastTimer);
  window.__toastTimer = setTimeout(() => el.classList.add("hidden"), 3200);
}

async function apiGet(url) {
  const res = await fetch(url);
  const data = await res.json();
  if (!res.ok && data.error) throw new Error(data.error);
  return data;
}

async function apiPost(url, payload) {
  const res = await fetch(url, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify(payload)
  });
  const data = await res.json();
  if (!res.ok || data.ok === false) {
    throw new Error(data.error || "Request failed");
  }
  return data;
}

/* ============================================================================
   Login & Session Management
   ============================================================================ */

function selectLoginRole(role) {
  selectedLoginRole = role;
  document.querySelectorAll(".role-tab").forEach((btn) => {
    btn.classList.toggle("active", btn.dataset.role === role);
  });
  const label = document.getElementById("loginIdLabel");
  const input = document.getElementById("loginId");
  if (role === "admin") {
    label.textContent = "Admin Username";
    input.placeholder = "admin";
  } else if (role === "teacher") {
    label.textContent = "Teacher ID";
    input.placeholder = "e.g. T101";
  } else {
    label.textContent = "Student ID (4 digits)";
    input.placeholder = "e.g. 0012 or 1001";
  }
  document.getElementById("loginError").classList.add("hidden");
}

function fillDemo(role, id, pin) {
  selectLoginRole(role);
  document.getElementById("loginId").value = id;
  document.getElementById("loginPin").value = pin;
}

async function handleLogin(e) {
  e.preventDefault();
  const id = document.getElementById("loginId").value.trim();
  const pin = document.getElementById("loginPin").value.trim();
  const errEl = document.getElementById("loginError");
  errEl.classList.add("hidden");

  try {
    const session = await apiPost("/api/login", { role: selectedLoginRole, id, pin });
    currentSession = session;
    enterPortal(session);
  } catch (err) {
    errEl.textContent = err.message;
    errEl.classList.remove("hidden");
  }
}

function enterPortal(session) {
  document.getElementById("loginView").classList.add("hidden");
  document.getElementById("appView").classList.remove("hidden");

  document.getElementById("adminSection").classList.add("hidden");
  document.getElementById("teacherSection").classList.add("hidden");
  document.getElementById("studentSection").classList.add("hidden");

  const roleCap = session.role.charAt(0).toUpperCase() + session.role.slice(1);
  document.getElementById("sessionBadge").textContent = `${roleCap}: ${session.name} (${session.id})`;

  if (session.role === "admin") {
    document.getElementById("adminSection").classList.remove("hidden");
    loadAdminDashboard();
  } else if (session.role === "teacher") {
    document.getElementById("teacherSection").classList.remove("hidden");
    loadTeacherDashboard();
  } else {
    document.getElementById("studentSection").classList.remove("hidden");
    loadStudentPortal(session.id);
  }
}

function logout() {
  currentSession = null;
  document.getElementById("appView").classList.add("hidden");
  document.getElementById("loginView").classList.remove("hidden");
  document.getElementById("loginPin").value = "";
}

/* ============================================================================
   Admin View
   ============================================================================ */

async function loadAdminDashboard() {
  try {
    const [dash, tData] = await Promise.all([apiGet("/api/dashboard"), apiGet("/api/teachers")]);
    document.getElementById("adminKpiTeachers").textContent = dash.totalTeachers;
    document.getElementById("adminKpiStudents").textContent = dash.totalStudents;
    document.getElementById("adminKpiAvgCgpa").textContent = Number(dash.averageCGPA).toFixed(2);
    document.getElementById("adminKpiStorage").textContent = dash.binaryExists ? "TXT + BIN" : "TXT Only";
    document.getElementById("adminKpiEncSub").textContent = dash.encryptedExists
      ? "Encrypted .enc archive present"
      : "Click Encrypt to secure .enc files";

    const tbody = document.getElementById("teachersTableBody");
    tbody.innerHTML = "";
    tData.teachers.forEach((t) => {
      const tr = document.createElement("tr");
      tr.innerHTML = `
        <td class="mono">${escapeHtml(t.id)}</td>
        <td><strong>${escapeHtml(t.name)}</strong></td>
        <td>${escapeHtml(t.subjects)}</td>
        <td><span class="badge badge-info">${escapeHtml(t.assignedClass)}</span></td>
        <td class="mono">1234</td>
        <td>
          <button type="button" class="btn btn-danger btn-sm" onclick="handleDeleteTeacher('${escapeAttr(t.id)}')">Delete</button>
        </td>
      `;
      tbody.appendChild(tr);
    });
  } catch (err) {
    showToast(err.message);
  }
}

async function handleAddTeacher(e) {
  e.preventDefault();
  try {
    await apiPost("/api/teachers/add", {
      id: document.getElementById("tId").value.trim(),
      name: document.getElementById("tName").value.trim(),
      subjects: document.getElementById("tSubjects").value.trim(),
      assignedClass: document.getElementById("tClass").value.trim()
    });
    e.target.reset();
    showToast("Teacher added and saved to teachers.txt");
    loadAdminDashboard();
  } catch (err) {
    showToast(err.message);
  }
}

async function handleDeleteTeacher(id) {
  if (!confirm(`Delete teacher ${id}?`)) return;
  try {
    await apiPost("/api/teachers/delete", { id });
    showToast(`Teacher ${id} deleted`);
    loadAdminDashboard();
  } catch (err) {
    showToast(err.message);
  }
}

async function triggerFileAction(endpoint) {
  try {
    const res = await apiPost(endpoint, {});
    showToast(res.message || "Operation completed");
    loadAdminDashboard();
  } catch (err) {
    showToast(err.message);
  }
}

/* ============================================================================
   Teacher View & Charts
   ============================================================================ */

async function loadTeacherDashboard() {
  try {
    const dash = await apiGet("/api/dashboard");
    document.getElementById("tKpiTotal").textContent = dash.totalStudents;
    document.getElementById("tKpiAvg").textContent = Number(dash.averageCGPA).toFixed(2);
    document.getElementById("tKpiPassed").textContent = dash.passedCount;
    document.getElementById("tKpiFailed").textContent = dash.failedCount;

    renderSubjectBarChart(dash.subjects);
    renderPassFailPieChart(dash.passedCount, dash.failedCount);
    await loadStudentsTable();
  } catch (err) {
    showToast(err.message);
  }
}

function setStudentFilter(filter) {
  currentFilter = filter;
  document.getElementById("fltAll").classList.toggle("active", filter === "all");
  document.getElementById("fltPassed").classList.toggle("active", filter === "passed");
  document.getElementById("fltFailed").classList.toggle("active", filter === "failed");
  loadStudentsTable();
}

async function loadStudentsTable() {
  const sort = document.getElementById("studentSort").value;
  const search = document.getElementById("studentSearch").value.trim();
  const url = `/api/students?filter=${encodeURIComponent(currentFilter)}&sort=${encodeURIComponent(sort)}&search=${encodeURIComponent(search)}`;

  try {
    const data = await apiGet(url);
    cachedStudents = data.students || [];
    const tbody = document.getElementById("studentsTableBody");
    tbody.innerHTML = "";

    if (cachedStudents.length === 0) {
      tbody.innerHTML = `<tr><td colspan="11" style="text-align:center; color:#64748b; padding:24px;">No matching student records found.</td></tr>`;
      return;
    }

    cachedStudents.forEach((st) => {
      const cells = st.grades.map(
        (g) => `<td><span class="mono">${g.marks.toFixed(0)}</span> <span style="color:#64748b; font-size:11px;">(${escapeHtml(g.grade)})</span></td>`
      ).join("");

      const statusBadge = st.passed
        ? `<span class="badge badge-pass">Passed</span>`
        : `<span class="badge badge-fail">Failed</span>`;

      const tr = document.createElement("tr");
      tr.innerHTML = `
        <td class="mono">${escapeHtml(st.id)}</td>
        <td><strong>${escapeHtml(st.name)}</strong></td>
        <td><span class="badge badge-info">${escapeHtml(st.studentClass)}</span></td>
        ${cells}
        <td class="mono"><strong>${st.cgpa.toFixed(2)}</strong></td>
        <td>${statusBadge}</td>
        <td class="no-print">
          <div class="btn-row">
            <button type="button" class="btn btn-outline btn-sm" onclick="openMarksModal('${escapeAttr(st.id)}')">Marks</button>
            <button type="button" class="btn btn-outline btn-sm" onclick="openReportModal('${escapeAttr(st.id)}')">Report</button>
            <button type="button" class="btn btn-danger btn-sm" onclick="handleDeleteStudent('${escapeAttr(st.id)}')">Delete</button>
          </div>
        </td>
      `;
      tbody.appendChild(tr);
    });
  } catch (err) {
    showToast(err.message);
  }
}

async function handleAddStudent(e) {
  e.preventDefault();
  const marks = [0, 1, 2, 3, 4].map((i) => Number(document.getElementById(`m${i}`).value));
  try {
    await apiPost("/api/students/add", {
      id: document.getElementById("sId").value.trim(),
      name: document.getElementById("sName").value.trim(),
      studentClass: document.getElementById("sClass").value.trim(),
      marks
    });
    e.target.reset();
    [80, 78, 75, 82, 84].forEach((v, i) => (document.getElementById(`m${i}`).value = v));
    showToast("Student added and CGPA calculated!");
    loadTeacherDashboard();
  } catch (err) {
    showToast(err.message);
  }
}

async function handleDeleteStudent(id) {
  if (!confirm(`Delete student ${id}?`)) return;
  try {
    await apiPost("/api/students/delete", { id });
    showToast(`Student ${id} deleted`);
    loadTeacherDashboard();
  } catch (err) {
    showToast(err.message);
  }
}

function openMarksModal(id) {
  const st = cachedStudents.find((x) => x.id === id);
  if (!st) return;
  document.getElementById("editStudentId").value = st.id;
  document.getElementById("marksModalTitle").textContent = `Assign Marks: ${st.name} (${st.id})`;
  st.grades.forEach((g, idx) => {
    document.getElementById(`em${idx}`).value = g.marks;
  });
  document.getElementById("marksModal").classList.remove("hidden");
}

function closeMarksModal() {
  document.getElementById("marksModal").classList.add("hidden");
}

async function handleUpdateMarks(e) {
  e.preventDefault();
  const id = document.getElementById("editStudentId").value;
  const marks = [0, 1, 2, 3, 4].map((i) => Number(document.getElementById(`em${i}`).value));
  try {
    const res = await apiPost("/api/students/marks", { id, marks });
    closeMarksModal();
    showToast(`Updated ${id} — New CGPA: ${res.student.cgpa.toFixed(2)}`);
    loadTeacherDashboard();
  } catch (err) {
    showToast(err.message);
  }
}

function openReportModal(id) {
  const st = cachedStudents.find((x) => x.id === id);
  if (!st) return;
  document.getElementById("reportStudentMeta").textContent =
    `${st.name} · ID: ${st.id} · Class: ${st.studentClass} · CGPA: ${st.cgpa.toFixed(2)} (${st.passed ? "Passed" : "Failed"})`;

  const rows = st.grades.map((g) => `
    <tr>
      <td>${escapeHtml(g.subject)}</td>
      <td class="mono">${g.credits}</td>
      <td class="mono">${g.marks.toFixed(1)}</td>
      <td><span class="badge badge-info">${escapeHtml(g.grade)}</span></td>
      <td class="mono">${g.gradePoint.toFixed(2)}</td>
    </tr>
  `).join("");

  document.getElementById("reportModalBody").innerHTML = `
    <div class="table-wrap" style="margin-bottom:16px;">
      <table>
        <thead>
          <tr><th>Subject</th><th>Credits</th><th>Marks</th><th>Grade</th><th>Grade Pt</th></tr>
        </thead>
        <tbody>${rows}</tbody>
      </table>
    </div>
    <p style="font-size:13px; color:#475569;">
      <strong>Semester History:</strong> Sem 1 GPA: <span class="mono">${st.sem1Gpa.toFixed(2)}</span> ·
      Sem 2 GPA: <span class="mono">${st.sem2Gpa.toFixed(2)}</span> ·
      Current CGPA: <span class="mono">${st.cgpa.toFixed(2)}</span>
    </p>
  `;
  document.getElementById("reportModal").classList.remove("hidden");
}

function closeReportModal() {
  document.getElementById("reportModal").classList.add("hidden");
}

/* ============================================================================
   SVG Light-Theme Data Visualizations (Bar Chart & Pie Chart)
   ============================================================================ */

function renderSubjectBarChart(subjects) {
  const box = document.getElementById("subjectBarChart");
  if (!subjects || subjects.length === 0) {
    box.innerHTML = "<p>No data</p>";
    return;
  }

  const shortNames = ["PF", "ICT", "Physics", "Calculus", "English"];
  const width = 480;
  const height = 230;
  const barW = 54;
  const gap = 32;
  const baseLine = 185;
  const maxBarH = 140;

  let bars = "";
  subjects.forEach((sub, idx) => {
    const x = 38 + idx * (barW + gap);
    const val = Math.min(100, Math.max(0, sub.averageMarks));
    const h = (val / 100) * maxBarH;
    const y = baseLine - h;
    bars += `
      <rect x="${x}" y="${y}" width="${barW}" height="${h}" rx="6" fill="#0284c7" opacity="0.88"></rect>
      <text x="${x + barW / 2}" y="${y - 6}" text-anchor="middle" font-size="12" font-weight="700" fill="#0f172a">${val.toFixed(1)}</text>
      <text x="${x + barW / 2}" y="${baseLine + 18}" text-anchor="middle" font-size="12" font-weight="600" fill="#475569">${shortNames[idx] || sub.name}</text>
    `;
  });

  box.innerHTML = `
    <svg viewBox="0 0 ${width} ${height}" width="100%" height="220">
      <line x1="20" y1="${baseLine}" x2="${width - 20}" y2="${baseLine}" stroke="#cbd5e1" stroke-width="1.5"/>
      ${bars}
    </svg>
  `;
}

function renderPassFailPieChart(passed, failed) {
  const box = document.getElementById("passFailPieChart");
  const total = passed + failed;
  if (total === 0) {
    box.innerHTML = "<p>No student data available</p>";
    return;
  }

  const passPct = ((passed / total) * 100).toFixed(1);
  const failPct = ((failed / total) * 100).toFixed(1);
  const radius = 64;
  const circumference = 2 * Math.PI * radius;
  const passArc = (passed / total) * circumference;

  box.innerHTML = `
    <div class="pie-layout">
      <svg width="170" height="170" viewBox="0 0 170 170">
        <circle cx="85" cy="85" r="${radius}" fill="none" stroke="#dc2626" stroke-width="26" opacity="0.85"></circle>
        <circle cx="85" cy="85" r="${radius}" fill="none" stroke="#059669" stroke-width="26"
          stroke-dasharray="${passArc} ${circumference}"
          transform="rotate(-90 85 85)"></circle>
        <text x="85" y="82" text-anchor="middle" font-size="20" font-weight="700" fill="#0f172a">${passPct}%</text>
        <text x="85" y="100" text-anchor="middle" font-size="11" font-weight="600" fill="#64748b">Pass Rate</text>
      </svg>
      <div class="legend-list">
        <div class="legend-item">
          <span class="legend-dot" style="background:#059669;"></span>
          <span>Passed (&ge; 2.0): ${passed} (${passPct}%)</span>
        </div>
        <div class="legend-item">
          <span class="legend-dot" style="background:#dc2626;"></span>
          <span>Failed (&lt; 2.0): ${failed} (${failPct}%)</span>
        </div>
        <div style="font-size:12px; color:#64748b; margin-top:4px;">Total Evaluated: ${total} students</div>
      </div>
    </div>
  `;
}

/* ============================================================================
   Student Portal View
   ============================================================================ */

async function loadStudentPortal(studentId) {
  try {
    const res = await apiGet(`/api/student?id=${encodeURIComponent(studentId)}`);
    const st = res.student;
    currentStudentRecord = st;

    document.getElementById("stKpiId").textContent = st.id;
    document.getElementById("stKpiClass").textContent = `Class: ${st.studentClass}`;
    document.getElementById("stKpiName").textContent = st.name;
    document.getElementById("stKpiCgpa").textContent = st.cgpa.toFixed(2);
    document.getElementById("stKpiStatus").innerHTML = st.passed
      ? `<span style="color:var(--green);">Passed</span>`
      : `<span style="color:var(--red);">Failed</span>`;

    const tbody = document.getElementById("studentGradesBody");
    tbody.innerHTML = st.grades.map((g) => `
      <tr>
        <td><strong>${escapeHtml(g.subject)}</strong></td>
        <td class="mono">${g.credits}</td>
        <td class="mono">${g.marks.toFixed(1)}</td>
        <td><span class="badge badge-info">${escapeHtml(g.grade)}</span></td>
        <td class="mono">${g.gradePoint.toFixed(2)}</td>
      </tr>
    `).join("");

    const semBox = document.getElementById("semesterHistoryBars");
    const sems = [
      { label: "Semester 1 (Fall 25)", gpa: st.sem1Gpa },
      { label: "Semester 2 (Spring 26)", gpa: st.sem2Gpa },
      { label: "Current CGPA (Fall 26)", gpa: st.cgpa }
    ];
    semBox.innerHTML = sems.map((s) => `
      <div class="sem-bar-row">
        <span>${s.label}</span>
        <div class="progress-track">
          <div class="progress-fill" style="width:${Math.min(100, (s.gpa / 4) * 100)}%;"></div>
        </div>
        <span class="mono">${s.gpa.toFixed(2)}</span>
      </div>
    `).join("");

    const select = document.getElementById("evalSubjectSelect");
    select.innerHTML = st.grades.map((g, idx) => `<option value="${idx}">${escapeHtml(g.subject)}</option>`).join("");
    renderEvaluationTable();
  } catch (err) {
    showToast(err.message);
  }
}

function renderEvaluationTable() {
  if (!currentStudentRecord) return;
  const idx = Number(document.getElementById("evalSubjectSelect").value || 0);
  const g = currentStudentRecord.grades[idx];
  const ratio = g.marks / 100;

  const components = [
    { name: "Assignments (1 & 2)", weight: 10, total: 10 },
    { name: "Quizzes (1, 2 & 3)", weight: 10, total: 10 },
    { name: "Class Participation", weight: 5, total: 5 },
    { name: "Sessional - I", weight: 15, total: 15 },
    { name: "Sessional - II", weight: 20, total: 20 },
    { name: "Final Examination", weight: 40, total: 40 }
  ];

  const rows = components.map((c, i) => {
    const offset = ((i % 3) - 1) * 0.03;
    const obtained = Math.min(c.total, Math.max(0, c.total * (ratio + offset)));
    const avg = (c.total * 0.72).toFixed(2);
    const min = (c.total * 0.38).toFixed(1);
    const max = (c.total * 0.96).toFixed(1);
    return `
      <tr>
        <td><strong>${c.name}</strong></td>
        <td class="mono">${c.weight}%</td>
        <td class="mono">${obtained.toFixed(2)}</td>
        <td class="mono">${c.total}</td>
        <td class="mono">${avg}</td>
        <td class="mono">${min}</td>
        <td class="mono">${max}</td>
      </tr>
    `;
  }).join("");

  document.getElementById("evalTableBody").innerHTML = rows + `
    <tr style="background:#f8fafc; font-weight:700;">
      <td>Total Weighted Score</td>
      <td class="mono">100%</td>
      <td class="mono">${g.marks.toFixed(2)}</td>
      <td class="mono">100</td>
      <td class="mono">72.00</td>
      <td class="mono">38.0</td>
      <td class="mono">96.0</td>
    </tr>
  `;
}

function escapeHtml(str) {
  return String(str)
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;");
}

function escapeAttr(str) {
  return String(str).replace(/'/g, "\\'");
}
