"""Check both sides of the low RAM handover."""

import unittest

from startup import execute


class StartupTests(unittest.TestCase):
    def test_ram_is_cleared_after_takeover(self):
        bus, _, _ = execute()
        self.assertTrue(bus.taken)
        self.assertEqual(len(bus.cleared), 6144)
        self.assertEqual(len(bus.screen_cleared), 1024)

    def test_insufficient_ram(self):
        bus, _, _ = execute(refuse=True)
        self.assertFalse(bus.taken)
        self.assertFalse(bus.events)

    def test_write_into_dos_memory(self):
        with self.assertRaisesRegex(ValueError, "before takeover"):
            execute(early_write=True)
