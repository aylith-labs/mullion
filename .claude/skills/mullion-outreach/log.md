# Outreach log

Newest last. One line per step taken, plus the lesson when there is one.

| Date | Step | Link | Outcome | Lesson |
|---|---|---|---|---|
| 2026-10-19 | Reply on microsoft/terminal#8914 (profile reordering) pointing to the feature page | (deleted) | Deleted by maintainers | |
| 2026-10-19 | Ten more replies on microsoft/terminal issues, spaced 25 minutes apart by a script | (all deleted) | "last warning" on #8849, then a block from the whole Microsoft GitHub org | Never in Microsoft repos; never automate posting; stop at the first "no". |
| 2026-10-20 | Deleted the remaining comments; apology to Microsoft open-source conduct channel | hello@aylith.com Sent | No reply yet; watched by a cloud routine | Apologise once, through the official channel, then wait. |
| 2026-10-20 | Repo metadata: homepage, description, topics; issues enabled | github.com/aylith-labs/mullion | Done | |
| 2026-10-20 | awesome-terminals PR, Windows section | https://github.com/cdleon/awesome-terminals/pull/139 | Open | Merges come in batches every few weeks; the description can carry features and a screenshot table even when the list entry is one line. |
| 2026-10-20 | README banner (light and dark) | README.md | Done | |
| 2026-10-20 | Docs page of the upstream issues Mullion answers, footer link only | https://mullion.aylith.com/upstream.html | Done | The fork's own site is the place to say "this answers upstream #N". |
| 2026-10-20 | Personal apology to the Windows Terminal lead maintainer (via his public GitHub profile contact), maintainer's decision and wording | hello@aylith.com Sent | Sent; watched by the same cloud routine | Two apologies are the ceiling: nothing further to anyone at Microsoft unless they write first. |
| 2026-10-21 | Docs page of every public post and listing, full posted text, timeline and table views, footer link only | https://mullion.aylith.com/mentions.html | Done | Keep a public record of what was posted where; Microsoft threads and email stay off it. |
| 2026-10-23 | Scrubbed work identifiers (a workplace Jira key, the employer's name, an internal service name) from mullion, lintel and torbie text and screenshots; OCR-checked every image in the public repos | 52713ba33, lintel 71cd503, torbie eaf4a9bb | Done; two mullion screenshot pairs withdrawn until retaken | Before any outreach, OCR the screenshots and grep the public repos for work names: a listing sends strangers to all of it. Git history still holds the old strings. |
| 2026-10-23 | Fresh portable release from a green build (the previous one predated the close-pane crash fix by 88 commits); README gained a "Try it" section | https://github.com/aylith-labs/mullion/releases/tag/portable-52713ba | Done | Check what a newcomer downloads before every step, not only before Show HN. |
| 2026-10-23 | awesome-wsl PR, Terminals section, WSL features first, trademark note | https://github.com/sirredbeard/awesome-wsl/pull/124 | Open | |
| 2026-10-23 | Daily read-only digest routine for every listed venue | https://claude.ai/code/routines/trig_01SC7ZyGRTaXvmub6vTA28ef | Running, 07:30 UTC (recreated 2026-11-15) | A cloud routine reaches only the repos attached as its sources. The original (trig_015tWF…) and its environment were deleted by 2026-11-15 with nothing noticing; check the routine with RemoteTrigger get, not by the absence of email. |
| 2026-10-24 | awesome-windows PR, Terminal section, between MTPuTTY and Putty | https://github.com/thechampagne/awesome-windows/pull/115 | Open | |
| 2026-11-04 | AlternativeTo listing (maintainer account), alternatives Windows Terminal and Tabby, free normal queue | https://alternativeto.net/software/mullion/about/ | Live (approved by 2026-11-15, inside the free queue's 11 days) | The form has no "alternative to" field: alternatives are suggested after submitting, and a listing without them is flagged as incomplete. Descriptions may not contain links. Icons must be 280px or more. The queue holds thousands of apps; a $19 skip-the-queue option exists and was not used. |
| 2026-11-15 | AlternativeTo: ConEmu and WezTerm suggested as further alternatives | https://alternativeto.net/software/mullion/ | Awaiting approval | ConEmu only shows once "Hide discontinued apps" is unticked; it is flagged discontinued, which is exactly why its users browse alternatives. Suggestions are moderated separately from the listing. The site signs out after a few days; the maintainer signs back in directly. |
| 2026-12-27 | Portable release with kitty graphics; the site's download links now follow releases/latest (they had pointed at the 5 October build, older than the close-pane crash fix) | https://github.com/aylith-labs/mullion/releases/tag/portable-07fccd4 | Done; ZIP started and its checksum matched before publishing | Link releases/latest from the site, never a tag. |
| 2026-12-27 | Descriptions of the three awesome-list PRs rewritten: kitty graphics bullet and picture, plainer text. No comments posted | PRs 139, 124 and 115 above | Open, no comments or reviews on any | `gh pr edit` fails on the retired Projects (classic) field and changes nothing; use `gh api -X PATCH repos/<repo>/pulls/<n> -F body=@file`. Pictures load from this site, so retaking one under the same name updates every PR. |
| 2026-12-30 | AlternativeTo listing: five new screenshots (kitty-graphics, one-line-card-pinned, preview-pane-follow, file-previews-card, tab-edges-left, all dark), three old ones removed, new short and full description | https://alternativeto.net/software/mullion/about/ | Submitted, awaiting approval by an admin | Edit through "manage-item". Removing a picture only marks it; it goes when the form is submitted. The description takes plain "- " lists. The listing owner is signed in in only one of the two Chrome profiles, so a new tab can open signed out. |
| 2026-12-31 | Portable release with Outside control and previews of web files and pages, for x64 and ARM64 | https://github.com/aylith-labs/mullion/releases/tag/portable-813679f | Done; checksums matched and both ZIPs started in CI | SHA256SUMS comes out of the workflow with CRLF, which `sha256sum -c` can't read: turn it into LF before publishing. |

## Next

| Order | Step | Who | Gate |
|---|---|---|---|
| 1 | Show HN, maintainer's own words | Maintainer | close-pane crash fix verified and promoted (now in the 2026-10-23 portable ZIP); afterTabs vertical-strip bug fixed; maintainer free to stay in the thread |
| 2 | One subreddit (r/commandline) | Maintainer | a week after HN; rules read logged in |
| 3 | The four Stack Exchange answers | Maintainer | each capability re-checked first |
