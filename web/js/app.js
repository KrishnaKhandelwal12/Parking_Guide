/*
 * Smart Campus Parking System
 * app.js - Real-Time Dynamic Frontend Engine
 */

let allSlots = [];
let operatorToken = sessionStorage.getItem('parkingOperatorToken') || '';
const notificationTimers = {};

function operatorHeaders(json = false) {
  const h = {};
  if (json) h['Content-Type'] = 'application/json';
  if (operatorToken) h['X-Operator-Token'] = operatorToken;
  return h;
}

function applyOperatorUI() {
  document.body.classList.toggle('operator-authenticated', !!operatorToken);
  const open = document.getElementById('operator-login-open');
  if (open) open.style.display = operatorToken ? 'none' : '';
  if (!operatorToken) { const card=document.getElementById('operator-login-card'); if(card) card.style.display='none'; }
  renderSlots(allSlots);
}

function toggleOperatorLogin() {
  const card=document.getElementById('operator-login-card'); if(card) card.style.display=card.style.display==='none'?'block':'none';
}

async function operatorLogin(e) {
  e.preventDefault();
  const username=document.getElementById('operator-user').value.trim();
  const password=document.getElementById('operator-pass').value;
  try {
    const res=await fetch('/api/operator/login',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({username,password})});
    const data=await res.json();
    if(!res.ok) return showNotification('operator-feedback',`✖ ${data.message||'Login failed'}`,'error');
    operatorToken=data.token; sessionStorage.setItem('parkingOperatorToken',operatorToken);
    document.getElementById('operator-pass').value=''; document.getElementById('operator-login-card').style.display='none';
    applyOperatorUI(); await fetchSlots(); await fetchQueue(); await fetchOperatorDashboard();
  } catch(err){ showNotification('operator-feedback',`✖ ${err.message}`,'error'); }
}

async function operatorLogout() {
  try { if(operatorToken) await fetch('/api/operator/logout',{method:'POST',headers:operatorHeaders(false)}); } catch(_) {}
  operatorToken=''; sessionStorage.removeItem('parkingOperatorToken'); applyOperatorUI(); await fetchSlots();
}

async function fetchOperatorDashboard() {
  if(!operatorToken) return;
  const res=await fetch('/api/operator/dashboard',{headers:operatorHeaders(false),cache:'no-cache'});
  if(res.status===401){operatorToken='';sessionStorage.removeItem('parkingOperatorToken');applyOperatorUI();return;}
  if(!res.ok) return; const data=await res.json();
  const sm=document.getElementById('operator-summary'); if(sm) sm.textContent=`Total ${data.summary.total} • Available ${data.summary.available} • Occupied ${data.summary.occupied} • Reserved ${data.summary.reserved} • Waiting ${data.summary.waiting}`;
  const active=document.getElementById('operator-active'); if(active) active.innerHTML=(data.active||[]).length?(data.active||[]).map(x=>`<div class="operator-table-row"><b>#${x.slot_id}</b><span>${x.plate}</span><span>${x.state}</span><span>${x.zone}</span></div>`).join(''):'<div class="form-hint">No active vehicles.</div>';
  const q=document.getElementById('operator-queue'); if(q) q.innerHTML=(data.queue||[]).length?(data.queue||[]).map(x=>`<div class="operator-table-row"><b>Queue #${x.position}</b><span>${x.plate}</span><span>${x.category}</span><span>${x.zone}</span></div>`).join(''):'<div class="form-hint">Waiting queue is empty.</div>';
}


// 1. Notification Helper (with close button & auto-dismiss)
function showNotification(elementId, message, type) {
  const el = document.getElementById(elementId);
  if (!el) return;

  if (notificationTimers[elementId]) {
    clearTimeout(notificationTimers[elementId]);
    delete notificationTimers[elementId];
  }

  el.className = `feedback-msg feedback-${type}`;
  el.style.display = 'flex';
  el.innerHTML = `
    <span class="feedback-text">${message}</span>
    <button class="feedback-close" type="button" onclick="dismissNotification('${elementId}')" title="Dismiss">&times;</button>
  `;

  // Auto-dismiss after 5 seconds
  notificationTimers[elementId] = setTimeout(() => {
    dismissNotification(elementId);
  }, 5000);
}

