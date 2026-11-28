"""Require enforced contract termination with the application's diagnostic."""
import subprocess
import sys

binary, argument, failed_condition = sys.argv[1:]
probe = subprocess.run([binary, argument], capture_output=True, text=True, timeout=5)
assert probe.returncode < 0, (probe.returncode, probe.stderr)
assert "Flashcards contract violation" in probe.stderr and failed_condition in probe.stderr, probe.stderr
