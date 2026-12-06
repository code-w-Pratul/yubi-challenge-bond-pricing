# AI Assistance Audit Log (TEMPLATE)

This file is a template. It contains **no pre-filled entries**. The project author fills it in with real,
verifiable incidents. Do not add an entry you cannot back with evidence (a command, a test name, a commit, a log).
An empty log is a valid and honest log; an invented one is not.

## 1. Declaration

| Question | Author's answer |
|---|---|
| Which AI tool(s) and model(s) were used? | |
| For which parts of the work (code, tests, docs, reference script, benchmarks)? | |
| Which parts were written or substantially rewritten by the author without AI? | |
| Did the author review every AI-generated file before submission? (yes / no / partly, and how) | |
| Were any AI outputs used without being run or tested? If so, which? | |

## 2. Incident log

An incident is a case where the AI produced something wrong, misleading or unsupported, and what happened next.
Add one row per incident. Add rows as needed.

| # | Date | Prompt / task (summary) | What the AI produced | What was wrong | How it was found (test, command, review, by whom) | Evidence (test name, command output, commit) | Fix | Lesson / what you would check next time |
|---|---|---|---|---|---|---|---|---|
| 1 | | | | | | | | |
| 2 | | | | | | | | |
| 3 | | | | | | | | |

How it was found, choose one or more: caught by a test / caught by a build error or warning / caught by a
sanitizer / caught by comparing with the independent reference / caught by the author reading the code or docs /
caught by an AI self-check / not caught before submission (say so).

## 3. Claims the AI made that you verified or refuted

| Claim (from code comments, docs or chat) | Verified how | Result (true / false / unverifiable) |
|---|---|---|
| | | |

## 4. Prompts or instructions that mattered

List the instructions that most changed the quality of the result (for example, a rule such as "tests must not
use the implementation as its own oracle"), and what difference they made.

| Instruction | Effect |
|---|---|
| | |

## 5. Things the AI could not do or you did not delegate

(For example: running on a platform it had no access to, choosing a convention that changes results, approving a
scope change.)

## 6. Author's sign-off

I confirm that the entries above are accurate and that I have not omitted incidents I know about.

Name: ____________________    Date: ____________________
