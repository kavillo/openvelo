// The script of the phone page (ov_upload_page.inc), run by Node with a made-up page and network: sending routes.
//   make phone-script-test      (needs node; not part of `make check`)
// SPDX-License-Identifier: GPL-3.0-or-later
const assert = require('assert'), fs = require('fs');
const IDS = [...'rfbmghqnkcoswde'];                       // the ids the script uses as globals

// a field of the page: the value follows defaultValue until somebody types
function field(props) {
    let typed, first = '';
    return { ...props, get value() { return typed ?? first; }, set value(v) { typed = v; },
             get defaultValue() { return first; }, set defaultValue(v) { first = v; }, append() {} };
}

// the names: fields only for what exists, with the names in use; only the changed ones are sent
async function names(html, list, ok, type) {
    const src = html.split('<script>')[1].split('</script>')[0], el = {}, made = [], sent = [];
    for (const i of IDS) el[i] = field({ textContent: '', files: [] });
    Object.assign(el.n, { name: 'name' });
    el.c.disabled = true;
    const document = { createElement: (tag) => { const x = field({ tag, textContent: '' }); made.push(x); return x; } };
    const fetch = async (url, o) => {
        if (url === '/names') { if (list === null) throw new Error('network'); return { ok: true, text: async () => list }; }
        if (url === '/rides') return { text: async () => '' };
        assert.strictEqual(url, '/profile');
        sent.push(o.body);
        return { ok, text: async () => 'reply' };
    };
    new Function(...IDS, 'fetch', 'document', src)(...IDS.map((i) => el[i]), fetch, document);
    await new Promise((r) => setTimeout(r, 5));
    const inputs = [el.n, ...made.filter((x) => x.tag === 'input')], labels = made.filter((x) => x.tag === 'label').map((x) => x.textContent);
    if (type) { type(inputs); await el.c.onclick(); await el.c.onclick(); }
    return { sent, labels, values: inputs.map((x) => x.value), el };
}

async function send(html, names, replies) {               // reply: [ok, text], or null when the network is gone
    const src = html.split('<script>')[1].split('</script>')[0], el = {}, urls = [];
    for (const i of IDS) el[i] = { textContent: '', value: '', files: [] };
    const fetch = async (url) => {
        if (url === '/rides' || url === '/names') return { ok: true, text: async () => '' };
        assert(el.b.disabled, 'the button works while files are sent');
        urls.push(url.replace(/t=\d+/, 't=T'));
        const r = replies[urls.length - 1];
        if (!r) throw new Error('network');
        return { ok: r[0], text: async () => r[1] };
    };
    new Function(...IDS, 'fetch', src)(...IDS.map((i) => el[i]), fetch);
    el.f.files = names.map((name) => ({ name }));
    await el.b.onclick();
    assert(!el.b.disabled);
    return [el.m.textContent, urls];
}

(async () => {
    const texts = [['Scegli un file GPX', 'Percorsi ricevuti', 'Invio non riuscito'], ['Choose a GPX file', 'Routes received', 'Sending failed']];
    for (const [k, [choose, received, failed]] of texts.entries()) {
        const html = fs.readFileSync(process.argv[2 + k], 'utf8');
        assert.deepStrictEqual(await send(html, [], []), [choose, []]);
        assert.deepStrictEqual(await send(html, ['a b.gpx'], [[true, 'fine']]), ['fine\n', ['/upload?t=T&i=1&n=1&name=a%20b.gpx']]);
        assert.deepStrictEqual((await send(html, ['a.gpx'], [[false, 'bad']]))[0], 'bad\n');
        assert.deepStrictEqual((await send(html, ['a.gpx', 'b.gpx'], [[true, 'x'], [true, 'x']]))[0], received + ': 2/2\n');
        const [text, urls] = await send(html, ['a.gpx', 'b&c.gpx', 'd.gpx'], [[true, 'x'], [false, 'bad'], null]);
        assert.strictEqual(text, `${received}: 1/3\nb&c.gpx: bad\nd.gpx: ${failed}\n`);   // a bad file does not stop the others
        assert.strictEqual(urls[1], '/upload?t=T&i=2&n=3&name=b%26c.gpx');
    }
    const LIST = 'name=Mario\nb0=La mia bici\na0=Strada\na1=A = <b>\n';
    for (const [k, [bike, act, none]] of [['Bici', 'Attivit\u00e0', 'Nessun nome cambiato'], ['Bike', 'Activity', 'No name changed']].entries()) {
        const html = fs.readFileSync(process.argv[2 + k], 'utf8');
        let p = await names(html, LIST, true);
        assert.deepStrictEqual(p.labels, [bike + ' 1', act + ' 1', act + ' 2']);
        assert.deepStrictEqual(p.values, ['Mario', 'La mia bici', 'Strada', 'A = <b>']);
        assert(!p.el.c.disabled);
        p = await names(html, LIST, true, (x) => { x[1].value = 'Rossa'; x[2].value = ' '; });   // saved once, then nothing is left to send
        assert.deepStrictEqual([p.sent, p.values[2], p.el.o.textContent], [['b0=Rossa'], 'Strada', none]);
        p = await names(html, LIST, false, (x) => { x[3].value = 'B'; });                        // refused: it can be sent again
        assert.deepStrictEqual(p.sent, ['a1=B', 'a1=B']);
        p = await names(html, null, true);
        assert(p.el.c.disabled && p.el.o.textContent && p.el.r.innerHTML);                      // the rides are listed all the same
    }
    console.log('PASS: script of the phone page');
})().catch((e) => { console.error(e); process.exit(1); });
