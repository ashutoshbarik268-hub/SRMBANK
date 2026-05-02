/* ──────────────────────────────────────────────────
   SRM BANK — app.js
   Frontend logic for Online Banking System
────────────────────────────────────────────────── */

const API = 'http://localhost:8081';

// ── Tab Navigation ────────────────────────────────

const tabTitles = {
    dashboard: 'Dashboard',
    create:    'Open Account',
    deposit:   'Deposit Money',
    withdraw:  'Withdraw Money',
    transfer:  'Fund Transfer',
    balance:   'Account Details',
};

function switchTab(tab) {
    document.querySelectorAll('.tab-pane').forEach(p => p.classList.remove('active'));
    document.querySelectorAll('.nav-item').forEach(n => n.classList.remove('active'));
    document.getElementById('tab-' + tab).classList.add('active');
    document.getElementById('nav-' + tab).classList.add('active');
    document.getElementById('page-title').textContent = tabTitles[tab] || tab;
    if (tab === 'dashboard') refreshDashboard();
    // Close sidebar on mobile
    if (window.innerWidth <= 768) {
        document.getElementById('sidebar').classList.remove('open');
    }
}

document.querySelectorAll('.nav-item').forEach(item => {
    item.addEventListener('click', e => {
        e.preventDefault();
        switchTab(item.dataset.tab);
    });
});

document.getElementById('menuBtn').addEventListener('click', () => {
    document.getElementById('sidebar').classList.toggle('open');
});

// ── Toast Notification ────────────────────────────

let toastTimer;
function showToast(msg, type = 'success') {
    const t = document.getElementById('toast');
    t.textContent = (type === 'success' ? '✅ ' : '❌ ') + msg;
    t.className = 'toast ' + type + ' show';
    clearTimeout(toastTimer);
    toastTimer = setTimeout(() => t.classList.remove('show'), 3500);
}

// ── Result Box ────────────────────────────────────

function showResult(id, msg, success = true) {
    const el = document.getElementById(id);
    el.textContent = (success ? '✅ ' : '❌ ') + msg;
    el.className = 'result-box ' + (success ? 'success' : 'error');
    el.classList.remove('hidden');
}

// ── API Helper ────────────────────────────────────

async function apiPost(endpoint, data) {
    const body = new URLSearchParams(data).toString();
    const res = await fetch(API + endpoint, {
        method: 'POST',
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body,
    });
    return res.json();
}

async function apiGet(endpoint) {
    const res = await fetch(API + endpoint);
    return res.json();
}

// ── Dashboard ─────────────────────────────────────

async function refreshDashboard() {
    try {
        const accounts = await apiGet('/api/accounts');

        // Stats
        const total   = accounts.length;
        const totalBal = accounts.reduce((s, a) => s + parseFloat(a.balance), 0);
        const savings  = accounts.filter(a => a.type === 'savings').length;
        const current  = accounts.filter(a => a.type === 'current').length;

        document.getElementById('stat-accounts').textContent = total;
        document.getElementById('stat-balance').textContent  = '₹' + totalBal.toLocaleString('en-IN', {minimumFractionDigits: 2, maximumFractionDigits: 2});
        document.getElementById('stat-savings').textContent  = savings;
        document.getElementById('stat-current').textContent  = current;

        // Table
        const tbody = document.getElementById('accounts-tbody');
        if (accounts.length === 0) {
            tbody.innerHTML = `<tr><td colspan="5" class="empty-row">No accounts yet. <a href="#" onclick="switchTab('create')">Create one →</a></td></tr>`;
            return;
        }

        tbody.innerHTML = accounts.map(a => `
            <tr>
                <td><span class="acc-badge">#${a.accNo}</span></td>
                <td><strong>${escHtml(a.name)}</strong></td>
                <td class="type-${a.type}">${a.type === 'savings' ? '💎 Savings' : '📋 Current'}</td>
                <td><strong style="color:var(--green)">₹${parseFloat(a.balance).toLocaleString('en-IN', {minimumFractionDigits:2, maximumFractionDigits:2})}</strong></td>
                <td>
                    <button class="btn btn-secondary btn-sm" onclick="quickView(${a.accNo})">View</button>
                </td>
            </tr>
        `).join('');
    } catch (err) {
        console.error('Dashboard error:', err);
    }
}

// ── Quick View Modal ──────────────────────────────

async function quickView(accNo) {
    try {
        const data = await apiGet('/api/account?accNo=' + accNo);
        if (!data.success) { showToast(data.message, 'error'); return; }

        const txns = data.transactions.map(t =>
            `<li class="txn-item">${escHtml(t)}</li>`
        ).join('');

        const html = `
            <div class="detail-hero" style="border-radius:12px;margin-bottom:1rem;">
                <div class="detail-avatar">${data.name[0].toUpperCase()}</div>
                <div class="detail-info">
                    <div class="detail-name">${escHtml(data.name)}</div>
                    <div class="detail-accno">Account #${data.accNo}</div>
                    <div class="detail-type-badge">${data.type === 'savings' ? '💎 Savings' : '📋 Current'}</div>
                </div>
                <div class="detail-balance-wrap">
                    <div class="detail-balance-label">Balance</div>
                    <div class="detail-balance">₹${parseFloat(data.balance).toLocaleString('en-IN',{minimumFractionDigits:2})}</div>
                </div>
            </div>
            <div class="txn-section" style="padding:0">
                <h3>Transaction History</h3>
                <ul class="txn-list" style="max-height:250px;overflow-y:auto">${txns || '<li class="txn-item">No transactions yet</li>'}</ul>
            </div>
        `;
        document.getElementById('modal-body').innerHTML = html;
        document.getElementById('modal-overlay').classList.remove('hidden');
    } catch (err) {
        showToast('Could not fetch account details', 'error');
    }
}

