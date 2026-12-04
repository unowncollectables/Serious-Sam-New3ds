# Build 19 packaging directive — FROZEN TITLE IDENTITY

Source: programme support crew's FBI-alignment audit
(~/workspace/programme-support/fbi-alignment.md), relayed
Dec 4, 2026. Applies at Build 19 convergence/packaging;
no lane edits code for this.

- FREEZE Sam's CIA identity at Build 18's, permanently:
  - Title ID: 0x00040000053A1300
  - Product code: CTR-P-SAM19
- The build number moves to the CIA VERSION field:
  makerom -ver → version 1.19.0 for Build 19
  (1.<build>.0 from here on; only the version advances).
- Consequence: Build 19 installs OVER Build 18 as an
  update on Nate's machine; Nate's FBI fork updater
  (keys on title ID + CIA version) can service it.
- Rationale: per-build UniqueId/product-code churn
  (SAM15→SAM19, makerom -ver always 0) made every build a
  different title (~19 orphans) and unupdatable.
- The Build 19 report to Nate must note the frozen
  identity + version explicitly.
