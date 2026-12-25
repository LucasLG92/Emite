const {test} = require('node:test');
const assert = require('node:assert/strict');
const vm = require('node:vm');
const html = require('node:fs').readFileSync(__dirname + '/viewer.html', 'utf8');
const code = html.split('<script>')[1].split('</script>')[0];

function viewer(mode, language = 'en', blocked = false) {
  const timers = new Map(), players = [];
  class Hls {
    static Events = {ERROR:'error'};
    static isSupported() { return mode === 'js'; }
    constructor() { players.push(this); }
    on(event, handler) { this.fail = () => handler(event, {fatal:true}); }
    loadSource(url) { assert.equal(url, 'video.m3u8'); }
    attachMedia() {}
    destroy() { this.destroyed = true; }
  }
  const video = {
    canPlayType: () => mode === 'native' ? 'maybe' : '',
    setAttribute() {}, removeAttribute() {}, load() {},
    async play() {
      if (blocked) { blocked = false; throw {name:'NotAllowedError'}; }
    }
  };
  const dom = {video, button:{}, p:{}, section:{}};
  const document = {documentElement:{}, querySelector: key => dom[key]};
  vm.runInNewContext(code, {
    document, navigator:{language}, window:{Hls}, Hls,
    setTimeout(fn, delay) { timers.set(fn, delay); return fn; },
    clearTimeout(fn) { timers.delete(fn); }
  });
  return {...dom, players, timers, tick(delay) {
    assert.equal(timers.size, 1);
    const [[fn, ms]] = timers;
    assert.equal(ms, delay);
    timers.delete(fn);
    fn();
  }};
}

test('Spanish native HLS resumes after autoplay is blocked', async () => {
  const v = viewer('native', 'es-MX', true);
  await new Promise(setImmediate);
  assert.equal(v.video.src, 'video.m3u8');
  assert.equal(v.button.textContent, 'Reproducir');
  assert.equal(v.timers.size, 0);
  v.button.onclick();
  v.video.onplaying();
  assert.ok(v.section.hidden);
  assert.equal(v.timers.size, 0);
});

test('fatal errors back off, stop and allow a fresh attempt', () => {
  const v = viewer('js');
  for (const delay of [1000,2000,4000]) {
    const old = v.players.at(-1);
    old.fail();
    assert.ok(old.destroyed);
    v.tick(delay);
    old.fail();
    assert.ok(!v.players.at(-1).destroyed);
  }
  v.players.at(-1).fail();
  assert.equal(v.timers.size, 0);
  assert.equal(v.button.textContent, 'Try again');
  v.button.onclick();
  v.video.onplaying();
  v.video.onwaiting();
  v.tick(15000);
  v.tick(1000);
  assert.equal(v.players.length, 6);
});

test('startup timeout reconnects but user pause cancels a stall timer', () => {
  const v = viewer('native');
  v.tick(15000);
  v.tick(1000);
  v.video.onplaying();
  v.video.onwaiting();
  v.video.onpause();
  assert.equal(v.timers.size, 0);
});

test('unsupported browsers get an explanation without retries', () => {
  const v = viewer('none');
  assert.match(v.p.textContent, /cannot play HLS/);
  assert.ok(v.button.hidden);
  assert.equal(v.timers.size, 0);
});

test('ending a stream clears the last frame and leaves no pending retry', () => {
  const v = viewer('js');
  v.video.onplaying();
  v.video.onended();
  assert.ok(v.players[0].destroyed);
  assert.equal(v.timers.size, 0);
  assert.equal(v.section.hidden, false);
  assert.match(v.p.textContent, /ended/);
});
