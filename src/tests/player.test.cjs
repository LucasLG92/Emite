const {test} = require('node:test');
const assert = require('node:assert/strict');
const vm = require('node:vm');
const script = require('node:fs').readFileSync(__dirname + '/../../data/lan/player.js', 'utf8');

function player(Hls) {
    const timers = new Map();
    const events = {};
    const video = {
        setAttribute() {},
        addEventListener(name, fn) { events[name] = fn; },
        canPlayType: () => 'maybe',
        play() { this.paused = false; this.ended = false; return Promise.resolve(); },
        pause() { this.paused = true; },
        removeAttribute(name) { delete this[name]; },
        load() {}, focus() {}
    };
    const button = {
        addEventListener(name, fn) { this[name] = fn; },
        setAttribute(name, value) { this[name] = value; },
        hasAttribute(name) { return name in this; },
        removeAttribute(name) { delete this[name]; },
        focus() {}
    };
    const fields = {button, '#action': {}, p: {}, h1: {}};
    const controls = {querySelector: key => fields[key]};
    const document = {documentElement:{}, baseURI:'http://localhost/test/', querySelector: key => ({video, '#controls':controls})[key]};
    vm.runInNewContext(script, {
        navigator:{language:'es'}, watchControls: () => ({reset() {}, playing() {}}),
        document, window:{Hls}, location:{hash:''}, URL,
        setTimeout(fn, delay) { timers.set(fn, delay); return fn; },
        clearTimeout(fn) { timers.delete(fn); }
    });
    button.click();
    return {video, button, controls, events, timers, timeout(expected = 15000) {
        assert.equal(timers.size, 1);
        const [[fn, delay]] = timers;
        assert.equal(delay, expected);
        fn();
    }};
}

test('the Linux live player requests eviction of played segments', () => {
    let options;
    player(class {
        static Events = {ERROR:'error'};
        static isSupported() { return true; }
        constructor(settings) { options = settings; }
        on() {}
        loadSource() {}
        attachMedia() {}
    });
    assert.equal(options.backBufferLength, 12);
});

test('releasing an ended stream clears the picture and allows a new connection', () => {
    const {events, video, controls, button, timers} = player();
    events.playing();
    video.ended = true;
    events.ended();
    assert.equal(video.src, undefined);
    assert.ok(video.hidden && !controls.hidden);
    assert.equal(timers.size, 0);
    button.click();
    events.playing();
    assert.equal(video.src, 'http://localhost/test/video.m3u8');
    assert.ok(!video.hidden && controls.hidden);
});

test('a stream that never starts offers retry', () => {
    const v = player();
    v.timeout(25000);
    assert.ok(v.video.hidden);
    assert.ok(!v.button.hasAttribute('aria-disabled'));
});

test('a stalled stream expires but a deliberate pause does not', () => {
    const v = player();
    v.events.playing();
    v.events.waiting();
    v.video.pause();
    v.events.pause();
    assert.equal(v.timers.size, 0);
    v.video.play();
    v.events.waiting();
    const first = [...v.timers.keys()][0];
    v.events.waiting();
    assert.ok(v.timers.has(first));
    v.timeout();
    assert.ok(v.video.hidden && !v.controls.hidden);
});

const watchScript = require('node:fs').readFileSync(__dirname + '/../../data/lan/watch.js', 'utf8');

function toolbar({hash = '', projection = false, language = 'es'} = {}) {
    const timers = new Map(), events = {};
    let stops = 0, starts = 0;
    const listen = (name, fn) => { events[name] = fn; };
    const elements = {
        '#live': {}, '#rest': {}, h1: {}, p: {}, '#action': {},
        button: {addEventListener: listen, removeAttribute() {}, focus() {}}
    };
    const bar = {querySelector: key => elements[key], classList: {add() {}, remove() {}}, hidden:true};
    const document = {
        documentElement: {lang:language},
        querySelector: key => key === 'main[data-projection]' ? projection : key === '#controls' ? {...bar} : bar,
        addEventListener: listen
    };
    const video = {tagName:'VIDEO', muted:true, paused:false, addEventListener:listen};
    const setup = vm.runInNewContext(watchScript + '\nwatchControls', {
        document, window:{addEventListener:listen}, location:{hash},
        setTimeout(fn, delay) { timers.set(fn, delay); return fn; },
        clearTimeout(fn) { timers.delete(fn); }
    });
    const controls = setup(video, () => stops++, () => starts++);
    controls.playing();
    return {
        video, document, bar, elements, events, timers,
        counts: () => [stops, starts],
        hide(hidden) { document.hidden = hidden; events.visibilitychange(); },
        expire() {
            const timer = [...timers].find(([,delay]) => delay === 15000);
            assert.ok(timer);
            timers.delete(timer[0]);
            timer[0]();
        }
    };
}

test('a muted hidden player cancels short absences and resumes once after a long break', () => {
    const t = toolbar();
    t.hide(true);
    t.hide(false);
    assert.ok(![...t.timers.values()].includes(15000));
    t.hide(true);
    t.expire();
    assert.deepEqual(t.counts(), [1, 0]);
    assert.ok(t.bar.hidden);
    assert.equal(t.timers.size, 0);
    t.hide(false);
    t.hide(false);
    assert.deepEqual(t.counts(), [1, 1]);
});

test('manual breaks and paused video require an explicit return', () => {
    for (const paused of [true,false]) {
        const t = toolbar({language:'en'});
        if (paused) {
            t.video.paused = true;
            t.hide(true);
            t.expire();
        } else {
            t.elements['#rest'].onclick();
            t.hide(true);
        }
        t.hide(false);
        assert.equal(t.elements['#action'].textContent, 'Rejoin live');
        assert.deepEqual(t.counts(), [1, 0]);
        t.events.click({stopImmediatePropagation() {}});
        assert.deepEqual(t.counts(), [1, 1]);
    }
});

test('listening, picture-in-picture and remote playback survive a hidden tab', () => {
    for (const mode of ['audio','pip','remote','airplay']) {
        const t = toolbar();
        t.hide(true);
        if (mode === 'audio') t.video.muted = false;
        if (mode === 'pip') t.document.pictureInPictureElement = t.video;
        if (mode === 'remote') t.video.remote = {state:'connected'};
        if (mode === 'airplay') t.video.webkitCurrentPlaybackTargetIsWireless = true;
        t.expire();
        assert.deepEqual(t.counts(), [0, 0]);
    }
});

test('private Cast tabs get neither floating buttons nor background suspension', () => {
    for (const options of [{hash:'#emite-cast'}, {projection:true}]) {
        const t = toolbar(options);
        assert.ok(t.bar.hidden);
        assert.equal(t.events.visibilitychange, undefined);
        assert.equal(t.timers.size, 0);
    }
});

test('go live drops the old playback before restarting', () => {
    const t = toolbar();
    t.elements['#live'].onclick();
    assert.ok(t.bar.hidden);
    assert.deepEqual(t.counts(), [1, 1]);
    assert.equal(t.timers.size, 0);
});
