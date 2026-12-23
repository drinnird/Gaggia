# Windows Flasher v2.2 - operational Actions downloads

Base: Windows Flasher v2.1 HTTP source. Matched to the operational HTTP Favorites AutoBuild firmware workflow and its current packaging script. No firmware changes, no GitHub publishing changes and no new machine features.

## Use

- Push the complete flasher source overlay to `esp32-flasher`; the existing Windows workflow builds version 2.2.0 and runs tests before packaging.
- Download and extract the inner `GaggiaFlasher-Windows-x64.zip` from the flasher Actions artifact.
- Click Check operational builds. Use a fine-grained token restricted to `drinnird/Gaggia`, Actions read-only, with an expiration. Leave blank to list public runs only. Token is process-memory only. No GitHub CLI needed.
- Select a build and Download & validate. The latest 15 successful operational runs are considered; only the artifact for the current attempt is accepted. The firmware is loaded in memory, not automatically flashed. The separate Flash ESP32 command retains existing checks and confirmation. Keep Preserve user data selected for a compatible layout. Disconnect all machine wiring before flashing.
- Alternatively Open ZIP / verification report now accepts the full downloaded operational Actions ZIP, as well as the inner operational ZIP. Local downloads are not independently authenticated; only open trusted source builds.

## Checks and limitations

The implementation requires exact repository, workflow, branch, successful run, attempt, artifact name, nonexpired metadata, size and GitHub SHA-256. The inner manifest must match the run's commit and existing operational image/partition validation. Download tokens are not forwarded to storage redirects. Source and diagnostic archives remain read-only. Historical isolated firmware support remains separate.

Added offline C# cases for run filtering, expiration, digest, wrong attempt, source commit, wrapper bounds, duplicate/missing inner archive and local wrapper recognition. The .NET SDK is not installed in this environment, so C# compilation, test execution, live authenticated API requests and the Windows executable are not verified here. The existing GitHub Windows build runs the included tests. No change to hardware safety or commissioning authorization. No additional firmware flash usage.
