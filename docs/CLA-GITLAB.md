# GitLab CLA setup

## Service availability

Linux Foundation EasyCLA is designed for projects hosted under the Linux
Foundation. A normal independent GitLab project should not claim EasyCLA
support unless it has been accepted into an eligible Linux Foundation
project.

The project therefore keeps a provider-neutral CLA document in `CLA.md` and
defines a GitLab integration contract:

1. A GitLab webhook or bot receives merge-request events.
2. The bot maps the GitLab user and commit author to a CLA signature.
3. The bot publishes a commit status named `cla`.
4. Protected branches require the `cla` status to be successful.
5. Unknown or withdrawn signatures fail closed and link the contributor to the
   signing page.

The bot must never copy the contents of `CLA.md` or signature records into
job logs.

## Optional CI gate

The repository can enable the gate in `.gitlab-ci.yml` by setting the protected
variable `CLA_GATE_ENABLED=1` and having the external CLA service set
`CLA_STATUS=approved`. Until a real service is configured, the gate remains
disabled so local GitLab pipelines are not misleadingly presented as a legal
signature system.

## EasyCLA note

If this project later joins the Linux Foundation, replace this provider-neutral
integration with the official EasyCLA project onboarding and repository
mapping. Do not self-host or rebrand EasyCLA outside its supported program.
