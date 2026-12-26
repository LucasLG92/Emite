// The same controls serve both student players. A private projection must
// continue even when Chrome puts the casting tab in the background.
function watchControls(media, stop, resume) {
    const es = document.documentElement.lang === 'es';
    const video = media.tagName === 'VIDEO';
    const bar = document.querySelector('#tools');
    if (location.hash === '#emite-cast' || document.querySelector('main[data-projection]'))
        return {playing() {}, reset() {}};

    const live = bar.querySelector('#live');
    const rest = bar.querySelector('#rest');
    const panel = document.querySelector('#controls');
    let hideTimer, sleepTimer, resting = false, autoResume = false;

    function reset() {
        clearTimeout(hideTimer);
        clearTimeout(sleepTimer);
        bar.hidden = true;
    }

    function reveal() {
        if (bar.hidden) return;
        bar.classList.remove('idle');
        clearTimeout(hideTimer);
        hideTimer = setTimeout(() => bar.classList.add('idle'), 3500);
    }

    function wake() {
        if (!resting) return;
        resting = autoResume = false;
        resume();
    }

    function sleep(automatic) {
        if (resting || bar.hidden) return;
        resting = true;
        autoResume = automatic && !media.paused;
        reset();
        stop();
        panel.hidden = false;
        panel.querySelector('h1').textContent = es ? 'En descanso' : 'On a break';
        panel.querySelector('p').textContent = es ?
            'Has dejado de recibir la emisión. Vuelve cuando quieras.' :
            'This device has stopped streaming. Rejoin whenever you’re ready.';
        const button = panel.querySelector('button');
        button.hidden = false;
        button.removeAttribute('aria-disabled');
        panel.querySelector('#action').textContent = es ? 'Volver al directo' : 'Rejoin live';
        if (!automatic) button.focus();
    }

    // Preserve background listening, remote playback and picture-in-picture.
    function canSleep() {
        return document.hidden && !bar.hidden &&
            (media.paused || media.muted || media.volume === 0) &&
            document.pictureInPictureElement !== media &&
            media.remote?.state !== 'connected' && !media.webkitCurrentPlaybackTargetIsWireless;
    }

    function visibility() {
        clearTimeout(sleepTimer);
        if (!document.hidden && autoResume) wake();
        else if (canSleep()) sleepTimer = setTimeout(() => {
            if (canSleep()) sleep(true);
        }, 15000);
    }

    // Handle the existing panel button in capture phase, before the original
    // startup handler. Manual breaks survive tab changes.
    panel.querySelector('button').addEventListener('click', event => {
        if (!resting) return;
        event.stopImmediatePropagation();
        wake();
    }, true);
    rest.textContent = es ? 'Descansar' : 'Take a break';
    rest.onclick = () => sleep(false);
    if (video) {
        live.textContent = es ? 'Ir al directo' : 'Go live';
        live.onclick = () => {
            reset();
            stop();
            resume();
        };
        for (const event of ['volumechange', 'pause', 'play', 'enterpictureinpicture',
                             'leavepictureinpicture', 'webkitcurrentplaybacktargetiswirelesschanged'])
            media.addEventListener(event, visibility);
        media.remote?.addEventListener('disconnect', visibility);
        document.addEventListener('visibilitychange', visibility);
        window.addEventListener('pagehide', () => {
            if (!bar.hidden) sleep(true);
        });
        window.addEventListener('pageshow', event => { if (event.persisted) visibility(); });
    } else {
        live.textContent = es ? 'Pantalla completa' : 'Full screen';
        live.hidden = !document.fullscreenEnabled;
        live.onclick = () => media.click();
        document.addEventListener('fullscreenchange', () => {
            live.textContent = document.fullscreenElement ? (es ? 'Salir' : 'Exit full screen') :
                (es ? 'Pantalla completa' : 'Full screen');
        });
    }
    for (const event of ['pointermove', 'pointerdown', 'keydown'])
        document.addEventListener(event, reveal, {passive: true});

    return {
        reset,
        get resting() { return resting; },
        playing() {
            if (resting || !bar.hidden) return;
            bar.hidden = false;
            reveal();
            if (video) visibility();
        }
    };
}
