# Archive

The plans and review records of work that is finished. They are kept for the record and are not
maintained: they say what was planned and what was found at the time, not how the code is now. The
paths they write are the ones of their time, so some no longer resolve. For what still applies,
read [`../DECISIONS.md`](../DECISIONS.md) and [`../KNOWN_ISSUES.md`](../KNOWN_ISSUES.md).

| File | What it is |
|---|---|
| [`QT_CLIENT_PLAN_proposal1.md`](QT_CLIENT_PLAN_proposal1.md) | The design of the client: how the engine runs on its own thread, what crosses to the window, and each screen. Later changes are marked "AMENDED". |
| [`QT_CLIENT_BUILD_ORDER.md`](QT_CLIENT_BUILD_ORDER.md) | The plan cut into phases of commit-sized steps, with what each phase found. |
| [`PHASE_A_PLAN.md`](PHASE_A_PLAN.md) | The first phase of that order: the snapshot, the move provider, the bridge and the game thread. |
| [`ui-redesign/IMPLEMENTATION_PLAN.md`](ui-redesign/IMPLEMENTATION_PLAN.md) | The redesign's phases, 0 to 13, that rebuilt the table to match the mock-up, with each phase's outcome. |
| [`ui-redesign/PHASE5_REVIEW_FINDINGS.md`](ui-redesign/PHASE5_REVIEW_FINDINGS.md) | What the reviews of the fifth redesign phase found, and how each finding was fixed. |
| [`ui-redesign/history/`](ui-redesign/history/index.html) | A slideshow of the client at every redesign phase, and a film of it. Open `index.html` in a browser. |
| [`ui-redesign/reference/`](ui-redesign/reference/) | The picture the redesign started from. |
| [`CODE_QUALITY_REVIEW_v2.1.0.md`](CODE_QUALITY_REVIEW_v2.1.0.md) | The code quality review of v2.1.0, and what was done about each of its suggestions. |

The mock-up the redesign was built to match is not archived: it is still the source of the table's
look. It is in [`../ui-redesign/`](../ui-redesign/README.md).