function dismissNotification(elementId) {
  const el = document.getElementById(elementId);
  if (el) {
    el.style.display = 'none';
  }
  if (notificationTimers[elementId]) {
    clearTimeout(notificationTimers[elementId]);
    delete notificationTimers[elementId];
  }
}

// 2. Refresh Dashboard (clears stale alerts, fetches actual C backend state)
async function refreshDashboard() {
  dismissNotification('park-feedback');
  dismissNotification('exit-feedback');
  dismissNotification('reserve-feedback');
  dismissNotification('queue-feedback');

  const refreshBtn = document.getElementById('btn-refresh-dashboard');
  if (refreshBtn) refreshBtn.disabled = true;

  try {
    // 1. Fetch backend status
    try {
      const sRes = await fetch('/api/status', { cache: 'no-cache' });
      if (sRes.ok) {
        const sData = await sRes.json();
        const badge = document.getElementById('connection-badge');
        const badgeText = document.getElementById('connection-text');
        if (badge && badgeText) {
          badge.className = 'badge badge-connected';
          badgeText.textContent = '● Connected to C Backend';
        }
      }
    } catch (_) {}

    // 2. Fetch authoritative slots
    await fetchSlots();
    await fetchQueue();
  } finally {
    if (refreshBtn) refreshBtn.disabled = false;
  }
}

// 3. Fetch slots from Authoritative C Backend
async function fetchSlots() {
  const badge = document.getElementById('connection-badge');
  const badgeText = document.getElementById('connection-text');

  try {
    const res = await fetch('/api/slots', { cache: 'no-cache', headers: operatorHeaders(false) });
    if (!res.ok) throw new Error(`HTTP Error ${res.status}`);
    const data = await res.json();

    if (badge && badgeText) {
      badge.className = 'badge badge-connected';
      badgeText.textContent = '● Connected to C Backend';
    }

    // Update top counter metrics
    const totalEl = document.getElementById('stat-total');
    const availEl = document.getElementById('stat-available');
    const occEl = document.getElementById('stat-occupied');
    const emergEl = document.getElementById('stat-emergency');

    if (totalEl) totalEl.textContent = data.total;
    if (availEl) availEl.textContent = data.available;
    if (occEl) occEl.textContent = data.occupied;
    if (emergEl) emergEl.textContent = data.emergency;

    allSlots = data.slots || [];
    renderSlots(allSlots);
  } catch (err) {
    if (badge && badgeText) {
      badge.className = 'badge badge-disconnected';
      badgeText.textContent = '○ C Backend Disconnected';
    }
    console.error('Failed to fetch /api/slots:', err);
  }
}

