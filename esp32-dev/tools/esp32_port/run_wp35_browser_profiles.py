#!/usr/bin/env python3
import pathlib,subprocess
HERE=pathlib.Path(__file__).resolve().parent
subprocess.run(['node',str(HERE/'web/test_profile_editor.js')],check=True,timeout=30)
