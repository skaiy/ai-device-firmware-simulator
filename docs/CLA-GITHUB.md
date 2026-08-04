# GitHub CLA setup

## Recommended deployment

For a normal GitHub user or organization repository, install the free
[CLA Assistant GitHub App](https://github.com/apps/cla-assistant) after the
repository is created.

Configure it with:

- CLA document: the published project CLA Gist:
  https://gist.github.com/skaiy/8a2f61d7b545cb61f43a6be8fa938ad8
- signature storage: a private or repository-owned signature store;
- pull request check: required before merge;
- bot permission: read/write pull requests and checks only;
- administrator bypass: disabled except for documented release maintenance.

The app configuration is intentionally not committed with an owner-specific
repository URL. The repository is now `skaiy/ai-device-firmware-simulator`;
keep the Gist synchronized with `CLA.md` whenever the CLA changes.

## Security rules

- Install the app only for this repository, not the entire account, unless
  organization-wide governance is intended.
- Use the minimum GitHub permissions.
- Do not store government IDs, payment information, or private contracts in
  the repository.
- Protect the default branch and require the CLA check in branch protection.
- Keep commercial-license negotiations outside pull requests.

## Alternative action

The `contributor-assistant/github-action` project can be used instead of the
GitHub App when a repository prefers a workflow-based deployment. Do not run
both mechanisms at the same time because they can create duplicate checks.