// 4. Render slots into the grid
function renderSlots(slots) {
  const container = document.getElementById('slots-container');
  if (!container) return;

  const zoneFilter = document.getElementById('filter-zone')?.value || 'ALL';
  const stateFilter = document.getElementById('filter-state')?.value || 'ALL';

  const filtered = slots.filter(s => {
    if (zoneFilter !== 'ALL' && s.zone !== zoneFilter) return false;
    if (stateFilter !== 'ALL' && s.state !== stateFilter) return false;
    return true;
  });

  if (filtered.length === 0) {
    container.innerHTML = `<div class="loading-spinner">No parking slots match the selected filters.</div>`;
    return;
  }

  container.innerHTML = filtered.map(s => {
    let cardClass = 'slot-available';
    if (s.state === 'OCCUPIED') cardClass = 'slot-occupied';
    else if (s.state === 'RESERVED') cardClass = 'slot-reserved';
    else if (s.state === 'EMERGENCY_RESERVED') cardClass = 'slot-emergency';
    else if (s.state === 'OUT_OF_SERVICE') cardClass = 'slot-oos';

    let pillClass = 'pill-4w';
    if (s.category === '2W') pillClass = 'pill-2w';
    else if (s.is_emergency) pillClass = 'pill-emerg';

    return `
      <div class="slot-card ${cardClass}" id="slot-${s.id}">
        <div class="slot-header">
          <span class="slot-id">Slot #${s.id}</span>
          <span class="slot-zone">${s.zone}</span>
        </div>
        <div class="slot-meta">
          <span class="type-pill ${pillClass}">${s.category} • ${s.type}</span>
          <span>📍 ${s.distance}m</span>
        </div>
        <div class="slot-state-badge">${s.state}</div>
        ${s.state === 'OCCUPIED' ? `
          <div class="occupied-plate-box">
            <span>🚘 ${operatorToken ? (s.occupied_plate || 'PARKED') : 'OCCUPIED'}</span>
            ${operatorToken ? `<button class="btn-danger-sm" type="button" onclick="quickExit(${s.id})">Exit</button>` : ''}
          </div>
        ` : ''}
        ${s.state === 'RESERVED' ? `
          <div class="occupied-plate-box reservation-details">
            <span>🔒 ${operatorToken ? (s.reserved_plate || 'RESERVED') : 'RESERVED'}<br><span class="reservation-countdown">${formatReservationTime(s.reservation_expiry)}</span></span>
          </div>
        ` : ''}
        ${operatorToken && s.state === 'AVAILABLE' ? `<button class="btn-secondary slot-service-btn" type="button" onclick="setSlotService(${s.id}, false)">Disable Slot</button>` : ''}
        ${operatorToken && s.state === 'OUT_OF_SERVICE' ? `<button class="btn-primary slot-service-btn" type="button" onclick="setSlotService(${s.id}, true)">Enable Slot</button>` : ''}
      </div>
    `;
  }).join('');
}

async function setSlotService(slotId, enabled) {
  if (!operatorToken) return;
  try {
    const res = await fetch('/api/operator/slot-service', {
      method: 'POST', headers: operatorHeaders(true),
      body: JSON.stringify({ slot_id: slotId, enabled })
    });
    const data = await res.json();
    if (!res.ok) return showNotification('operator-feedback', `✖ ${data.message || data.error || 'Unable to update slot'}`, 'error');
    showNotification('operator-feedback', `✓ Slot #${slotId} is now ${data.state}`, 'success');
    await fetchSlots(); await fetchOperatorDashboard();
  } catch (err) { showNotification('operator-feedback', `✖ ${err.message}`, 'error'); }
}

// 5. Filter slots on select change
function filterSlots() {
  renderSlots(allSlots);
}

// 6. Handle Park Form Submission (Entry)
async function handleParkSubmit(e) {
  e.preventDefault();
  const parkBtn = document.getElementById('park-btn');
  const plateInput = document.getElementById('park-plate');
  const plate = plateInput.value.trim().slice(0, 10);
  const type = document.getElementById('park-type').value;
  const zone = document.getElementById('park-zone').value;

  // Prevent double-click & show loading state
  if (parkBtn) {
    parkBtn.disabled = true;
    parkBtn.textContent = 'Processing...';
  }

  try {
    const res = await fetch('/api/park', {
      method: 'POST',
      headers: operatorHeaders(true),
      body: JSON.stringify({ plate, vehicle_type: type, zone })
    });
    const data = await res.json();

    if (res.ok && data.success) {
      showNotification('park-feedback',
        `✔ Success: Vehicle [${plate}] parked in Slot #${data.slot_id} (${data.zone}, ${data.distance}m).`,
        'success'
      );
      plateInput.value = ''; // Clear plate input, preserves vehicle/zone selects
      await fetchSlots(); // Immediate refresh from C backend
    } else {
      showNotification('park-feedback',
        `✖ Failed: ${data.message || data.error || 'Allocation rejected'}`,
        'error'
      );
    }
  } catch (err) {
    showNotification('park-feedback', `✖ Request Error: ${err.message}`, 'error');
  } finally {
    if (parkBtn) {
      parkBtn.disabled = false;
      parkBtn.textContent = 'Park Vehicle';
    }
  }
}


