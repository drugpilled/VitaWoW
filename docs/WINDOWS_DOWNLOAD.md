# Windows says the converter is a virus

The WoWVita converter is open source. Every copy you can download is compiled by GitHub Actions from the code in this
repository ([.github/workflows/converter.yml](../.github/workflows/converter.yml)), with nothing added. Some antivirus
programs, Microsoft Defender included, and browsers that use them (Chrome and Edge show "Virus detected" or
"Failed - Virus detected" with no Keep button) still block the download. This page says why, how to get the converter
anyway, and what the project does about it.

## Why it happens

Antivirus programs do not only look for known viruses. They also guess, with machine-learning models, whether an
unknown program *looks like* malware. A new program that is not code-signed, that nobody has downloaded before and
that starts other programs (w3dvita.exe runs w3dconv.exe, step by step) is exactly what those models are suspicious of.
Each new build has a new fingerprint, so a build can be flagged even after an older one was cleared. When one program
inside the zip is flagged, the whole zip is blocked, whichever way you download it (release, branch "Download ZIP" or
Actions artifact).

What the project does about it:

* The converter used to contain a network downloader by accident: a library it uses (StormLib) can open game files
  over HTTP and pulled WinINet into `w3dconv.exe`. To antivirus and browser download protection a program that imports
  those functions looks like a downloader trojan. That code is now removed from the build, and CI fails if any program
  imports a network library.
* The programs carry version information and a Windows manifest (they run as you, never asking for admin rights),
  are built with the usual Windows protections (ASLR, DEP), and are not packed or compressed (no UPX).
* Each build is published as a [GitHub release](https://github.com/drugpilled/VitaWoW/releases/tag/converter)
  (`WoWVita-converter-win64.zip`) with SHA-256 checksums and a GitHub build attestation, so anyone can check that a file
  is exactly what this repository built.
* Flagged builds are reported to Microsoft and the other vendors as false positives (see below).
* Code signing through the free [SignPath Foundation](https://signpath.org) programme for open-source projects is
  prepared in the build; it starts once the project is accepted (see "Code signing").

## Getting the converter anyway

**Option 1 (best): build it yourself.** A program compiled on your own PC is not a download, so nothing blocks it.
Open PowerShell (Start menu, type `PowerShell`) and paste:

```powershell
irm https://raw.githubusercontent.com/drugpilled/VitaWoW/main/tools/build-converter-windows.ps1 | iex
```

It installs the free MSYS2 compiler package with winget if you do not have it, downloads the source code, compiles it
(10 to 30 minutes the first time) and opens the finished `WoWVita-converter` folder in `%USERPROFILE%\WoWVita-build`.
Read the script first if you like: [tools/build-converter-windows.ps1](../tools/build-converter-windows.ps1).

**Option 2: allow this one download.** Only if you trust the source; check the checksum afterwards.

1. Download `WoWVita-converter-win64.zip` from the
   [converter release](https://github.com/drugpilled/VitaWoW/releases/tag/converter).
2. When Defender blocks it: open **Windows Security > Virus & threat protection > Protection history**, open the
   entry for the zip, check that the file is `WoWVita-converter-win64.zip` and note the detection name (for example
   `Trojan:Win32/Wacatac.B!ml`; the `!ml` ending means a machine-learning guess, not a known virus). Choose
   **Actions > Allow on device**, then download again.
3. Check the file in PowerShell and compare with the release page:
   `Get-FileHash .\WoWVita-converter-win64.zip -Algorithm SHA256`
4. Extract the whole folder before starting `w3dvita.exe`. If SmartScreen says "Windows protected your PC", choose
   **More info > Run anyway**.

Never turn off your antivirus for this.

**Please report it.** If your antivirus blocks a build, tell us the detection name and the program (open an issue).
You can also report it yourself as a false positive, which helps everyone: see the links below.

## For maintainers

### Reporting a false positive

Report each flagged build; Microsoft usually answers within a few days, and a cleared build is cleared for everyone.

| Vendor | Where |
| --- | --- |
| Microsoft Defender (also behind Chrome and Edge "Virus detected" on Windows) | https://www.microsoft.com/wdsi/filesubmission (sign in with a Microsoft account, choose **Software developer**, **Incorrectly detected as malware/malicious**) |
| Google Safe Browsing (Chrome "dangerous file" warnings) | https://safebrowsing.google.com/safebrowsing/report_error/ |
| Avast / AVG | https://www.avast.com/false-positive-file-form.php |
| Bitdefender | https://bitdefender.com/submit |
| Kaspersky | https://opentip.kaspersky.com/ (upload, then "Request reanalysis") |
| ESET | samples@eset.com, subject "False positive" |
| Norton | https://support.norton.com/sp/en/us/home/current/solutions/v126152382 |

Upload the zip itself and, where the form takes several files, each `.exe`. To see who flags a build, look up its
SHA-256 (from the release) on https://www.virustotal.com.

Submission text (Microsoft "Additional information" field, and the other forms):

> WoWVita converter for Windows, open-source (GPL-3.0) software from https://github.com/drugpilled/VitaWoW.
> It converts the user's own World of Warcraft 1.12 game files into the format of the WoWVita homebrew client for
> the PS Vita. Every file is built by GitHub Actions from the public source code
> (.github/workflows/converter.yml) and published with SHA-256 checksums and a GitHub build provenance attestation
> at https://github.com/drugpilled/VitaWoW/releases/tag/converter. w3dvita.exe and w3dgui.exe are windows that run
> the command-line converter w3dconv.exe next to them, one step at a time, with its output shown in the window; the
> .cmd files run w3dconv.exe the same way. The programs do not download anything, do not change system settings and
> need no admin rights; they only read the game folder the user chooses and write the converted files. They are not
> packed or obfuscated. Detection: <detection name> on <file name>, SHA-256 <hash>. Please review and remove the
> detection.

### Code signing

Signed programs are flagged far less often, and their reputation carries over from one build to the next, so this is
the lasting fix. Free options, as of December 2026:

* **SignPath Foundation** (free for OSI-licensed projects; this repository is GPL-3.0). Apply at
  https://signpath.org/apply. Conditions that matter here: all project members use two-factor authentication on GitHub
  and SignPath, every release is approved by hand at SignPath, the signed files are built by CI from this repository
  (already the case), the project publishes a code signing policy ([CODE_SIGNING_POLICY.md](CODE_SIGNING_POLICY.md),
  linked from the README) and the download page describes what the software does. SignPath decides on each
  application.
* **Azure Artifact Signing** (formerly Trusted Signing): not free; a monthly subscription on a paid Azure account,
  with identity validation of an organisation or, in some countries, an individual. Use it if SignPath declines.

Once SignPath accepts the project, set these in **Settings > Secrets and variables > Actions** and the next build is
signed automatically (until then the steps are skipped and the build is published unsigned):

* variables `SIGNPATH_ORGANIZATION_ID`, `SIGNPATH_PROJECT_SLUG`, `SIGNPATH_POLICY_SLUG` (for example
  `release-signing`) and `SIGNPATH_ARTIFACT_CONFIG_SLUG` (the configuration below);
* secret `SIGNPATH_API_TOKEN` (a SignPath CI user token with submitter rights).

SignPath artifact configuration (the uploaded artifact is a zip of the five programs):

```xml
<?xml version="1.0" encoding="utf-8"?>
<artifact-configuration xmlns="http://signpath.io/artifact-configuration/v1">
  <zip-file>
    <pe-file path="*.exe" max-matches="unbounded" product-name="WoWVita converter">
      <authenticode-sign/>
    </pe-file>
  </zip-file>
</artifact-configuration>
```
