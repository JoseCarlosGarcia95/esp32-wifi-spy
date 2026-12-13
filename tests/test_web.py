import unittest
from tools.dashboard import public_frame, latest


class DashboardTest(unittest.TestCase):
    row = dict(state="motion", ms=500, bands=[.125]*8, rssi=-50,
               score=.13, threshold=.1, drops=0, ip="private", node="private")

    def test_strip_identifiers(self):
        frame = public_frame(self.row)
        self.assertEqual(set(frame), {"state", "ms", "bands", "rssi", "score", "threshold", "drops"})
        self.assertEqual(public_frame(dict(self.row, state="setup")), {"state": "setup"})

    def test_reject_bad_inputs(self):
        for change in (dict(bands=[1]), dict(score=float("nan")), dict(state="invalid"),
                       dict(bands=[None]*8), dict(rssi=True), dict(ms=-1)):
            self.assertIsNone(public_frame(dict(self.row, **change)))

    def test_silence(self):
        frame = public_frame(self.row)
        self.assertEqual(latest((10, frame), 11.9), frame)
        self.assertEqual(latest((10, frame), 12), {"state": "no_signal"})
