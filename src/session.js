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
    // Rows that look like mail or timed events but cannot be read mean that
    // Outlook changed its page. Report that instead of an empty list.
    const looksLike = (selector, pattern) => Array.from(document.querySelectorAll(selector))
        .some(row => pattern.test(label(row)));

    if (/^\/mail(?:\/\d+)?\/(?:inbox\/?)?(?:id\/[^/]+\/?)?$/i.test(location.pathname)) {
        if (target?.calendar) return false;
        for (const row of document.querySelectorAll('[data-convid][data-focusable-row]')) {
            const id = row.getAttribute('data-convid');
            if (!id || seen.has(id)) continue;
            const position = Number(row.getAttribute('aria-posinset'));
            if (!target && position > 5 && !items.length) return null;
            if (!target && position > 5) continue; // A scrolled, virtualized list may omit the newest rows.
            // Labels start with changing states ("Unread External sender", "Marked
            // as ... by ..."). Find the sender and subject side by side instead.
            const header = label(row);
            const parts = fields(row).filter(text => !/^(?:\w+\.? )?\d{1,2}:\d{2}(?:\s*[ap]m)?$/i.test(text) &&
                !/^external$/i.test(text));
            let first, second;
            for (let i = 0; i < parts.length && !second; ++i) {
                first = parts[i];
                second = parts.slice(i + 1).find(text => text !== first &&
                    [' ', ', '].some(gap => (' ' + header + ' ').includes(' ' + first + gap + text + ' ')));
            }
            if (!second) continue;
            if (target) {
                if (first + ' — ' + second === clean(target.label)) matches.set(id, row);
                continue;
            }
            seen.add(id);
            items.push({id, label: first + ' — ' + second});
            if (items.length === 5) break;
        }
        if (target) return select();
        const unrecognized = !items.length && looksLike('[data-convid], [role="option"][aria-label]', /\b\d{1,2}:\d{2}\b/);
        return {kind: 'mail', items, unrecognized};
    }

    // Outlook replaces the requested day view with the user's saved view. Other
    // views are safe to read when each event label carries its own date.
    const view = location.pathname.match(/^\/calendar(?:\/\d+)?\/view\/(day|week|workweek|month)(?:\/(\d{4})\/(\d{1,2})\/(\d{1,2}))?\/?$/i);
    if (!view || (target && !target.calendar)) return target ? false : null;
    const day = view[1].toLowerCase() === 'day';
    const date = view[2] ? new Date(+view[2], +view[3] - 1, +view[4]) : new Date();
    const dated = /^(.*?), (\d{1,2}:\d{2}(?: [AP]M)?) to \d{1,2}:\d{2}(?: [AP]M)?, \w+day, (\w+ \d{1,2}, \d{4})\b/i;
    for (const row of document.querySelectorAll('[data-calitemid]')) {
        const id = row.getAttribute('data-calitemid');
        if (!id || seen.has(id)) continue;
        const description = label(row) || label(row.querySelector('[aria-label]') || row);
        if (/\b(all.day|cancelled|canceled|declined)\b/i.test(description)) continue;
        const parts = fields(row);
        const clock = /\b([01]?\d|2[0-3]):([0-5]\d)(?:\s*([ap]m)\b)?/i;
        const start = row.querySelector('time[datetime]')?.getAttribute('datetime');
        let when;
        const full = dated.exec(description);
        if (full) {
            when = new Date(full[3] + ' ' + full[2]);
        } else if (start && /^\d{4}-\d\d-\d\dT/.test(start)) {
            when = new Date(start);
        } else {
            if (!day) continue;
            const match = clock.exec(description) || clock.exec(parts.join(' '));
            if (!match) continue;
            const period = match[3]?.toLowerCase();
            const hour = period ? (+match[1] % 12) + (period === 'pm' ? 12 : 0) : +match[1];
            when = new Date(date);
            when.setHours(hour, +match[2], 0, 0);
        }
        if (!Number.isFinite(when.getTime())) continue;
        // Labels can start with an icon name that is not visible: "Exam icon, Test".
        let titled = full?.[1];
        const plain = titled?.replace(/^[^,]+ icon, /i, '');
        const visible = clean(row.textContent);
        if (plain && !visible.includes(titled) && visible.includes(plain)) titled = plain;
        const subject = clean(row.querySelector('[data-subject]')?.getAttribute('data-subject')) ||
            titled ||
            parts.find(part => !clock.test(part) && description.includes(part) && !/^(busy|free|tentative|private|meeting)$/i.test(part)) ||
            description.split(clock)[0].replace(/(?:\s+(?:from|at))?[, –-]*$/i, '').trim();
        seen.add(id);
        if (target && subject === clean(target.label) && when.getTime() === target.start)
            matches.set(id, row);
        items.push({id, label: subject || 'Calendar event', start: when.getTime()});
    }
    if (target) return select();
    const unrecognized = !items.length && looksLike('[data-calitemid], [data-calitemid] [aria-label], [role="button"][aria-label]',
        /^(?!.*\b(?:all.day|cancell?ed|declined)\b).*\b\d{1,2}:\d{2}\b.* to .*\b\d{1,2}:\d{2}\b/i);
    if (!day && !items.length && !unrecognized) return null;
    return {kind: 'calendar', items, unrecognized};
})
