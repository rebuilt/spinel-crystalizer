# Experiment notes

One file per design question, named `<YYYY-MM-DD>-<slug>.md`. The point is that a
future iteration (possibly after compaction) can re-run the experiment and reach
the same conclusion without re-deriving it.

Template:

```md
# <question>

- Date:
- Corpus keys / files:
- Hypothesis:
- Cheapest discriminating test:
- Command(s):
- Result:
- Conclusion: keep / discard / needs a wider test
- Follow-up:
```

Rules:

- Work in `/tmp/exp/<slug>/`, never in tracked test directories.
- An experiment that disproves the plan is a success; record it.
- If the experiment needs more than a handful of programs, say so and let the
  driver's corpus run answer it instead.