function closeModal() {
    document.getElementById('modal-overlay').classList.add('hidden');
}

// ── Create Account ────────────────────────────────

async function handleCreate(e) {
    e.preventDefault();
    const btn = e.target.querySelector('button[type="submit"]');
    setLoading(btn, true);

    const data = {
        name:    document.getElementById('create-name').value.trim(),
        balance: document.getElementById('create-balance').value,
        type:    document.getElementById('create-type').value,
    };

    try {
        const res = await apiPost('/api/create', data);
        if (res.success) {
            showResult('create-result', `${res.message} — Account No: #${res.accNo}`, true);
            showToast(`Account #${res.accNo} created!`, 'success');
            e.target.reset();
        } else {
            showResult('create-result', res.message, false);
            showToast(res.message, 'error');
        }
    } catch {
        showResult('create-result', 'Server error. Make sure the banking server is running.', false);
    } finally {
        setLoading(btn, false);
    }
}

// ── Deposit ───────────────────────────────────────

async function handleDeposit(e) {
    e.preventDefault();
    const btn = e.target.querySelector('button[type="submit"]');
    setLoading(btn, true);

    const data = {
        accNo:  document.getElementById('dep-accno').value,
        amount: document.getElementById('dep-amount').value,
    };

    try {
        const res = await apiPost('/api/deposit', data);
        showResult('deposit-result', res.message + (res.success ? ` | New Balance: ₹${parseFloat(res.balance).toLocaleString('en-IN',{minimumFractionDigits:2})}` : ''), res.success);
        if (res.success) { showToast(res.message, 'success'); e.target.reset(); }
        else showToast(res.message, 'error');
    } catch {
        showResult('deposit-result', 'Server error. Check if server is running.', false);
    } finally {
        setLoading(btn, false);
    }
}

// ── Withdraw ──────────────────────────────────────

async function handleWithdraw(e) {
    e.preventDefault();
    const btn = e.target.querySelector('button[type="submit"]');
    setLoading(btn, true);

    const data = {
        accNo:  document.getElementById('wd-accno').value,
        amount: document.getElementById('wd-amount').value,
    };

    try {
        const res = await apiPost('/api/withdraw', data);
        showResult('withdraw-result', res.message + (res.success ? ` | Remaining: ₹${parseFloat(res.balance).toLocaleString('en-IN',{minimumFractionDigits:2})}` : ''), res.success);
        if (res.success) { showToast(res.message, 'success'); e.target.reset(); }
        else showToast(res.message, 'error');
    } catch {
        showResult('withdraw-result', 'Server error. Check if server is running.', false);
    } finally {
        setLoading(btn, false);
    }
}

// ── Transfer ──────────────────────────────────────

async function handleTransfer(e) {
    e.preventDefault();
    const btn = e.target.querySelector('button[type="submit"]');
    setLoading(btn, true);

    const data = {
        fromAcc: document.getElementById('tr-from').value,
        toAcc:   document.getElementById('tr-to').value,
        amount:  document.getElementById('tr-amount').value,
    };

    try {
        const res = await apiPost('/api/transfer', data);
        showResult('transfer-result', res.message + (res.success ? ` | Your Balance: ₹${parseFloat(res.fromBalance).toLocaleString('en-IN',{minimumFractionDigits:2})}` : ''), res.success);
        if (res.success) { showToast(res.message, 'success'); e.target.reset(); }
        else showToast(res.message, 'error');
    } catch {
        showResult('transfer-result', 'Server error. Check if server is running.', false);
    } finally {
        setLoading(btn, false);
    }
}

// ── Balance / Account Details ─────────────────────

async function handleBalance(e) {
    e.preventDefault();
    const accNo = document.getElementById('bal-accno').value;
    const detail = document.getElementById('account-detail');

    try {
        const data = await apiGet('/api/account?accNo=' + accNo);
        if (!data.success) {
            showToast(data.message, 'error');
            detail.classList.add('hidden');
            return;
        }

        document.getElementById('detail-avatar').textContent = data.name[0].toUpperCase();
        document.getElementById('detail-name').textContent   = data.name;
        document.getElementById('detail-accno').textContent  = 'Account #' + data.accNo;
        document.getElementById('detail-type').textContent   = data.type === 'savings' ? '💎 Savings' : '📋 Current';
        document.getElementById('detail-balance').textContent = '₹' + parseFloat(data.balance).toLocaleString('en-IN', {minimumFractionDigits:2, maximumFractionDigits:2});

        const txnList = document.getElementById('txn-list');
        txnList.innerHTML = data.transactions.length
            ? data.transactions.map(t => `<li class="txn-item">${escHtml(t)}</li>`).join('')
            : '<li class="txn-item">No transactions recorded yet.</li>';

        detail.classList.remove('hidden');
    } catch {
        showToast('Server error. Make sure the banking server is running.', 'error');
    }
}

// ── Utilities ─────────────────────────────────────

function escHtml(str) {
    return String(str)
        .replace(/&/g, '&amp;')
        .replace(/</g, '&lt;')
        .replace(/>/g, '&gt;')
        .replace(/"/g, '&quot;');
}

function setLoading(btn, on) {
    const span = btn.querySelector('.btn-text');
    if (on) {
        btn.disabled = true;
        if (span) span.innerHTML = '<span class="spinner"></span> Processing...';
    } else {
        btn.disabled = false;
        if (span) span.textContent = btn.dataset.origText || span.textContent;
    }
}

// Save original button text
document.querySelectorAll('.btn .btn-text').forEach(s => {
    s.closest('.btn').dataset.origText = s.textContent;
});

// ── Init ──────────────────────────────────────────
refreshDashboard();
