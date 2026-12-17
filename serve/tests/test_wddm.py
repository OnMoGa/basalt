"""The Windows WDDM reader behind the hardware pane's per-card other-processes list: the counters'
parsing, the engine's own processes left out, the grouping by adapter LUID, and the cache that keeps
a status poll off the subprocess."""
import time
import unittest
from unittest import mock

from serve.util import wddm

OUT = ("pid_10_luid_0x00000000_0x0000F206_phys_0|1048576\n"
       "pid_10_luid_0x00000000_0x00011EC9_phys_0|524288\n"     # the same process on a second card
       "pid_11_luid_0x00000000_0x0000F206_phys_0|2097152\n"    # the engine itself
       "pid_12_luid_0x00000000_0x0000F206_phys_0|524288\n"
       "a line that is not one\n"
       "pid_13_luid_0x1|not-a-number\n")
NAMES = {10: "brave.exe", 11: "basalt.exe", 12: "dwm.exe", 13: "x.exe"}


class _Proc:
    def __init__(self, pid):
        self.pid = pid

    def name(self):
        return NAMES[self.pid]


class _Run:
    returncode = 0
    stdout = OUT
    stderr = ""


class WddmTest(unittest.TestCase):
    def setUp(self):
        self.saved = wddm._rows, wddm._stamp, wddm._busy
        wddm._rows, wddm._stamp, wddm._busy = [], None, False

    def tearDown(self):
        wddm._rows, wddm._stamp, wddm._busy = self.saved

    def test_read_groups_per_process_and_card_and_leaves_the_engine_out(self):
        with mock.patch.object(wddm.subprocess, "run", return_value=_Run()), \
                mock.patch.object(wddm.psutil, "Process", _Proc):
            rows = wddm._read()
        self.assertEqual({(r["pid"], r["luid"], r["name"], r["bytes"]) for r in rows},
                         {(10, 0xF206, "brave", 1048576), (10, 0x11EC9, "brave", 524288),
                          (12, 0xF206, "dwm", 524288)})

    def test_by_luid_groups_each_card_and_sorts_it_biggest_first(self):
        wddm._rows = [{"pid": 10, "luid": 0xF206, "name": "brave", "bytes": 1048576},
                      {"pid": 12, "luid": 0xF206, "name": "dwm", "bytes": 524288},
                      {"pid": 10, "luid": 0x11EC9, "name": "brave", "bytes": 524288},
                      {"pid": 14, "luid": 0xF206, "name": "x", "bytes": 2097152}]
        wddm._stamp = time.monotonic()
        with mock.patch.object(wddm.threading, "Thread") as thread:
            out = wddm.by_luid()
        thread.assert_not_called()
        self.assertEqual(out, {"f206": [{"pid": 14, "name": "x", "bytes": 2097152},
                                        {"pid": 10, "name": "brave", "bytes": 1048576},
                                        {"pid": 12, "name": "dwm", "bytes": 524288}],
                               "11ec9": [{"pid": 10, "name": "brave", "bytes": 524288}]})

    def test_a_fresh_cache_is_returned_without_a_subprocess(self):
        wddm._rows = [{"pid": 1, "luid": 5, "name": "x", "bytes": 2}]
        wddm._stamp = time.monotonic()
        with mock.patch.object(wddm.threading, "Thread") as thread:
            self.assertEqual(wddm.by_luid(), {"5": [{"pid": 1, "name": "x", "bytes": 2}]})
        thread.assert_not_called()

    def test_a_stale_cache_is_returned_at_once_and_refreshed_in_the_background(self):
        wddm._rows = [{"pid": 1, "luid": 5, "name": "x", "bytes": 2}]
        with mock.patch.object(wddm.threading, "Thread") as thread:
            self.assertEqual(wddm.by_luid(), {"5": [{"pid": 1, "name": "x", "bytes": 2}]})
        thread.assert_called_once()

    def test_off_windows_there_is_no_reading_at_all(self):
        with mock.patch.object(wddm.sys, "platform", "linux"), \
                mock.patch.object(wddm.threading, "Thread") as thread:
            self.assertEqual(wddm.by_luid(), {})
        thread.assert_not_called()

    def test_an_unexpected_failure_keeps_the_last_good_rows(self):
        wddm._rows = [{"pid": 1, "luid": 5, "name": "x", "bytes": 2}]
        with mock.patch.object(wddm, "_read", side_effect=RuntimeError):
            wddm._refresh()
        self.assertEqual(wddm._rows, [{"pid": 1, "luid": 5, "name": "x", "bytes": 2}])
        self.assertIsNotNone(wddm._stamp)