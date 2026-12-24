#!/usr/bin/env bash
# Actual Editor compilation, never substitutes a generated or legacy TFT.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
work=${1:?pass a fresh staging directory}
source_hmi=${2:?pass explicit HMI source}
review=${3:-}
image=${NEXTION_COMPILER_IMAGE:-sztupy/nextion-scripts:latest}
[[ "$image" =~ ^sztupy/nextion-scripts(:latest|@sha256:[0-9a-f]{64})$ ]] || { echo 'Unexpected compiler image'; exit 1; }
mkdir -p "$work"
work=$(cd "$work" && pwd)
mkdir "$work/input" "$work/artifacts" "$work/diagnostics"
cp "$source_hmi" "$work/input/input.hmi"
review_args=()
if [[ -n "$review" ]]; then review_args=(--review "$review"); fi
python3 "$root/ci/audit_saved_hmi.py" "$work/input/input.hmi" --report "$work/diagnostics/input-audit.json" "${review_args[@]}"
# Resolve a reviewed digest or the current published tag, recording what ran.
docker pull "$image" 2>&1 | tee "$work/diagnostics/docker-pull.log"
resolved=$(docker image inspect "$image" --format '{{index .RepoDigests 0}}')
[[ "$resolved" =~ ^sztupy/nextion-scripts@sha256:[0-9a-f]{64}$ ]] || { echo "Unexpected resolved image: $resolved"; exit 1; }
printf '%s\n' "$resolved" > "$work/diagnostics/compiler-image.txt"
chmod a+w "$work/input"
chmod a+r "$work/input/input.hmi"
name="rc10-nextion-${GITHUB_RUN_ID:-local}-${GITHUB_RUN_ATTEMPT:-1}-$$"
trap 'docker rm -f "$name" >/dev/null 2>&1 || true' EXIT
# Upstream documented contract: input.hmi -> output.hmi and output.tft.
# No repository, credentials, network, physical panel, or serial access.
timeout 12m docker run --name "$name" --network none -v "$work/input:/app/input" "$resolved" ./compile.sh 2>&1 | tee "$work/diagnostics/editor-automation.log"
[[ -s "$work/input/output.tft" && -s "$work/input/output.hmi" ]] || { echo 'No fresh Editor output; inspect diagnostics'; exit 1; }
# No user-facing compiled artifact until both post-save and TFT checks pass.
python3 "$root/ci/audit_saved_hmi.py" "$work/input/output.hmi" --report "$work/diagnostics/output-audit.json" --fonts-out "$work/artifacts/fonts"
python3 "$root/ci/check_tft.py" "$work/input/output.tft" "$work/diagnostics/input-audit.json" "$work/diagnostics/output-audit.json" "$work/diagnostics/tft-audit.json"
cp "$work/input/output.hmi" "$work/artifacts/Gaggia-RC10-Discovery.HMI"
cp "$work/input/output.tft" "$work/artifacts/Gaggia-RC10-Discovery.TFT"
if [[ -n "$review" ]]; then cp "$review" "$work/artifacts/device-review.json"; fi
cp "$work/diagnostics/"{input-audit.json,output-audit.json,tft-audit.json,compiler-image.txt} "$work/artifacts/"
cat > "$work/artifacts/STATUS.txt" <<'STATUS'
EXPERIMENTAL RC10 NEXTION BUILD - NOT QUALIFIED FOR MACHINE USE.
Genuine Editor output, recognized structure, model fingerprint, and checksum checks only.
Verify the exact selected device in Editor and actual rendered pages, then isolated panel UART
behavior. No physical machine qualification, automatic release, or flasher integration.
STATUS
(cd "$work/artifacts" && find . -type f ! -name SHA256SUMS.txt -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS.txt)
