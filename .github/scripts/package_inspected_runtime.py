#!/usr/bin/env python3
"""Check and package the exact binary already inspected by the cumulative runner."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import package_runtime_bench as p


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('root','inspector','envdump','core','report','out'):
        parser.add_argument('--'+name,type=Path,required=True)
    a=parser.parse_args()
    build=a.root/'.pio/build'/p.ENV
    tool=a.core/'packages/tool-esptoolpy/esptool.py'
    for image in ('bootloader.bin','firmware.bin'):
        subprocess.run([sys.executable,'-B',str(tool),'--chip','esp32','image_info',str(build/image)],check=True,timeout=30)
    p.package(a.root,a.inspector,a.envdump,a.core,a.report,a.out,os.environ['GITHUB_SHA'],os.environ['GITHUB_RUN_ID'],os.environ['GITHUB_RUN_ATTEMPT'])

if __name__=='__main__':main()
