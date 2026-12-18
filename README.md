<img src="icon.png" width="64" align="left" alt="">

# R InstallWizard for Haiku

[한국어](README.ko.md) · [日本語](README.ja.md)

Installs Haiku packages without a terminal. Drop an `.hpkg` on the window, or type a GitHub address, choose who gets it, and say whether the app should also get an icon on the Desktop.

![Dragging an .hpkg from the Desktop onto R InstallWizard](screenshots/drag.png)

![It asks who should get the package](screenshots/ask.png)

![Installed, with an icon on the Desktop](screenshots/done.png)

- **Drop an `.hpkg`** to install it, for everyone (system) or only for you (home).
- **Type a GitHub address** (`https://github.com/owner/repo`, a release page, or a direct link to an `.hpkg`): the newest release with a package for this computer's architecture is downloaded and installed.
  If the network drops during the download, what has arrived is kept: it tries again by itself a few times, then asks, and goes on from where it stopped (or starts over when the server cannot send the rest). The finished file is checked as usual before anything is installed.
- **Drop a program or its folder** to make a package of it: it asks for the name, the version, your name, the source link and where it should be installed (Applications, Preferences or the command line). Drop the source folder too and a matching `_source` package is made as well.

The window speaks English, Italian, Korean and Japanese, following the first of those in the Locale preferences.

## Safety

Before pkgman is asked to change anything, R InstallWizard shows the package's name, version, architecture, vendor and requirements, the file's SHA-256 and where it came from, and checks:

- **The system first.** Before anything is downloaded or installed, a system check looks at what would make the install fail, the way R AppMarket's System check does, and says what is wrong and what to do about it: free space on the volumes the packages go to (and, once pkgman has a plan, for what it will download), a package change still unfinished in `packages/administrative` (restart first) or another package tool at work, `package_daemon` not running, the clock, and whether the network, the configured repositories and the download site answer, telling a missing network, a DNS failure, a server that does not answer and a server error apart. Warnings can be passed with **Install anyway**; problems stop the install before anything changes. When all is well it is one line in the log.
- **The signed repository.** It downloads `SHA256SUMS` and `SHA256SUMS.sig` from pkgman.rainygirl.com (the repository for the package's architecture) and checks the Ed25519 signature with the keys built into the app. If the list names this package (its name, version and architecture) with this file's SHA-256, the package shows as **matching the signed repository**, whoever handed you the file. The signing key's SHA-256 fingerprint (of its DER form) is

  `1d8a1481ca875e514d02c9ee36f1e95c3dadaa82e7505eef8aaae8208ce2b323`

  The app also accepts a second key, a backup used only if the first is retired:

  `6067a46eeae3cbeaed0d7dabbe75e1da342870f3f795d98b7f8c62fe76523c7a`

  To check them by hand, download [verify-repo.sh](https://pkgman.rainygirl.com/verify-repo.sh) and run `sh verify-repo.sh`; it prints the same fingerprints.
- **A release's checksum.** From GitHub only `https://` addresses are used (a redirect to plain `http` is refused). If the release also publishes `<file>.sha256` or a `SHA256SUMS` list, the download is checked against it; if it does not match, nothing is installed.
- **Anything else** (a file from elsewhere, or a release without a checksum) gets a warning, **Not from a signed source**, with the file's SHA-256, and is installed only if you confirm it.
- **Will it run here, and does it fit?** Before anything is downloaded, a package for another architecture (by its file name) is explained and not downloaded; when the same place has the file for this computer, it offers that one. A package that requires a particular system build (`haiku == hrev...`, as hardware drivers do) or a newer or older system says which build it was made for and which this one is, and if a configured repository has a version that fits, offers it. The download and the installed package (packagefs uses the `.hpkg` as it is) must fit on their volumes with a margin; if not, it says how much is needed and how much is free, and what to do: make room, use another volume (the download moves to another mounted volume by itself when only that helps), or make the volume bigger.
- **What is installed.** If the same version is already installed, or a newer one, it says so and leaves pkgman alone.
- **pkgman's plan.** The install is first asked of pkgman without carrying it out. Requirements that nothing provides are listed. If pkgman would also remove packages you did not ask to remove, downgrade any package, or touch the system packages (`haiku`, `haiku_loader`, `haiku_x86`), R InstallWizard stops and lists those changes; if pkgman crashes while working out the plan, it says that nothing was changed.

## Install with pkgman

| Haiku | Commands |
| --- | --- |
| 32-bit x86 (x86_gcc2) | `pkgman add-repo https://pkgman.rainygirl.com/x86_gcc2`<br>`pkgman install rinstallwizard_x86` |
| x86_64 | `pkgman add-repo https://pkgman.rainygirl.com/x86_64`<br>`pkgman install rinstallwizard` |
| arm64 | `pkgman install rinstallwizard` (RENKU images have the repository already) |

Every release on GitHub also carries the three `.hpkg` files, so R InstallWizard can install itself from `rainygirl/renkuos-rinstallwizard`.

Then start **R InstallWizard** from Deskbar → Applications. Tracker also offers it in **Open with** for `.hpkg` files.

Or with one command, which picks the repository for the architecture by itself ([how it works](https://github.com/rainygirl/renkuos-rappmarket#install-with-one-command)):

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/renkuos-rappmarket/main/install.sh | sh -s -- rinstallwizard
```

## Build from source

On Haiku, with `openssl3_devel` installed (`openssl3_x86_devel` on a 32-bit system):

```sh
make                # x86_64, arm64
setarch x86 make    # 32-bit x86_gcc2 systems
```

Cross-building from another system is described in `tools/cross-build.sh`, packaging in `tools/make-hpkg.sh`. The safety checks and the system check have host tests: `tests/run-host-tests.sh` (needs OpenSSL 3 and curl).

## License

MIT

## AI disclosure

Parts of R InstallWizard were developed with the assistance of AI coding tools (Anthropic's Claude). All code has been reviewed and tested by the author.
