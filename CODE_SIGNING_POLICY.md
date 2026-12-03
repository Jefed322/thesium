# Thesium Code Signing Policy

Version: 1.0  
Applies to: Thesium Windows release artifacts (`Thesium.exe`, Windows portable ZIP).

## 1. Purpose

This policy defines who may request code signing, who may approve it, and which build outputs are eligible. It is published in the repository so that a signing service provider (including SignPath Foundation) can verify that signing requests are controlled and auditable.

## 2. Roles

| Role | Who | Responsibility |
|---|---|---|
| Submitter | A repository maintainer with write access and enabled two-factor authentication | Starts a signing request only from an automated GitHub Actions workflow |
| Approver | A repository maintainer other than the submitter, with enabled two-factor authentication | Reviews the build run, test results, version tag and artifact hash before approving |
| Release manager | Maintainer responsible for the tagged release | Publishes only signed artifacts that passed verification |

No individual may both submit and approve the same signing request.

## 3. Eligible builds

A signing request is eligible only when all of the following are true:

1. The source is the public GitHub repository for Thesium.
2. The build is executed by GitHub Actions on GitHub-hosted runners.
3. The triggering ref is either a `v*` version tag on the default branch or a manually dispatched release workflow.
4. The full test suite (`ctest --test-dir build --output-on-failure`) passed in the same workflow run.
5. The unsigned artifact was uploaded as a GitHub Actions artifact before the signing request was submitted.
6. The version in `CMakeLists.txt`, the application version string and the package file name agree.

Local builds, manually uploaded executables, pull-request builds, and artifacts built outside GitHub Actions are **not** eligible for release signing.

## 4. Signing scope

The following artifacts are signed:

- `Thesium.exe` in the Windows portable package
- the Windows portable ZIP package containing that executable

Third-party binaries (Qt runtime DLLs, Tectonic, Pandoc) keep their original signatures and are not re-signed. Their licenses and provenance are recorded in `THIRD_PARTY_LICENSES.md` and `THIRD_PARTY_NOTICES.md`.

## 5. Signing parameters

- Digest algorithm: SHA-256
- Timestamp: RFC 3161 from the signing service provider
- Signing policy slug in SignPath: `release-signing` (or the project-specific equivalent configured by the provider)
- Signature and timestamp must remain valid after the signing certificate expires.

## 6. Verification before publication

Before a signed artifact is attached to a GitHub Release, the release workflow must:

1. Verify the Authenticode signature of `Thesium.exe` (`Get-AuthenticodeSignature` / `signtool verify /pa /v`).
2. Confirm the signer subject matches the expected publisher identity.
3. Record SHA-256 hashes of the signed ZIP and executable.
4. Attach only the verified signed artifact to the Release.

If verification fails, the Release must not be created.

## 7. Security requirements

- GitHub and signing-service accounts of all submitters and approvers must have two-factor authentication enabled.
- API tokens are stored as GitHub Actions secrets and are never printed in logs or committed to the repository.
- The token is scoped to the single SignPath project and signing policy.
- Branch protection on the default branch requires passing CI and review before a version tag is created.

## 8. Revocation and incident handling

If a private key or token is suspected compromised, the release manager must revoke it, rotate credentials, invalidate affected artifacts, and publish a new signed release with a higher version number. Affected releases must be marked in `CHANGELOG.md`.
