# WP60 RC8.4.2 cumulative firmware source

This archive contains source, not flashable firmware. Use your existing GitHub upload/commit process on `esp32-firmware` only. Include the complete source tree and hidden `.github` and `.gitattributes` files. Preserve repository history, do not force push or replace the default branch.

Use one intentional head commit with the message `[release-build] WP60 RC8.4.2 Combined Extraction Dashboard` (or manual dispatch if available on that branch, not both). Normal pushes do not allocate the hosted build job. No local PlatformIO or other new tools are required. GitHub Actions runs all required checks and compiles the USB-only images. If an RC8.4 build was already run, inspect its results before initiating a second build.

See `WP60-RC8.4.2.md` for the exact release assets and isolated USB test instructions. A failed gate must block release. The separate web candidate has a different flash layout and protocol from the legacy runtime bench; independent flasher compatibility must be established before using it. Never flash a source archive or attach the isolated candidate to the espresso machine.
