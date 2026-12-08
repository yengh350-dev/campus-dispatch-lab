import pathlib
import subprocess
import sys
import tempfile
import unittest

BIN = pathlib.Path(sys.argv.pop(1)).resolve()
ROOT = pathlib.Path(__file__).resolve().parents[1]
MAP = ROOT / "data/campus.map"


class DispatchTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.cwd = pathlib.Path(folder.name)
        self.journal = self.cwd / "journal"

    def run_cli(self, transcript, code=0, graph=MAP):
        result = subprocess.run([BIN, graph, self.journal], input=transcript,
                                text=True, capture_output=True)
        self.assertEqual(result.returncode, code, result.stderr)
        return result.stdout + result.stderr

    def test_demo_reroutes_and_restart_replays(self):
        result = self.run_cli((ROOT / "data/demo.txt").read_text())
        self.assertIn("9 min  Depot -> Commons -> Clinic -> DormEast  BLOCKED", result)
        self.assertIn("14 min  Depot -> DormWest -> Gym -> DormEast", result)
        self.assertIn("Assigned BK-02 to Jun", result)
        self.assertIn("Assigned SP-08 to Mei", result)
        self.assertIn("Assigned 2  Delivered 1", self.run_cli("summary\n"))

    def test_fifo_priority_and_busy_courier(self):
        result = self.run_cli("new LOW Gate Lab 1\nnew FIRST Gate Lab 3\nnew SECOND Gate Lab 3\n"
                              "dispatch Q\ndispatch Q\ndispatch R\ndeliver FIRST\ndispatch Q\n", code=2)
        self.assertLess(result.index("Assigned FIRST"), result.index("Assigned SECOND"))
        self.assertIn("Assigned LOW to Q", result)
        self.assertIn("Courier already has an assigned order", result)

    def test_blocked_delivery_changes_no_state(self):
        self.run_cli("new X Depot DormEast 3\ndispatch Mei\nclose Clinic DormEast\n")
        before = self.journal.read_bytes()
        result = self.run_cli("deliver X\nnew X Depot Gate 1\nfind X\n", code=2)
        self.assertEqual(before, self.journal.read_bytes())
        self.assertIn("Reroute before delivery", result)
        self.assertIn("Duplicate order", result)
        self.assertIn("P3  assigned", result)

    def test_undo_redo_survive_restart_and_new_branch_invalidates_redo(self):
        self.run_cli("new X Gate Annex 1\nnew Y Depot Gate 2\nundo\n")
        self.assertIn("Queued", self.run_cli("new Z Gate Lab 3\n"))
        self.assertIn("Nothing to redo", self.run_cli("redo\n", code=2))
        self.run_cli("undo\n")
        self.assertIn("redo new Z", self.run_cli("redo\n"))
        self.assertIn("P3  waiting", self.run_cli("find Z\n"))

    def test_journal_map_mismatch_and_malformed_map(self):
        self.run_cli("new X Gate Annex 1\n")
        map_copy = self.cwd / "other.map"
        map_copy.write_text(MAP.read_text() + "\n")
        self.assertIn("header does not match", self.run_cli("", code=1, graph=map_copy))
        map_copy.write_text("node A\nroad A B 3\n")
        self.assertIn("Unknown campus node", self.run_cli("", code=1, graph=map_copy))


if __name__ == "__main__":
    unittest.main(verbosity=2)
