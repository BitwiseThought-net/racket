# Security policy

Racket is a local desktop game. It reads `config.json` and a local score file, listens to the microphone only to
drive an on-screen level, and makes no network connections.

## Reporting a vulnerability

Please do not open a public issue. Use GitHub's **Report a vulnerability** button (Security tab > Advisories) on this
repository. Include the version or commit, your platform, and steps to reproduce. You will get a reply as soon as I can.

## Scope

In scope: the game code, the build/install scripts, the screensaver launchers and the CI workflow.
Out of scope: Unreal Engine itself (report to Epic Games) and problems that need an attacker to already control your
account or your files.