function formatReservationTime(expiry) {
  if (!expiry) return 'Reserved';
  const seconds = Math.max(0, Number(expiry) - Math.floor(Date.now() / 1000));
  const m = Math.floor(seconds / 60);
  const sec = seconds % 60;
  return seconds > 0 ? `Expires in ${m}:${String(sec).padStart(2, '0')}` : 'Expiring...';
}

async function reservationRequest(url, plate, successPrefix) {
  const cleanPlate = plate.trim().slice(0, 10);
  try {
    const res = await fetch(url, { method:'POST', headers:operatorHeaders(true), body:JSON.stringify({plate: cleanPlate}) });
    const data = await res.json();
    if (res.ok && data.success) {
      showNotification('reserve-feedback', `✔ ${successPrefix}: ${data.message} (Slot #${data.slot_id})`, 'success');
      document.getElementById('reservation-action-plate').value = '';
      await fetchSlots();
      await fetchUserInputs();
    } else {
      showNotification('reserve-feedback', `✖ ${data.message || data.error || 'Request failed'}`, 'error');
      await fetchUserInputs();
    }
  } catch (err) { showNotification('reserve-feedback', `✖ Request Error: ${err.message}`, 'error'); }
}

async function handleReserveSubmit(e) {
  e.preventDefault();
  const btn=document.getElementById('reserve-btn');
  const plateEl=document.getElementById('reserve-plate');
  const payload={ plate:plateEl.value.trim().slice(0, 10), vehicle_type:document.getElementById('reserve-type').value, zone:document.getElementById('reserve-zone').value };
  btn.disabled=true; btn.textContent='Reserving...';
  try {
    const res=await fetch('/api/reserve',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(payload)});
    const data=await res.json();
    if (res.ok && data.success) {
      showNotification('reserve-feedback', `✔ Reserved Slot #${data.slot_id} (${data.zone}, ${data.distance}m) for 10 minutes.`, 'success');
      document.getElementById('reservation-action-plate').value=payload.plate;
      plateEl.value=''; await fetchSlots();
      await fetchUserInputs();
    } else {
      showNotification('reserve-feedback', `✖ ${data.message || data.error || 'Reservation failed'}`, 'error');
      await fetchUserInputs();
    }
  } catch(err) { showNotification('reserve-feedback', `✖ Request Error: ${err.message}`, 'error'); }
  finally { btn.disabled=false; btn.textContent='Reserve Nearest Slot'; }
}

function checkInReservation() {
  const plate=document.getElementById('reservation-action-plate').value.trim().slice(0, 10);
  if (!plate) return showNotification('reserve-feedback','✖ Enter the reserved vehicle number first.','error');
  reservationRequest('/api/checkin',plate,'Checked in');
}
function cancelReservation() {
  const plate=document.getElementById('reservation-action-plate').value.trim().slice(0, 10);
  if (!plate) return showNotification('reserve-feedback','✖ Enter the reserved vehicle number first.','error');
  reservationRequest('/api/reservation/cancel',plate,'Cancelled');
}


async function fetchQueue() {
  try {
    if(!operatorToken) return; const res=await fetch('/api/queue',{cache:'no-cache',headers:operatorHeaders(false)}); if(!res.ok) return;
    const data=await res.json(); const badge=document.getElementById('queue-count-badge');
    if(badge) badge.textContent=`${data.count} waiting`;
    const list=document.getElementById('queue-list'); if(!list) return;
    if(!data.entries || data.entries.length===0){list.innerHTML='<div class="form-hint">No vehicles waiting.</div>';return;}
    list.innerHTML=data.entries.map(e=>`<div class="queue-row"><span class="queue-position">#${e.position}</span><span class="queue-plate">${e.plate}</span><span>${e.category}</span><span>${e.zone}</span></div>`).join('');
  } catch(err) { console.error('Failed to fetch queue:',err); }
}

