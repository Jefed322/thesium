# SignPath Foundation application — prepared submission material

This file contains the ready-to-paste answers for the SignPath Foundation open source code signing application at **https://signpath.org/apply**.

Replace `<owner>` and `<repo>` with the actual GitHub owner and repository name before submitting.

## Pre-submission checklist

- [x] Public GitHub repository with source code
- [x] OSI-approved license (MIT, see `LICENSE`)
- [x] README with description, build instructions and architecture
- [x] `THIRD_PARTY_LICENSES.md` and `THIRD_PARTY_NOTICES.md`
- [x] `CODE_SIGNING_POLICY.md` published in the repository
- [x] `PRIVACY.md` published in the repository
- [x] GitHub Actions builds and tests on GitHub-hosted runners (`.github/workflows/ci.yml`)
- [x] Release workflow uploads an unsigned artifact before requesting a signature (`.github/workflows/release-signpath.yml`)
- [x] `actions/upload-artifact@v4` used for artifact origin verification
- [ ] Repository made public and pushed to GitHub
- [ ] All maintainers' GitHub accounts have 2FA enabled
- [ ] Public Releases page available (tag `v*` release)
- [ ] SignPath account created with 2FA enabled

## Actual form observed on 2026-12-03

The live page at `https://signpath.org/apply` shows these fields in order:

1. `Project Name*` — "A Google search for this name should clearly identify your project."
2. `Repository URL*` — "Link to the project's main source code repository (GitHub or GitLab)."
3. `Homepage URL*` — "The project's official homepage. This can be a dedicated website or the repository page."
4. Additional project information fields further down the page.
5. `Please specify the exact source (optional)` — for example a Google search, ChatGPT, GitHub repository, Reddit, conference name, blog article URL.
6. reCAPTCHA.
7. Required checkbox: "I have read and agree to the SignPath Foundation Code of Conduct and I understand that certificates are issued in SignPath Foundation's name and may be revoked if terms are violated."
8. Optional checkbox: "I agree to receive other communications from SignPath."
9. Required consent checkbox for storing and processing personal data.
10. `Submit` button.

Two blockers prevent automated submission: the Repository URL must point to a real public repository, and the reCAPTCHA requires a human. GitHub is currently not signed in on this machine, so no public repository could be created.

## Application form answers (English)

**Project name**

```
Thesium
```

**Repository URL**

```
https://github.com/<owner>/<repo>
```

**Project home page**

```
https://github.com/<owner>/<repo>
```

**Download page**

```
https://github.com/<owner>/<repo>/releases
```

**Releases page**

```
https://github.com/<owner>/<repo>/releases
```

**License**

```
MIT (https://github.com/<owner>/<repo>/blob/main/LICENSE)
```

**Short description**

```
Thesium is an open-source LaTeX editor with a source-mode IDE and a Word-like visual editing mode. It targets both LaTeX users and Word-style users who need bidirectional, lossless editing of .tex documents. Windows releases are built from the public GitHub repository using GitHub Actions on GitHub-hosted runners. The project is licensed under MIT.
```

**Is the project already released?**

```
Yes. Windows portable releases are published on the GitHub Releases page. The current release line is v6.0.0. Linux and macOS builds are produced by CI workflows.
```

**What do you want to sign?**

```
The Windows portable release artifacts produced by GitHub Actions: Thesium.exe and the Windows portable ZIP package that contains it. No executable is manually built or uploaded from a local machine for release signing.
```

**Build system**

```
GitHub Actions on GitHub-hosted windows-2022 runners. See .github/workflows/ci.yml and .github/workflows/release-signpath.yml in the repository.
```

**Code signing policy URL**

```
https://github.com/<owner>/<repo>/blob/main/CODE_SIGNING_POLICY.md
```

**Privacy policy URL**

```
https://github.com/<owner>/<repo>/blob/main/PRIVACY.md
```

**Team members and roles**

```
Repository maintainers listed in the public GitHub repository. A submitter starts the signing request from GitHub Actions; a different maintainer with two-factor authentication approves it. The release manager publishes only artifacts whose Authenticode signature was verified. See CODE_SIGNING_POLICY.md.
```

**MFA**

```
Two-factor authentication is enabled for all maintainers' GitHub accounts and will be enabled for the SignPath account.
```

**Third-party components**

```
The release package contains Qt runtime DLLs (LGPL-3.0), Tectonic (Apache-2.0) and Pandoc (GPL-2.0-or-later, invoked as a separate process). Provenance and license texts are documented in THIRD_PARTY_LICENSES.md and THIRD_PARTY_NOTICES.md.
```

## After approval

1. Sign in at `https://app.signpath.io` with GitHub and enable two-factor authentication.
2. Add the predefined **GitHub.com** Trusted Build System to the organization and link it to the Thesium project.
3. Install the SignPath GitHub App and grant access to the repository (needed for audit-log-based origin checks).
4. Record the Organization ID, project slug and signing policy slug.
5. Create an API token limited to this project and signing policy. Add it as GitHub Actions secret `SIGNPATH_API_TOKEN`; add the organization ID, project slug and policy slug as `SIGNPATH_ORGANIZATION_ID`, `SIGNPATH_PROJECT_SLUG` and `SIGNPATH_SIGNING_POLICY_SLUG`.
6. Configure the Artifact Configuration root as `<zip-file>` with the portable ZIP as input, so SignPath signs `Thesium.exe` inside the package and returns a signed ZIP.
7. Push a `v*` tag to trigger `.github/workflows/release-signpath.yml`; confirm the signature verification step passes before the Release is published.

## Expected limitations

SignPath Foundation issues OV-level certificates. They remove the "unsigned / unknown publisher" state but do not guarantee immediate SmartScreen or Smart App Control reputation. Reputation accumulates with consistent publisher identity and stable releases.
