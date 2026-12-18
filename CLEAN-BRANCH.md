# WP55.1 clean firmware branch

This is the complete source snapshot, not a flashable ZIP. The failed run stopped before diagnostics: `esp32-dev/docs/esp32/WP32_STATUS.md` was absent from the GitHub checkout. That file is included here. No runtime firmware code, development lock, tests, release gate, or flasher protocol was changed for this repackaging.

Recommended: replace the tree of `esp32-firmware` in one commit, leaving its history intact. Using Git for Windows / PowerShell (start in a directory with no existing `Gaggia-clean` folder):

```powershell
git clone --single-branch --branch esp32-firmware https://github.com/drinnird/Gaggia.git Gaggia-clean
Set-Location Gaggia-clean
git branch backup-esp32-firmware
git rm -r -- .
Expand-Archive -LiteralPath "$HOME\Downloads\Gaggia-WP55.1-Clean-Firmware-Branch.zip" -DestinationPath . -Force
git add -A
git status --short
# Optional if Python is installed:
python -B .github/scripts/stage_wp54_development.py --check-only
# Only commit after reviewing status and confirming the branch is esp32-firmware.
git branch --show-current
git commit -m "Restore complete WP55.1 clean firmware source tree"
git push origin esp32-firmware
```

Adjust the ZIP path if downloaded elsewhere. Stop if any command fails. Do not run this on main or esp32-flasher. No force push or branch deletion is needed for a clean tree. The backup branch above is local; optionally push it separately if you want a remote backup. Do not manually upload folders piecemeal: include every file, including hidden `.github` and `.gitattributes`. The attributes disable automatic CRLF conversion to preserve source hashes. One active workflow only: `.github/workflows/gaggia-passive-bench-firmware.yml`. The original STM32 and separate development workflow YAML files are preserved verbatim in `.github/archived-workflows/` (not active in this branch); main and other branches are unaffected.

The staging check now reports all missing or changed locked development files and audited legacy sources before compiling. `--check-only` is read-only. First successful run can seed the WP55.1 regression cache; future cache hits are conditional. GitHub still must compile and validate the target before releasing. The existing flasher remains compatible by design. Obtain the flat firmware ZIP from Releases, not this source ZIP. ESP32 must be physically isolated from the machine and adapter.
