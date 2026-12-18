import io
import itertools
import json
import os
import select
from pathlib import Path
import runpy
import time
import unittest
from unittest.mock import patch

helper = runpy.run_path(str(Path(__file__).resolve().parents[2] / 'data/cast-tab'))


class CastDeadlineTests(unittest.TestCase):
    def test_unrelated_events_do_not_extend_deadline(self):
        reader, writer = os.pipe()
        stop, keep_open = os.pipe()
        self.addCleanup(os.close, writer)
        self.addCleanup(os.close, reader)
        self.addCleanup(os.close, keep_open)
        self.addCleanup(os.close, stop)
        api = helper['DevTools'](reader, None)
        os.write(writer, b'{"id":1}\0{"id":2}\0')
        with patch('sys.stdin', stop):
            self.assertEqual(api.read(time.monotonic() + 2)['id'], 1)
            with self.assertRaises(TimeoutError):
                api.read(time.monotonic() - 1)
            self.assertEqual(api.read(time.monotonic() + 2)['id'], 2)


class CastTabTests(unittest.TestCase):
    def test_rejected_minimize_command_does_not_stop_cast(self):
        reader, writer = os.pipe()
        stop, keep_open = os.pipe()
        for fd in (reader, writer, stop, keep_open):
            self.addCleanup(os.close, fd)
        api = helper['DevTools'](reader, io.BytesIO())
        api.session = 'session-1'
        messages = [
            {'method': 'Cast.sinksUpdated', 'sessionId': api.session,
             'params': {'sinks': [{'id': 'cast:1122', 'name': 'TV'}]}},
            {'id': 1, 'result': {}},
            {'id': 2, 'result': {}},
            {'id': 3, 'error': {'message': 'not supported'}},
            {'method': 'Cast.sinksUpdated', 'sessionId': api.session,
             'params': {'sinks': [{'id': 'cast:1122', 'name': 'TV', 'session': 'active'}]}},
            {'method': 'Cast.sinksUpdated', 'sessionId': api.session,
             'params': {'sinks': []}},
        ]
        os.write(writer, b''.join(json.dumps(message).encode() + b'\0' for message in messages))
        output = io.StringIO()
        with patch('sys.stdin', stop), patch('sys.stdout', output), \
                patch.dict(os.environ, {'EMITE_CAST_PLAYER_STATS': '0'}), \
                patch.object(api, 'open_player', return_value='target'):
            api.mirror('http://localhost', '11-22')
        self.assertEqual(output.getvalue().splitlines(), ['CAST_STARTED', 'CAST_ENDED'])

    def test_tab_detachment_during_stats_is_not_ignored(self):
        reader, writer = os.pipe()
        stop, keep_open = os.pipe()
        for fd in (reader, writer, stop, keep_open):
            self.addCleanup(os.close, fd)
        api = helper['DevTools'](reader, io.BytesIO())
        api.session = 'session-1'

        def emit(messages):
            os.write(writer, b''.join(json.dumps(message).encode() + b'\0' for message in messages))

        emit([
            {'method': 'Cast.sinksUpdated', 'sessionId': api.session,
             'params': {'sinks': [{'id': 'cast:1122', 'name': 'TV'}]}},
            {'id': 1, 'result': {}},
            {'id': 2, 'result': {}},
            {'id': 3, 'result': {'windowId': 1}},
            {'id': 4, 'result': {}},
        ])
        send = api.send

        def send_with_detachment(method, *args, **kwargs):
            request = send(method, *args, **kwargs)
            if method == 'Runtime.evaluate':
                emit([{'method': 'Target.detachedFromTarget',
                       'params': {'sessionId': api.session}}])
            return request

        clock = itertools.count()
        real_select = select.select
        with patch('sys.stdin', stop), patch('sys.stdout', io.StringIO()), \
                patch.dict(os.environ, {'EMITE_CAST_PLAYER_STATS': '1'}), \
                patch.object(api, 'open_player', return_value='target'), \
                patch.object(api, 'send', side_effect=send_with_detachment), \
                patch('time.monotonic', side_effect=lambda: next(clock)), \
                patch('select.select', side_effect=lambda r, w, x, timeout: real_select(r, w, x, 0)):
            with self.assertRaisesRegex(RuntimeError, 'Se cerró la pestaña'):
                api.mirror('http://localhost', '11-22')

    def test_tab_detachment_during_minimize_is_not_ignored(self):
        reader, writer = os.pipe()
        stop, keep_open = os.pipe()
        for fd in (reader, writer, stop, keep_open):
            self.addCleanup(os.close, fd)
        api = helper['DevTools'](reader, io.BytesIO())
        api.session = 'session-1'
        messages = [
            {'method': 'Cast.sinksUpdated', 'sessionId': api.session,
             'params': {'sinks': [{'id': 'cast:1122', 'name': 'TV'}]}},
            {'id': 1, 'result': {}},
            {'id': 2, 'result': {}},
            {'method': 'Target.detachedFromTarget',
             'params': {'sessionId': api.session}},
            {'method': 'Cast.sinksUpdated', 'sessionId': api.session,
             'params': {'sinks': [{'id': 'cast:1122', 'name': 'TV', 'session': 'active'}]}},
            {'method': 'Cast.sinksUpdated', 'sessionId': api.session,
             'params': {'sinks': []}},
        ]
        os.write(writer, b''.join(json.dumps(message).encode() + b'\0' for message in messages))
        with patch('sys.stdin', stop), patch('sys.stdout', io.StringIO()), \
                patch.dict(os.environ, {'EMITE_CAST_PLAYER_STATS': '0'}), \
                patch.object(api, 'open_player', return_value='target'):
            with self.assertRaisesRegex(RuntimeError, 'Se cerró la pestaña'):
                api.mirror('http://localhost', '11-22')


if __name__ == '__main__':
    unittest.main()
