# Evals

The on-demand AI regression suite: prompt, persona, grounded recall, tool selection and the confirmation behaviour,
run against the live local llama.cpp server. The full description is [the suite's page](../../docs/EVALS.md); this
directory is the data.

- `cases.jsonl` — one case per line, the format documented in [the suite's page](../../docs/EVALS.md#the-case-format).
- `tools.json` — the OpenAI tool schemas a case names by key. Fixtures until the Tools phase's own catalog exists
  (task 141 replaces them with the real one).

Every case is synthetic data. Never add a real conversation, a real user id, a code someone actually uses or a secret:
the dataset is tracked in git and the model output is printed when a case fails.

```sh
make eval
make eval EVAL_ARGS='--only recall-'
```