async function handleQueueJoin(e) {
  e.preventDefault(); const plate=document.getElementById('queue-plate').value.trim().slice(0, 10);
  const payload={plate,vehicle_type:document.getElementById('queue-type').value,zone:document.getElementById('queue-zone').value};
  try { const res=await fetch('/api/queue/join',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(payload)}); const data=await res.json();
    if(res.ok&&data.success){
      showNotification('queue-feedback',`✔ Joined waiting queue at position #${data.position}.`,'success');
      document.getElementById('queue-action-plate').value=plate;
      document.getElementById('queue-plate').value='';
      await fetchQueue();
      await fetchUserInputs();
    } else {
      showNotification('queue-feedback',`✖ ${data.message||data.error||'Unable to join queue'}`,'error');
      await fetchUserInputs();
    }
  } catch(err){showNotification('queue-feedback',`✖ Request Error: ${err.message}`,'error');}
}

async function checkQueueStatus() {
  const plate=document.getElementById('queue-action-plate').value.trim().slice(0, 10); if(!plate)return showNotification('queue-feedback','✖ Enter your vehicle number first.','error');
  try {const res=await fetch('/api/queue/status',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({plate})});const data=await res.json();
    if(res.ok&&data.in_queue) showNotification('queue-feedback',`⏳ Your current queue position is #${data.position}.`,'success');
    else if(res.ok&&data.promoted){showNotification('queue-feedback',`✔ A slot is now reserved for you: Slot #${data.slot_id}. Please check in before the reservation expires.`,'success');await fetchSlots();}
    else showNotification('queue-feedback',`✖ ${data.message||'Vehicle is not in the queue.'}`,'error');
    await fetchUserInputs();
  }catch(err){showNotification('queue-feedback',`✖ Request Error: ${err.message}`,'error');}
}

async function leaveQueue() {
  const plate=document.getElementById('queue-action-plate').value.trim().slice(0, 10); if(!plate)return showNotification('queue-feedback','✖ Enter your vehicle number first.','error');
  try {const res=await fetch('/api/queue/leave',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({plate})});const data=await res.json();
    if(res.ok){showNotification('queue-feedback','✔ Removed from waiting queue.','success');document.getElementById('queue-action-plate').value='';await fetchQueue();await fetchUserInputs();}
    else {showNotification('queue-feedback',`✖ ${data.message||'Unable to leave queue'}`,'error');await fetchUserInputs();}
  }catch(err){showNotification('queue-feedback',`✖ Request Error: ${err.message}`,'error');}
}

// 7. Handle Exit Form Submission
async function handleExitSubmit(e) {
  e.preventDefault();
  const exitBtn = document.getElementById('exit-btn');
  const exitInput = document.getElementById('exit-input');
  const input = exitInput.value.trim().slice(0, 10);

  // Prevent double-click & show loading state
  if (exitBtn) {
    exitBtn.disabled = true;
    exitBtn.textContent = 'Processing...';
  }

  const isNumeric = /^\d+$/.test(input);
  const payload = isNumeric ? { slot_id: parseInt(input, 10) } : { plate: input };

  try {
    const res = await fetch('/api/exit', {
      method: 'POST',
      headers: operatorHeaders(true),
      body: JSON.stringify(payload)
    });
    const data = await res.json();

    if (res.ok && data.success) {
      showNotification('exit-feedback',
        `✔ Success: Slot #${data.slot_id} released and is now AVAILABLE.`,
        'success'
      );
      exitInput.value = ''; // Clear exit input
      await fetchSlots(); // Immediate refresh from C backend
    } else {
      showNotification('exit-feedback',
        `✖ Failed: ${data.message || data.error || 'Vehicle exit failed'}`,
        'error'
      );
    }
  } catch (err) {
    showNotification('exit-feedback', `✖ Request Error: ${err.message}`, 'error');
  } finally {
    if (exitBtn) {
      exitBtn.disabled = false;
      exitBtn.textContent = 'Exit Vehicle';
    }
  }
}

