# Contributing

Start from a tracked issue with a clear scope and acceptance criteria.
Keep protocol behavior changes separate from moves and licence changes.
Follow the [coding standard](docs/CODING_STANDARD.md) and [verification guide](docs/VERIFICATION.md).

Submit a pull request against the default branch. Explain the defect or need,
the resulting behavior, and the validation evidence.
Two independent positive reviews are required, including one outside the
implementation lane. The author cannot supply either approval.
The repository stays private until the required licence and documentation
reviews have merged. Publication is a separate owner action.

Use one-line commit subjects. Use no body, trailers or attribution footer.
Use neutral role labels in public documentation.
Keep host locations, account details, private equipment identifiers and assistant
product names out of source, documents and commit history.
Preserve existing copyright lines. Add the MIT SPDX identifier to new source.
See the [licence](LICENSE), [privacy gate](scripts/check_privacy.py) and
[security policy](SECURITY.md).

A protocol change updates its [requirement](docs/REQUIREMENTS.md), tests and
[traceability](docs/TRACEABILITY.md). A regression needs a failing assertion and
a runnable planted defect. Do not lower the [coverage ratchet](tests/coverage.ratchet)
to accommodate an untested path.

## Local CI (mandatory)

No pull request is reviewed or merged without a signed local CI run at its current head.
The run replays every workflow, every job and every matrix leg with
[act](https://github.com/nektos/act): today the `quality` and `bare-metal` jobs of the
[workflow](.github/workflows/quality.yml), for the `pull_request` event.
The maintainers' signing tool writes a manifest of the head, the base, each
workflow file's sha256 and each job's result, then signs it.
The pull request records the head, the manifest's sha256 and the result;
the [template](.github/PULL_REQUEST_TEMPLATE.md) has the lines.
A new push needs a new signed run. A run of an earlier head is not evidence for the current one.
Reviewers check that the signature verifies and that the manifest names the
current head. When in doubt, they rerun act.
Hosted GitHub Actions runs are informational: nobody waits for them, and they
never replace the signed local run.

You need act 0.2.89, Docker, `gh` and `jq`. Check out the pull request's head,
fetch `main`, set `pr` to the pull request's number, then run from the repository root:

```sh
event=$(mktemp)
gh pr view "$pr" --json number,headRefName,headRefOid,baseRefName |
  jq --arg base "$(git rev-parse origin/main)" '{pull_request: {number,
    head: {ref: .headRefName, sha: .headRefOid}, base: {ref: .baseRefName, sha: $base}}}' >"$event"
act pull_request -e "$event" -P ubuntu-24.04=catthehacker/ubuntu:full-latest \
  --artifact-server-path "$(mktemp -d)"
```

Push the head first: the workflow's checkout fetches it from GitHub.
The artifact server lets the evidence upload steps run as they do on GitHub.
An outside contributor runs the same command and posts its result.
A maintainer then makes the signed run.
