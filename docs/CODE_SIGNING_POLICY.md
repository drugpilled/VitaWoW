# Code signing policy

Status: applying to the SignPath Foundation. Until the application is accepted, the Windows programs are published
unsigned (docs/WINDOWS_DOWNLOAD.md explains what that means for you).

Once accepted: free code signing provided by [SignPath.io](https://about.signpath.io), certificate by
[SignPath Foundation](https://signpath.org).

## What is signed

Only the Windows converter programs of this repository (w3dvita.exe, w3dgui.exe, w3dconv.exe, w3dpreview.exe,
w3docc.exe), built by GitHub Actions from this repository's source code (.github/workflows/converter.yml) and published
on the [converter release](https://github.com/drugpilled/VitaWoW/releases/tag/converter). Nothing built elsewhere,
and no third-party program, is signed.

## Team roles

* Committers and reviewers: [drugpilled](https://github.com/drugpilled)
* Approvers (approve every signing request by hand): [drugpilled](https://github.com/drugpilled)

Changes from people outside the team are reviewed by a reviewer before they are merged. All team members use
two-factor authentication on GitHub and SignPath.

## Privacy

The converter does not send any information to any networked system. It reads only the game folder you choose and
writes the converted files to the folder you choose.
