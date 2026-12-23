// One snapshot in Qt's isolated application world. Only return display fields
// and item IDs. Never forward an entire accessible label (it may include mail).
(target => {
    if (!['https://outlook.cloud.microsoft', 'https://outlook.office.com',
           'https://outlook.office365.com'].includes(location.origin)) return null;

    const clean = text => (text || '').replace(/[\u200e\u200f\u202a-\u202e\u2066-\u2069]/g, '')
        .replace(/\s+/g, ' ').trim();
    const fields = row => Array.from(row.querySelectorAll('span, div, [dir="auto"]'))
        .filter(el => !el.childElementCount && !el.closest('[aria-hidden="true"], button'))
        .map(el => clean(el.textContent)).filter(text => text && text.length < 512);
    const label = row => clean(row.getAttribute('aria-label') || row.getAttribute('title'));
    // A tray click can arrive before the next snapshot. Prefer the stable
    // Outlook ID. For alerts without one, require a unique rendered match.
    if (target?.id) {
        const attr = target.calendar ? 'data-calitemid' : 'data-convid';
        const selector = target.calendar ? '[data-calitemid]' : '[data-convid][data-focusable-row]';
        for (const row of document.querySelectorAll(selector)) {
            if (row.getAttribute(attr) === target.id) {
                row.click();
                return true;
            }
        }
        return false;
    }
    const matches = new Map();
    const select = () => {
        if (matches.size !== 1) return false;
        matches.values().next().value.click();
        return true;
    };
    const items = [];
    const seen = new Set();

    if (/^\/mail(?:\/\d+)?\/(?:inbox\/?)?(?:id\/[^/]+\/?)?$/i.test(location.pathname)) {
        if (target?.calendar) return false;
        for (const row of document.querySelectorAll('[data-convid][data-focusable-row]')) {
            const id = row.getAttribute('data-convid');
            if (!id || seen.has(id)) continue;
            const position = Number(row.getAttribute('aria-posinset'));
            if (!target && position > 5 && !items.length) return null;
            if (!target && position > 5) continue; // A scrolled, virtualized list may omit the newest rows.
            const header = label(row).replace(/^(?:(?:Unread|Read|Has attachments?|High importance|Flagged|External|Replied|Forwarded)[, ]+)+/i, '');
            const parts = fields(row).filter(text => !/^\d{1,2}:\d{2}/.test(text));
            const prefix = value => parts.filter(text => value === text || value.startsWith(text + ' ') ||
                value.startsWith(text + ', ')).sort((a, b) => b.length - a.length)[0];
            const first = prefix(header);
            if (!first) continue;
            const second = prefix(header.slice(first.length).replace(/^[, ]+/, ''));
            if (!second || first === second) continue;
            if (target) {
                if (first + ' — ' + second === clean(target.label)) matches.set(id, row);
                continue;
            }
            seen.add(id);
            items.push({id, label: first + ' — ' + second});
            if (items.length === 5) break;
        }
        return target ? select() : {kind: 'mail', items};
    }

    const day = location.pathname.match(/^\/calendar(?:\/\d+)?\/view\/day(?:\/(\d{4})\/(\d{1,2})\/(\d{1,2}))?\/?$/i);
    if (!day || (target && !target.calendar)) return target ? false : null;
    const date = day[1] ? new Date(+day[1], +day[2] - 1, +day[3]) : new Date();
    for (const row of document.querySelectorAll('[data-calitemid]')) {
        const id = row.getAttribute('data-calitemid');
        if (!id || seen.has(id)) continue;
        const description = label(row) || label(row.querySelector('[aria-label]') || row);
        if (/\b(all.day|cancelled|canceled|declined)\b/i.test(description)) continue;
        const parts = fields(row);
        const clock = /\b([01]?\d|2[0-3]):([0-5]\d)(?:\s*([ap]m)\b)?/i;
        const start = row.querySelector('time[datetime]')?.getAttribute('datetime');
        let when;
        if (start && /^\d{4}-\d\d-\d\dT/.test(start)) {
            when = new Date(start);
        } else {
            const match = clock.exec(description) || clock.exec(parts.join(' '));
            if (!match) continue;
            const period = match[3]?.toLowerCase();
            const hour = period ? (+match[1] % 12) + (period === 'pm' ? 12 : 0) : +match[1];
            when = new Date(date);
            when.setHours(hour, +match[2], 0, 0);
        }
        if (!Number.isFinite(when.getTime())) continue;
        const subject = clean(row.querySelector('[data-subject]')?.getAttribute('data-subject')) ||
            parts.find(part => !clock.test(part) && description.includes(part) && !/^(busy|free|tentative|private|meeting)$/i.test(part)) ||
            description.split(clock)[0].replace(/(?:\s+(?:from|at))?[, –-]*$/i, '').trim();
        seen.add(id);
        if (target && subject === clean(target.label) && when.getTime() === target.start)
            matches.set(id, row);
        items.push({id, label: subject || 'Calendar event', start: when.getTime()});
    }
    return target ? select() : {kind: 'calendar', items};
})
