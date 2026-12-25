const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const read = new vm.Script(fs.readFileSync(__dirname + '/../src/session.js', 'utf8'));
function snapshot(pathname, rows, origin = 'https://outlook.cloud.microsoft', target) {
    return read.runInNewContext({
        location: {origin, pathname},
        document: {querySelectorAll: () => rows}
    })(target);
}
function row(attrs, fields) {
    return {
        getAttribute: name => attrs[name] ?? null,
        querySelector: selector => selector === 'time[datetime]' && attrs.datetime
            ? {getAttribute: () => attrs.datetime} : null,
        querySelectorAll: () => fields.map(textContent => ({textContent, closest: () => null}))
    };
}
const message = row({'data-convid':'a/b', 'aria-posinset':'1',
    'aria-label':'Unread Has attachments Sam Lee Review 10:35 AM private preview'},
    ['Sam Lee','Review','10:35 AM','private preview']);
const mail = snapshot('/mail/0/inbox/', [message,message]);
assert.equal(mail.kind, 'mail');
assert.equal(mail.items.length, 1);
assert.equal(mail.items[0].label, 'Sam Lee — Review');
assert(!JSON.stringify(mail).includes('preview'));
assert.equal(snapshot('/mail/0/sentitems/', [message]), null);
assert.equal(snapshot('/mail/', [message], 'https://example.org'), null);
const old = row({'data-convid':'2','aria-posinset':'20','aria-label':'Ada Update'}, ['Ada','Update']);
assert.equal(snapshot('/mail/', [old]), null);
const meeting = row({'data-calitemid':'event', 'aria-label':'Design review, from 1:30 PM to 2:00 PM'},
    ['Design review','1:30 PM']);
const cancelled = row({'data-calitemid':'other','aria-label':'Canceled: Sync 13:30'}, ['Sync']);
const midnight = row({'data-calitemid':'next','aria-label':'On call, 12:15 AM'}, ['On call']);
const calendar = snapshot('/calendar/view/day/2026/12/22', [meeting,meeting,cancelled,midnight]);
assert.equal(calendar.items.length, 2);
assert.equal(calendar.items[0].label, 'Design review');
assert.equal(calendar.items[0].start, new Date(2026,11,22,13,30).getTime());
assert.equal(calendar.items[1].start, new Date(2026,11,22,0,15).getTime());
assert.equal(snapshot('/calendar/view/week', [meeting]).unrecognized, true);
assert.equal(snapshot('/calendar/view/week', [cancelled]), null);
assert.equal(calendar.unrecognized, false);
assert.equal(mail.unrecognized, false);
assert.equal(snapshot('/mail/', []).unrecognized, false);
const renamed = row({'aria-label':'Unread Sam Lee Review 10:35 AM private preview'}, ['Sam Lee','Review']);
assert.equal(snapshot('/mail/', [renamed]).unrecognized, true);
const timed = row({'data-calitemid':'iso', datetime:'2026-12-22T18:00:00Z', 'aria-label':'Check-in'}, ['Check-in']);
assert.equal(snapshot('/calendar/view/day', [timed]).items[0].start, Date.parse('2026-12-22T18:00:00Z'));

// Row shapes seen in Outlook on 2026-12-25.
const inbox = (label, fields) => snapshot('/mail/', [row({'data-convid':'x','aria-label':label}, fields)]).items;
assert.equal(inbox('Unread External sender Sam Lee Trip notice. 7:02 AM private preview',
    ['External','Sam Lee','Trip notice.','7:02 AM','private preview'])[0].label, 'Sam Lee — Trip notice.');
assert.equal(inbox('Collapsed Has attachments Marked as important by Copilot External sender Sam Lee Plan Thu 12:08 PM private preview',
    ['External','Sam Lee','Plan','Thu 12:08 PM','private preview'])[0].label, 'Sam Lee — Plan');
assert.equal(inbox('Unread Someone else Thu 12:08 PM private preview', ['Sam Lee','Thu 12:08 PM','private preview']).length, 0);
const dated = row({'data-calitemid':'dated',
    'aria-label':'Plan, part 2, 1:00 PM to 1:30 PM, Friday, December 25, 2026, Room 9:15, By Lee, Sam, Busy, Recurring event'}, ['Plan, part 2']);
const holiday = row({'data-calitemid':'off',
    'aria-label':'Break, all day event, Thursday, December 24, 2026 to Thursday, December 31, 2026, Free'}, ['Dec 24','Break']);
for (const path of ['/calendar/view/workweek', '/calendar/view/week/2026/12/21', '/calendar/view/day/2026/12/25']) {
    const {items} = snapshot(path, [holiday, dated]);
    assert.equal(items.length, 1);
    assert.equal(items[0].label, 'Plan, part 2');
    assert.equal(items[0].start, new Date(2026,11,25,13).getTime());
}
const icon = row({'data-calitemid':'icon',
    'aria-label':'Exam icon, Test, 7:30 AM to 8:00 AM, Friday, December 25, 2026, Busy'}, []);
icon.textContent = 'Test Room 4';
assert.equal(snapshot('/calendar/view/workweek', [icon]).items[0].label, 'Test');
icon.textContent = 'Exam icon, Test Room 4';
assert.equal(snapshot('/calendar/view/workweek', [icon]).items[0].label, 'Exam icon, Test');

let clicks = 0;
message.click = () => ++clicks;
const select = (rows, target, path = '/mail/') => snapshot(path, rows, undefined, target);
assert.equal(select([message], {id: 'a/b'}), true);
assert.equal(select([message], {id: 'absent', label: 'Sam Lee — Review'}), false);
const alert = {label: 'Sam Lee — Review'};
assert.equal(select([message], alert), true);
const duplicate = row({'data-convid':'other','aria-label':'Sam Lee Review'}, ['Sam Lee','Review']);
assert.equal(select([message, duplicate], alert), false);
assert.equal(select([message], {...alert, calendar:true}), false);
assert.equal(clicks, 2);
meeting.click = () => ++clicks;
const reminder = {calendar:true, label:'Design review', start:calendar.items[0].start};
assert.equal(select([meeting], reminder, '/calendar/view/day/2026/12/22'), true);
assert.equal(select([meeting], reminder, '/calendar/view/day/2026/12/23'), false);
assert.equal(select([meeting], {calendar:true, id:'event'}, '/calendar/view/week'), true);
assert.equal(clicks, 4);