// 8. Quick Exit directly from a slot card
async function quickExit(slotId) {
  try {
    const res = await fetch('/api/exit', {
      method: 'POST',
      headers: operatorHeaders(true),
      body: JSON.stringify({ slot_id: slotId })
    });
    const data = await res.json();
    if (res.ok && data.success) {
      showNotification('exit-feedback', `✔ Quick Exit: Slot #${slotId} released and is now AVAILABLE.`, 'success');
      await fetchSlots(); // Immediate refresh from C backend
    } else {
      showNotification('exit-feedback', `✖ Exit failed: ${data.message || data.error}`, 'error');
    }
  } catch (err) {
    showNotification('exit-feedback', `✖ Request Error: ${err.message}`, 'error');
  }
}

// 9. User Input Activity (Excel Logging & Export)
async function fetchUserInputs() {
  try {
    const res = await fetch('/api/user-inputs?t=' + Date.now(), { cache: 'no-store' });
    if (!res.ok) return;
    const data = await res.json();
    const tbody = document.getElementById('user-inputs-tbody');
    if (!tbody) return;
    if (!data.entries || data.entries.length === 0) {
      tbody.innerHTML = '<tr><td colspan="7" style="padding: 12px; text-align: center; color: #888;">No user inputs recorded yet. Perform a reservation or queue action above to see data log here in real time.</td></tr>';
      return;
    }
    tbody.innerHTML = data.entries.slice().reverse().map(e => `
      <tr style="border-bottom: 1px solid rgba(255,255,255,0.06);">
        <td style="padding: 8px 10px; white-space: nowrap;">${e.timestamp}</td>
        <td style="padding: 8px 10px;"><span class="badge badge-subtle">${e.action}</span></td>
        <td style="padding: 8px 10px; font-weight: bold;">${e.plate}</td>
        <td style="padding: 8px 10px;">${e.type || '-'}</td>
        <td style="padding: 8px 10px;">${e.zone || '-'}</td>
        <td style="padding: 8px 10px;"><span style="color: ${e.status === 'SUCCESS' ? '#4caf50' : e.status === 'IN_QUEUE' ? '#2196f3' : '#f44336'}; font-weight: 500;">${e.status}</span></td>
        <td style="padding: 8px 10px;">${e.details || '-'}</td>
      </tr>
    `).join('');
  } catch (err) {
    console.error('Failed to fetch user inputs:', err);
  }
}

function downloadUserInputsExcel() {
  const url = '/api/user-inputs/export?t=' + Date.now();
  const a = document.createElement('a');
  a.href = url;
  a.download = 'user_inputs.csv';
  document.body.appendChild(a);
  a.click();
  document.body.removeChild(a);
  showNotification('user-inputs-feedback', '✔ Downloaded fresh user_inputs.csv (Excel spreadsheet).', 'success');
}

async function clearUserInputs() {
  if (!confirm('Are you sure you want to clear all previous user input records? New inputs from now onwards will be logged fresh.')) {
    return;
  }
  try {
    const res = await fetch('/api/user-inputs/clear', { method: 'POST', cache: 'no-store' });
    const data = await res.json();
    if (res.ok && data.success) {
      showNotification('user-inputs-feedback', '✔ Cleared all previous data. Logging fresh from now onwards.', 'success');
      await fetchUserInputs();
    } else {
      showNotification('user-inputs-feedback', '✖ Failed to clear user inputs.', 'error');
    }
  } catch (err) {
    showNotification('user-inputs-feedback', '✖ Request error: ' + err.message, 'error');
  }
}

// 10. Auto-start on DOM ready with 3s polling
document.addEventListener('DOMContentLoaded', () => {
  applyOperatorUI();
  fetchSlots();
  fetchQueue();
  fetchUserInputs();
  setInterval(() => {
    fetchSlots();
    fetchUserInputs();
    if (operatorToken) {
      fetchQueue();
      fetchOperatorDashboard();
    }
  }, 3000);
});
