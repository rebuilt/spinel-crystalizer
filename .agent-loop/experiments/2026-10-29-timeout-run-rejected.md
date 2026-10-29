# 2026-10-29 — run `20261029-034353` rejected: the 21 BUILDTIMEOUTs are load, not code

## What happened

The driver's run `20261029-034353` reported **1,078 PASS** and 14 regressions,
all `PASS -> BUILDTIMEOUT`; 21 programs timed out in total. The corpus gate
failed against the 1,090 baseline.

## Evidence that it is environmental

1. **Build times are unchanged by the four rungs the run covers.** Built the
   emitted `.cr` of four of the regressed programs with the current emitter and
   with the pre-224 worktree (`/tmp/wt223` = `1abbfab77`):

   | program | pre-224 | current |
   |---|---|---|
   | test_struct_dig | 11.7 s | 12.6 s |
   | test_implicit_alloc_site_holder_specialization | 15.1 s | 16.3 s |
   | test_method_named_like_runtime_helper | 11.3 s | 12.1 s |
   | test_poly_map_receiver_rooted | 13.9 s | 13.9 s |

   The chunk helper adds ~2 s to its own three programs (12.8 → 15.1 s). Every
   program is an order of magnitude below the runner's 300 s
   `CRYSTAL_CORPUS_BUILD_TIMEOUT`.

2. **Re-running the 21 timed-out programs on a quiet machine (3 jobs, 600 s
   budget) gives 20 PASS + 1 DIFF**, and that DIFF
   (`test_each_row_boxed_params`) is a *baseline* DIFF, not a PASS. All 14
   regressions pass, including the three `chunk` programs.

The run overlapped with this loop's own parallel subset builds (4 jobs, plus
`make -j24`), on a host already holding a 76 GB process; the 16-way corpus
runner then exceeded the build budget on the heaviest programs. No emitted
program got slower in any way that could explain a 300 s timeout.

## Action

The baseline is **not** re-baselined (the 1,090 set from `20261029-014342`
stands); the three `chunk` PASSes and the `struct_display` PASS are measured and
expected at the next clean run, i.e. **1,098 PASS / 69 DIFF / 2 EXITDIFF / 348
BUILDFAIL / 6,422 REFUSED**. The loop will keep its own subset runs to 2–3 jobs
while a driver run may be in flight, so the runner's build budget is not
starved.
