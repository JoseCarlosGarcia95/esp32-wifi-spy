import unittest
from tools.connect import local_target


class ProbeTest(unittest.TestCase):
    def test_only_local_board(self):
        for address in ("192.168.1.0", "192.168.1.255", "192.168.1.66",
                        "192.168.2.7", "8.8.8.8", "localhost", None):
            self.assertIsNone(local_target(address, "192.168.1.66"))
        self.assertEqual(local_target("192.168.1.33", "192.168.1.66"), "192.168.1.33")
