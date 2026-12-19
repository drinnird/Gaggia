# WP60 RC6 clean firmware branch

This is the complete WP60 RC6 source snapshot, not a flashable ZIP. See WP60-RC6.md for the scope and remaining qualification.

Recommended: replace the tree of `esp32-firmware` in one commit, leaving its history intact. Using Git for Windows / PowerShell (start in a directory with no existing `Gaggia-clean` folder):

```powershell
git clone --single-branch --branch esp32-firmware https://github.com/drinnird/Gaggia.git Gaggia-clean
Set-Location Gaggia-clean
git branch backup-esp32-firmware
git rm -r -- .
Expand-Archive -LiteralPath "$HOME\Downloads\Gaggia-WP60-RC6-Source.zip" -DestinationPath . -Force
git add -A
git status --short
# Optional if Python is installed:
python -B .github/scripts/stage_wp54_development.py --check-only
# Only commit after reviewing status and confirming the branch is esp32-firmware.
git branch --show-current
git commit -m "Install WP60 RC6 diagnostic candidate"
git push origin esp32-firmware
```

Adjust the ZIP path if downloaded elsewhere. Stop if any command fails. Do not run this on main or esp32-flasher. No force push or branch deletion is needed for a clean tree. The backup branch above is local; optionally push it separately if you want a remote backup. Do not manually upload folders piecemeal: include every file, including hidden `.github` and `.gitattributes`. The attributes disable automatic CRLF conversion to preserve source hashes. One active workflow only: `.github/workflows/gaggia-passive-bench-firmware.yml`. The original STM32 and separate development workflow YAML files are preserved verbatim in `.github/archived-workflows/` (not active in this branch); main and other branches are unaffected.

The staging check now reports all missing or changed locked development files and audited legacy sources before compiling. `--check-only` is read-only. First successful run can seed the WP60 RC6 regression cache; future cache hits are conditional. GitHub still must compile and validate the target before releasing. WP60 requires flasher v1.3 because the new three-task composition is not authorized by old flasher validators. Do not bypass their rejection. Obtain the flat firmware ZIP from Releases, not this source ZIP. ESP32 must be physically isolated from the machine and adapter.
