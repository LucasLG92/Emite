const {test} = require('node:test');
const assert = require('node:assert/strict');
const vm = require('node:vm');
const script = require('node:fs').readFileSync(__dirname + '/../../data/lan/player.js', 'utf8');

function player(Hls) {
    const timers = new Map();
    const events = {};
    const video = {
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
    const fields = {button, '#action': {}, p: {}};
    const controls = {querySelector: key => fields[key]};
    const document = {baseURI:'http://localhost/test/', querySelector: key => ({video, '#controls':controls})[key]};
    vm.runInNewContext(script, {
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
