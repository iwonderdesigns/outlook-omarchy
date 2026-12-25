const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const plugin = __dirname + '/../plugin/iwonderdesigns.outlook/';
const ctx = {};
vm.runInNewContext(fs.readFileSync(plugin + 'Snapshot.js', 'utf8'), ctx);
const row = {action: 'a'.repeat(32), time: 0, label: 'Taylor — <img src="file:///secret">'};
const data = {mail: [row], events: [{action: 'calendar', label: 'Team sync', time: 1797926400000}]};
const parsed = ctx.parse(JSON.stringify(data));
assert.equal(parsed.mail[0].title, 'Taylor');
assert.equal(parsed.mail[0].detail, '<img src="file:///secret">');
assert.equal(parsed.events[0].action, 'calendar');
assert.equal(parsed.inboxChanged, false);
assert.equal(ctx.parse(JSON.stringify({...data, inboxChanged: true})).inboxChanged, true);
assert.equal(ctx.parse('garbage'), null);
assert.equal(ctx.parse('x'.repeat(65537)), null);
for (const bad of [{action: 'quit'}, {action: 'open; exit'}, {action: 'https://example.com'},
                   {label: 'x'.repeat(161)}, {time: -1}, {time: 'abc'}])
    assert.equal(ctx.parse(JSON.stringify({...data, mail: [{...row, ...bad}]})), null);
assert.equal(ctx.parse(JSON.stringify({...data, mail: Array(6).fill(row)})), null);
const card = fs.readFileSync(plugin + 'OutlookCard.qml', 'utf8');
assert.match(card, /component Label: Text\s*\{\s*textFormat: Text.PlainText/);
assert.doesNotMatch(card, /tooltipText:.*modelData/);
