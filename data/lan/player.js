const video = document.querySelector('video');
const controls = document.querySelector('#controls');
const button = controls.querySelector('button');
const action = controls.querySelector('#action');
const status = controls.querySelector('p');
const playlist = new URL('video.m3u8', document.baseURI).href;
const streamError = 'No se ha podido reproducir la emisión. Comprueba si sigue activa en Emite.';
let hls;
let attempt = 0;
let sourceReady = false;
let deadline;

function watchPlayback() {
    // Repeated waiting events must not extend an existing deadline.
    if (deadline !== undefined) return;
    // Initial playback now includes the encoder's cold start (up to 20 seconds).
    deadline = setTimeout(() => showError(streamError), controls.hidden ? 15000 : 25000);
}

function cancelDeadline() {
    clearTimeout(deadline);
    deadline = undefined;
}

function showError(message, supported = true) {
    cancelDeadline();
    const wasPlaying = controls.hidden;
    attempt++;
    sourceReady = false;
    if (hls) {
        const old = hls;
        hls = undefined;
        old.destroy();
    }
    video.pause();
    video.controls = false;
    video.hidden = true;
    video.removeAttribute('src');
    video.load();
    controls.hidden = false;
    status.textContent = message;
    action.textContent = 'Volver a intentar';
    button.removeAttribute('aria-disabled');
    button.hidden = !supported;
    if (wasPlaying && supported) button.focus();
}

video.addEventListener('playing', () => {
    if (!sourceReady) return;
    cancelDeadline();
    const moveFocus = document.activeElement === button;
    controls.hidden = true;
    video.controls = true;
    video.tabIndex = 0;
    if (moveFocus) video.focus();
});

video.addEventListener('ended', () => {
    if (sourceReady && video.ended) showError('La emisión ha terminado.');
});

video.addEventListener('waiting', () => {
    if (sourceReady && !video.paused) watchPlayback();
});

video.addEventListener('pause', () => {
    if (controls.hidden && video.paused) cancelDeadline();
});

video.addEventListener('error', () => {
    if (sourceReady && video.error) showError(streamError);
});

button.addEventListener('click', () => {
    if (button.hasAttribute('aria-disabled')) return;
    const currentAttempt = ++attempt;
    button.setAttribute('aria-disabled', 'true');
    status.textContent = 'Abriendo la emisión…';
    video.hidden = false;
    video.tabIndex = -1;
    if (!sourceReady) {
        if (window.Hls && window.Hls.isSupported()) {
            hls = new window.Hls({
                liveSyncDurationCount: 3,
                maxBufferLength: 12,
                backBufferLength: 12
            });
            const currentHls = hls;
            hls.on(window.Hls.Events.ERROR, (_, error) => {
                if (error.fatal && hls === currentHls) showError(streamError);
            });
            hls.loadSource(playlist);
            if (currentAttempt !== attempt) return;
            hls.attachMedia(video);
            if (currentAttempt !== attempt) return;
        } else if (video.canPlayType('application/vnd.apple.mpegurl')) {
            video.src = playlist;
        } else {
            showError('Este navegador no admite la emisión. Pide el enlace para abrirla en VLC.', false);
            return;
        }
        sourceReady = true;
    }

    watchPlayback();
    video.play().catch(error => {
        if (currentAttempt !== attempt) return;
        if (error.name === 'NotAllowedError') {
            cancelDeadline();
            button.removeAttribute('aria-disabled');
            action.textContent = 'Reproducir';
            status.textContent = 'Pulsa Reproducir para iniciar el vídeo.';
        } else {
            showError(streamError);
        }
    });
});

if (location.hash === '#emite-cast') {
    video.disableRemotePlayback = true;
    button.click();
}

// Only the private Chrome tab projects this layer. Its video keeps playing underneath.
if (document.querySelector('main[data-projection]')) {
    video.disableRemotePlayback = true;
    video.disablePictureInPicture = true;
    video.controlsList.add('nofullscreen');
    const card = document.createElement('img');
    card.className = 'projection-card';
    card.alt = 'QR y código de acceso a la emisión';
    card.hidden = true;
    video.parentElement.append(card);
    const url = new URL('projection', document.baseURI);
    url.protocol = 'ws:';
    let socket, retry, imageUrl;
    function hideCard() {
        card.hidden = true;
        card.removeAttribute('src');
        if (imageUrl) URL.revokeObjectURL(imageUrl);
        imageUrl = undefined;
    }
    function connect() {
        socket = new WebSocket(url);
        socket.onmessage = ({data}) => {
            hideCard();
            if (data instanceof Blob) {
                imageUrl = URL.createObjectURL(new Blob([data], {type: 'image/png'}));
                card.src = imageUrl;
                card.hidden = false;
            }
        };
        socket.onclose = () => {
            hideCard();
            retry = setTimeout(connect, 1500);
        };
    }
    window.addEventListener('pagehide', () => {
        clearTimeout(retry);
        socket.onclose = null;
        socket.close();
        hideCard();
    });
    window.addEventListener('pageshow', event => { if (event.persisted) connect(); });
    connect();
}
