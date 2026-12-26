"""Windows HLS worker. JPEG frames and control flags arrive over a private pipe."""
import collections
import fractions
import ipaddress
import os
from pathlib import Path
import runpy
import struct
import sys
import threading
import time
import uuid

import av

FPS = 10
ROOT = Path(__file__).resolve().parent


class Loopback:
    """Use the default WASAPI playback device. Never fall back to a microphone."""
    def __init__(self):
        import pyaudiowpatch as pw
        self.api = pw.PyAudio()
        self.pending = collections.deque(maxlen=12)
        self.muted = True
        try:
            dev = self.api.get_default_wasapi_loopback()
            if not dev["isLoopbackDevice"]:
                raise RuntimeError("Not a loopback device")
            self.rate = int(dev["defaultSampleRate"])
            # WASAPI loopback can reject stereo capture from a 5.1/7.1 endpoint.
            # Preserve the endpoint layout and let the AAC resampler mix it down.
            self.channels = int(dev["maxInputChannels"])
            if self.channels < 1:
                raise RuntimeError("No loopback channels")
            av.AudioLayout(f"{self.channels}c")
            self.sample = bytes(self.channels * 2)
            self.remaining = b""

            def capture(data, count, timing, status):
                if not self.muted:
                    self.pending.append(data)
                return None, pw.paContinue

            self.stream = self.api.open(format=pw.paInt16, channels=self.channels, rate=self.rate,
                                        input=True, input_device_index=dev["index"],
                                        frames_per_buffer=self.rate // 50, stream_callback=capture)
        except Exception:
            self.api.terminate()
            raise

    def read(self, muted):
        size = len(self.sample) * (self.rate // FPS)
        self.muted = muted
        if muted:
            self.pending.clear()
            self.remaining = b""
            return bytes(size)
        while self.pending and len(self.remaining) < size:
            self.remaining += self.pending.popleft()
        result, self.remaining = self.remaining[:size], self.remaining[size:]
        return result.ljust(size, b"\0")

    def close(self):
        self.stream.close()
        self.api.terminate()


class Encoder:
    def __init__(self, audio):
        self.audio = audio
        self.index = 0
        self.decoder = av.CodecContext.create("mjpeg", "r")
        self.container = av.open("video.m3u8", "w", format="hls", options={
            "hls_time": "1", "hls_list_size": "5", "hls_delete_threshold": "2",
            "hls_flags": "delete_segments+temp_file+independent_segments",
            "hls_segment_filename": "part%d.ts",
        })
        self.video = self.container.add_stream("libx264", rate=FPS)
        self.video.width, self.video.height = 1280, 720
        self.video.pix_fmt = "yuv420p"
        # At 720p/10 fps, extra x264 slices cost more buffers and wakeups.
        self.video.codec_context.thread_count = min(2, os.cpu_count() or 1)
        self.video.options = {"preset": "veryfast", "tune": "zerolatency", "crf": "21",
                              "g": str(FPS), "sc_threshold": "0", "maxrate": "3500k", "bufsize": "3500k"}
        if audio:
            self.sound = self.container.add_stream("aac", rate=48000)
            self.sound.layout = "stereo"
            self.sound.bit_rate = 128000
        self.last = self.picture = None
        self.scaler = av.video.reformatter.VideoReformatter()
        self.padding = self.padding_size = None

    def push(self, jpeg, muted):
        if jpeg is not self.last:
            frame = self.decoder.decode(av.Packet(jpeg))[0]
            ratio = min(1280 / frame.width, 720 / frame.height)
            w, h = (max(2, int(dim * ratio / 2) * 2) for dim in (frame.width, frame.height))
            frame = self.scaler.reformat(frame, width=w, height=h, format="yuv420p")
            if (w, h) == (1280, 720):
                self.padding = self.padding_size = None
            else:
                frame.time_base = fractions.Fraction(1, FPS)
                # Only keep the active geometry. Switching windows can change it at any time.
                if self.padding_size != (w, h):
                    graph = av.filter.Graph()
                    graph.link_nodes(graph.add_buffer(template=frame),
                                     graph.add("pad", "1280:720:(ow-iw)/2:(oh-ih)/2"),
                                     graph.add("buffersink"))
                    graph.configure()
                    self.padding, self.padding_size = graph, (w, h)
                self.padding.push(frame)
                frame = self.padding.pull()
            self.picture, self.last = frame, jpeg
        self.picture.pts = self.index
        self.picture.time_base = fractions.Fraction(1, FPS)
        self.container.mux(self.video.encode(self.picture))
        if self.audio:
            rate = self.audio.rate
            layout = f"{self.audio.channels}c"
            pcm = av.AudioFrame(format="s16", layout=layout, samples=rate // FPS)
            pcm.sample_rate = rate
            pcm.time_base = fractions.Fraction(1, rate)
            pcm.pts = self.index * (rate // FPS)
            pcm.planes[0].update(self.audio.read(muted))
            self.container.mux(self.sound.encode(pcm))
        self.index += 1

    def close(self):
        self.container.mux(self.video.encode(None))
        if self.audio:
            self.container.mux(self.sound.encode(None))
        self.container.close()


def cast(host, port, url, stop, connect=None):
    if connect is None:
        from pychromecast import get_chromecast_from_host as connect
    device = connect((host, port, uuid.uuid4(), None, None), tries=1, timeout=5)
    player = device.media_controller
    try:
        device.wait(timeout=8)
        if stop.is_set():
            return
        if device.status and not device.is_idle:
            raise RuntimeError("BUSY")
        player.play_media(url, "application/x-mpegURL", stream_type="LIVE", title="Emite",
                          media_info={"hlsSegmentFormat": "TS", "hlsVideoSegmentFormat": "MPEG2_TS"})
        deadline = time.monotonic() + 25
        playing = False
        while not stop.wait(0.25):
            state = player.status
            if state.content_id == url and state.player_state == "PLAYING":
                if not playing:
                    print("CAST_PLAYING", flush=True)
                playing = True
            elif playing and (state.content_id != url or state.player_is_idle):
                raise RuntimeError("ENDED")
            elif not playing and time.monotonic() > deadline:
                raise RuntimeError("TIMEOUT")
    finally:
        try:
            if player.status.content_id == url:
                player.stop(timeout=3)
        finally:
            device.disconnect(timeout=3)


def receiver(kind, host, port, url, stop):
    try:
        if kind == "cast":
            cast(host, port, url, stop)
        elif kind == "airplay":
            helper = runpy.run_path(str(ROOT / "airplay-video"))
            helper["play"](host, port, url, lambda seconds: b"stop" if stop.wait(seconds) else None)
    except Exception as exc:
        code = getattr(exc, "code", None)
        print("BUSY" if code == 25 or str(exc) == "BUSY" else
              "PAIRING" if code == 23 else "RECEIVER_ERROR", flush=True)


def discover():
    from zeroconf import Zeroconf, ServiceBrowser, IPVersion, ServiceStateChange
    found = set()

    def changed(zeroconf, service_type, name, state_change):
        if state_change != ServiceStateChange.Added:
            return
        info = zeroconf.get_service_info(service_type, name, timeout=900)
        if not info:
            return
        for ip in info.parsed_addresses(IPVersion.V4Only):
            if not ipaddress.ip_address(ip).is_private:
                continue
            kind = "cast" if service_type.startswith("_googlecast.") else "airplay"
            label = info.properties.get(b"fn", b"").decode("utf8", "replace") or name.split("._")[0]
            label = "".join(c for c in label if c.isprintable())[:64]
            if (kind, ip, info.port) not in found:
                found.add((kind, ip, info.port))
                print(kind, ip, info.port, label, sep="\t", flush=True)

    with Zeroconf(ip_version=IPVersion.V4Only) as zc:
        browser = ServiceBrowser(zc, ["_googlecast._tcp.local.", "_airplay._tcp.local."], handlers=[changed])
        time.sleep(3)
        browser.cancel()


def run():
    pipe = sys.stdin.buffer
    kind, host, port, sound, url = pipe.readline(4096).decode("ascii").strip().split()
    stop = threading.Event()
    latest = collections.deque(maxlen=1)

    def receive():
        try:
            while True:
                header = pipe.read(5)
                if len(header) != 5:
                    break
                size, muted = struct.unpack("<IB", header)
                if not 0 < size <= 8388608:
                    break
                data = pipe.read(size)
                if len(data) != size:
                    break
                latest.append((data, bool(muted)))
        finally:
            stop.set()

    reader = threading.Thread(target=receive, daemon=True)
    reader.start()
    target = None
    audio = None
    try:
        if sound == "1":
            try:
                audio = Loopback()
            except Exception:
                print("NO_AUDIO", flush=True)
                return
        while not latest and not stop.wait(.02):
            pass
        if stop.is_set():
            return
        encoder = Encoder(audio)
        clock = time.monotonic()
        while not stop.is_set():
            encoder.push(*latest[-1])
            if encoder.index == 2 * FPS + 3:
                print("READY", flush=True)
                if kind in ("cast", "airplay"):
                    target = threading.Thread(target=receiver, args=(kind, host, int(port), url, stop), daemon=True)
                    target.start()
            clock = max(time.monotonic(), clock + 1 / FPS)
            stop.wait(max(0, clock - time.monotonic()))
        encoder.close()
    finally:
        stop.set()
        if audio:
            audio.close()
        if target:
            target.join(5)


if __name__ == "__main__":
    if sys.argv[1:] == ["--discover"]:
        discover()
    else:
        run()
