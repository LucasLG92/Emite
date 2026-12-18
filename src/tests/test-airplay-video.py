import contextlib
import http.server
import io
import os
import pathlib
import plistlib
import runpy
import subprocess
import threading
import sys
import unittest
from types import SimpleNamespace
from unittest.mock import Mock, call, patch


player = runpy.run_path(str(pathlib.Path(__file__).resolve().parents[2] / "data/airplay-video"))
url = "http://127.0.0.1:8787/private/video.m3u8"


class Receiver(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def reply(self, status=200, data=None):
        body = plistlib.dumps(data) if data is not None else b""
        self.send_response(status)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/server-info":
            self.session = self.headers["X-Apple-Session-ID"]
            self.reply(data={"model": "AppleTV3,2"})
        elif self.path == "/playback-info":
            ready = bool(self.server.started and self.server.playing)
            if getattr(self.server, "paused", False):
                self.reply(data={"readyToPlay": True, "rate": 0.0, "position": self.server.position, "duration": 90.0})
            else:
                self.reply(data={"readyToPlay": ready, "rate": float(ready or self.server.busy)})
        else:
            self.reply(404)

    def do_POST(self):
        session = self.headers["X-Apple-Session-ID"]
        data = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        if self.path == "/reverse":
            self.reply(501)
        elif self.path == "/play":
            body = plistlib.loads(data)
            self.server.started = (getattr(self, "session", None) == session == body["uuid"]
                                   and body["Content-Location"] == url)
            self.reply()  # Also returns success if sent on a fresh TCP connection.
        elif self.path == "/stop":
            self.server.stopped = getattr(self, "session", None) == session
            self.reply()


class AirPlayTests(unittest.TestCase):
    def setUp(self):
        self.receiver = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Receiver)
        self.receiver.busy = self.receiver.started = self.receiver.stopped = False
        self.receiver.playing = True
        thread = threading.Thread(target=self.receiver.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(self.receiver.server_close)
        self.addCleanup(self.receiver.shutdown)

    def play(self):
        output = io.StringIO()
        with contextlib.redirect_stdout(output), patch.object(sys, "stdin", SimpleNamespace(buffer=io.BytesIO())), patch("select.select", side_effect=[
                ([], [], []), ([object()], [], [])]):
            player["play"](*self.receiver.server_address, url)
        return output.getvalue().splitlines()

    def test_stop_already_queued_with_url_is_processed(self):
        read_fd, write_fd = os.pipe()
        with os.fdopen(read_fd, "rb") as input_pipe, os.fdopen(write_fd, "wb") as writer:
            writer.write((url + "\nstop\n").encode())
            writer.flush()
            process = subprocess.Popen(
                [sys.executable, str(pathlib.Path(__file__).resolve().parents[2] / "data/airplay-video"),
                 *map(str, self.receiver.server_address)],
                stdin=input_pipe, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            try:
                try:
                    stdout, stderr = process.communicate(timeout=3)
                except subprocess.TimeoutExpired:
                    self.assertTrue(self.receiver.started, "receiver did not start playback")
                    self.fail("queued stop was not processed while stdin remained open")
            finally:
                if process.poll() is None:
                    process.kill()
                    process.communicate()
        self.assertEqual(process.returncode, 0, stderr.decode())
        self.assertIn(b"PIZARRA_VIDEO_ACCEPTED", stdout)
        self.assertTrue(self.receiver.started and self.receiver.stopped)

    def test_persistent_session_and_stop(self):
        self.assertEqual(self.play(), ["PIZARRA_VIDEO_ACCEPTED", "PIZARRA_VIDEO_PLAYING"])
        self.assertTrue(self.receiver.started and self.receiver.stopped)

    def test_http_success_alone_does_not_indicate_playback(self):
        self.receiver.playing = False
        self.assertEqual(self.play(), ["PIZARRA_VIDEO_ACCEPTED"])
        self.assertTrue(self.receiver.stopped)

    def test_continuous_video_falls_back_after_player_fails_to_start(self):
        live = url.removesuffix("video.m3u8") + "live.ts"
        attempt = Mock(side_effect=[player["PlaybackError"](27), None])
        stdin = SimpleNamespace(buffer=io.BytesIO((live + "\n").encode()))
        with patch.object(sys, "argv", ["airplay-video", "127.0.0.1", "7000"]), patch.object(sys, "stdin", stdin), \
                patch.dict(player["main"].__globals__, play=attempt), contextlib.redirect_stdout(io.StringIO()):
            player["main"]()
        self.assertEqual(attempt.call_args_list, [call("127.0.0.1", 7000, live), call("127.0.0.1", 7000, url)])

    def test_paused_video_is_not_replaced(self):
        self.receiver.paused = True
        for position in (0.0, 45.0):
            with self.subTest(position=position):
                self.receiver.started = self.receiver.stopped = False
                self.receiver.position = position
                with self.assertRaises(player["PlaybackError"]) as error:
                    self.play()
                self.assertEqual(error.exception.code, 25)
                self.assertFalse(self.receiver.started or self.receiver.stopped)

    def test_busy_receiver_is_left_playing(self):
        self.receiver.busy = True
        with self.assertRaises(player["PlaybackError"]) as error:
            self.play()
        self.assertEqual(error.exception.code, 25)
        self.assertFalse(self.receiver.started or self.receiver.stopped)


if __name__ == "__main__":
    unittest.main()
