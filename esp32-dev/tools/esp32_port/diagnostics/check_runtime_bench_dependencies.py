#!/usr/bin/env python3
"""Verify the frozen legacy USB bench dependency closure, not RC10 header equality."""
import pathlib
import sys

port = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(port.parents[2] / '.github/scripts'))
from package_runtime_bench import LOCK, check_source

root = port / 'runtime_bench'
check_source(root, port / 'diagnostics/inspect_runtime_bench.py')
headers = [n for n in LOCK if n.startswith(('include/control/', 'include/psm/', 'include/target/'))]
assert len(headers) == 25
print(f'{len(headers)} frozen legacy controller/service headers match the approved USB bench lock; RC10 uses separate native headers.')
