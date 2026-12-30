# Security policy

## Reporting a vulnerability

Please use GitHub's
[private vulnerability reporting](https://docs.github.com/code-security/security-advisories/guidance-on-reporting-and-writing-information-about-vulnerabilities/privately-reporting-a-security-vulnerability)
("Security" tab → "Report a vulnerability") instead of a public issue.

Include the affected version/commit, the impact and reproduction steps. We aim to acknowledge
reports within 5 working days.

## Supported versions

Fixes land on `master` and in the latest released tag.

## CI trust model

`.github/workflows/` assumes that everything reachable from a pull request is untrusted:

- **No `pull_request_target` and no `workflow_run`.** Both run next to repository secrets while the
  executed code can come from the pull request. Checks that need secrets run from `pull_request`
  with the fork/repository guard (`pr-tests.yml`), or from `push`/`tag`/`workflow_dispatch`.
- **Fork pull requests get a read-only token and no secrets.** `pr-tests.yml` builds and tests
  untrusted code in that mode; every credential-using step is additionally gated on
  `github.event.pull_request.head.repo.fork == false`.
- **Least privilege.** Workflows declare `permissions:` (read-only by default) and elevate per job;
  checkouts use `persist-credentials: false`.
- **Actions are pinned to full commit SHAs**, never to moving tags or branches.
- **Repository-controlled strings are passed through `env:`**, never interpolated into `run:`
  scripts.
- **Artifacts from a build job are data, not instructions.** Parsed values are validated (numeric
  coverage figures) before being published or rendered.
- **Pull-request SonarQube scans** run in `pr-tests.yml` for same-repository branches only. They
  send PR preview parameters, wait for the quality gate, and publish the report through the pinned
  `alx-home/build_tools` composite action. Fork PRs never receive `SONAR_*` secrets.

The `CI guard` workflow (`scripts/check-workflows.mjs`) enforces the mechanical rules.

### Required repository settings

- **Settings → Actions → General**: require approval for all outside collaborators' fork PR
  workflows; keep "Send write tokens to workflows from pull requests" and "Send secrets to
  workflows from pull requests" disabled.
- **Settings → Branches → `master`**: require a pull request plus Code Owner review
  (`.github/CODEOWNERS`) and passing checks; disallow force pushes.
- **Settings → Environments → `github-pages`**: the PR coverage preview deploys here. If you add
  deployment branch rules, include the branches you want previews from (restricting the
  environment to `master` turns previews off); approval rules apply on top of the job's
  fork/repository guard.