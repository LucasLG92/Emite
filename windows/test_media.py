import array
import math
import os
from pathlib import Path
import tempfile
import threading
import unittest
from types import SimpleNamespace
from unittest.mock import Mock, patch

import av
import media
import pyaudiowpatch
import pychromecast
import zeroconf


class Tone:
    rate = 44100
    channels = 2

    def read(self, muted):
        if muted:
            return bytes(4410 * 2 * self.channels)
        return array.array("h", (int(12000 * math.sin(n * math.tau * 440 / 44100))
                                for n in range(4410) for _ in range(self.channels))).tobytes()


def peak(path):
    with av.open(path) as container:
        frames = list(container.decode(audio=0))
        return max(abs(v) for f in frames for v in memoryview(f.planes[0]).cast("f")[:f.samples])


class MediaTests(unittest.TestCase):
    def test_padding_reuse_and_source_changes(self):
        def jpeg(w, h, shade):
            codec = av.CodecContext.create("mjpeg", "w")
            codec.width, codec.height, codec.pix_fmt = w, h, "yuvj420p"
            frame = av.VideoFrame(w, h, "yuvj420p")
            for i, plane in enumerate(frame.planes):
                plane.update(bytes([128 if i else shade]) * plane.buffer_size)
            return bytes(codec.encode(frame)[0])

        with tempfile.TemporaryDirectory() as folder:
            original = os.getcwd()
            os.chdir(folder)
            try:
                encoder = media.Encoder(None)
                encoder.push(jpeg(320, 240, 40), True)
                first = encoder.padding
                self.assertIsNotNone(first)
                encoder.push(jpeg(320, 240, 180), True)
                self.assertIs(encoder.padding, first)
                encoder.push(jpeg(240, 320, 90), True)
                self.assertIsNot(encoder.padding, first)
                encoder.push(jpeg(640, 360, 120), True)
                self.assertIsNone(encoder.padding)
                encoder.close()
                with av.open("part0.ts") as data:
                    frames = list(data.decode(video=0))
                    self.assertEqual(len(frames), 4)
                    def luma(frame, x):
                        plane = frame.planes[0]
                        return memoryview(plane)[360 * plane.line_size + x]
                    self.assertGreater(luma(frames[1], 640) - luma(frames[0], 640), 80)
                    self.assertLess(luma(frames[2], 100), 30)
                    self.assertGreater(luma(frames[3], 100), 80)
            finally:
                os.chdir(original)

    def test_video_audio_and_pause(self):
        self.check_audio(2)

    def test_surround_downmix_and_pause(self):
        self.check_audio(8)

    def check_audio(self, channels):
        codec = av.CodecContext.create("mjpeg", "w")
        codec.width, codec.height, codec.pix_fmt = 320, 240, "yuvj420p"
        image = av.VideoFrame(320, 240, "yuvj420p")
        for plane in image.planes:
            plane.update(bytes([128]) * plane.buffer_size)
        jpeg = bytes(codec.encode(image)[0])
        with tempfile.TemporaryDirectory() as folder:
            original = os.getcwd()
            os.chdir(folder)
            try:
                tone = Tone()
                tone.channels = channels
                encoder = media.Encoder(tone)
                self.assertIn(encoder.video.codec_context.thread_count, (1, 2))
                for i in range(57):
                    encoder.push(jpeg, 20 <= i < 45)
                self.assertIn("part", Path("video.m3u8").read_text())
                self.assertNotIn("#EXT-X-ENDLIST", Path("video.m3u8").read_text())
                encoder.close()
                with av.open("part1.ts") as data:
                    self.assertEqual(data.streams.audio[0].codec_context.name, "aac")
                    self.assertEqual(data.streams.audio[0].rate, 48000)
                    self.assertEqual(data.streams.audio[0].channels, 2)
                    self.assertEqual(data.streams.video[0].codec_context.name, "h264")
                    frames = list(data.decode(video=0))
                    self.assertEqual(len(frames), media.FPS)
                    self.assertTrue(frames[0].key_frame)
                    self.assertEqual((frames[0].width, frames[0].height), (1280,720))
                self.assertGreater(peak("part1.ts"), 0.1)
                # AAC packets can straddle the resume boundary by one codec frame.
                self.assertLess(peak("part2.ts"), 0.001)
                self.assertLess(peak("part3.ts"), 0.001)
                self.assertGreater(peak("part4.ts"), 0.1)
            finally:
                os.chdir(original)

    def test_loopback_only(self):
        with patch.object(pyaudiowpatch, "PyAudio") as factory:
            api = factory.return_value
            api.get_default_wasapi_loopback.return_value = {"isLoopbackDevice": False}
            with self.assertRaises(RuntimeError):
                media.Loopback()
            api.open.assert_not_called()
            api.terminate.assert_called_once()

    def test_silence_flushes_queued_audio(self):
        with patch.object(pyaudiowpatch, "PyAudio") as factory:
            api = factory.return_value
            api.get_default_wasapi_loopback.return_value = dict(isLoopbackDevice=True, index=2,
                                                              defaultSampleRate=48000, maxInputChannels=2)
            capture = media.Loopback()
            callback = api.open.call_args.kwargs["stream_callback"]
            capture.read(False)
            callback(bytes([9])*40000,10000,None,None)
            self.assertTrue(any(capture.read(False)))
            self.assertFalse(any(capture.read(True)))
            callback(bytes([9])*40000,10000,None,None)
            self.assertFalse(any(capture.read(False)))
            capture.close()

    def test_native_surround_endpoint(self):
        with patch.object(pyaudiowpatch, "PyAudio") as factory:
            api = factory.return_value
            api.get_default_wasapi_loopback.return_value = dict(isLoopbackDevice=True, index=2,
                                                              defaultSampleRate=44100, maxInputChannels=8)
            capture = media.Loopback()
            self.assertEqual(api.open.call_args.kwargs["channels"], 8)
            self.assertEqual(len(capture.read(True)), 4410 * 8 * 2)
            capture.close()

    def test_cast_load_and_stop(self):
        device = Mock(is_idle=True)
        url = "http://127.0.0.1:8000/session/video.m3u8"
        player = device.media_controller
        player.status = SimpleNamespace(content_id=url, player_state="PLAYING")
        stop = Mock()
        stop.is_set.return_value = False
        stop.wait.side_effect = [False, True]
        media.cast("127.0.0.1",8009,url,stop,Mock(return_value=device))
        self.assertEqual(player.play_media.call_args.args, (url, "application/x-mpegURL"))
        self.assertEqual(player.play_media.call_args.kwargs["stream_type"], "LIVE")
        player.stop.assert_called_once()
        device.disconnect.assert_called_once()

    def test_cast_wire_message(self):
        device = Mock(is_idle=True)
        controller = pychromecast.controllers.media.MediaController()
        device.media_controller = controller
        url = "http://127.0.0.1:8000/invitation/video.m3u8"
        stop = Mock()
        stop.is_set.return_value = False
        stop.wait.return_value = True
        with patch.object(controller, "send_message") as send:
            media.cast("127.0.0.1", 8009, url, stop, Mock(return_value=device))
        payload = send.call_args.args[0]
        self.assertEqual(payload["type"], "LOAD")
        self.assertTrue(payload["autoplay"])
        self.assertEqual(payload["media"]["contentId"], url)
        self.assertEqual(payload["media"]["hlsVideoSegmentFormat"], "MPEG2_TS")
        self.assertEqual(payload["media"]["hlsSegmentFormat"], "TS")
        self.assertEqual(payload["media"]["streamType"], "LIVE")

    def test_busy_cast_untouched(self):
        device = Mock(is_idle=False)
        device.media_controller.status.content_id = "another-session"
        with self.assertRaisesRegex(RuntimeError, "BUSY"):
            media.cast("127.0.0.1",8009,"url",threading.Event(),Mock(return_value=device))
        device.media_controller.play_media.assert_not_called()
        device.media_controller.stop.assert_not_called()

    def test_changed_cast_untouched(self):
        device = Mock(is_idle=True)
        device.media_controller.status.content_id = "another-session"
        stop = Mock()
        stop.is_set.return_value = False
        stop.wait.return_value = True
        media.cast("127.0.0.1",8009,"url",stop,Mock(return_value=device))
        device.media_controller.stop.assert_not_called()


if __name__ == "__main__":
    unittest.main(verbosity=2)
