# Domain rule change

The catalog and the procedure for changing one of its entries. The catalog itself is
[DOMAIN_RULES](../DOMAIN_RULES.md); its `Status` and `Pinned by` columns are what `make rules-check` verifies.

## The rule

[DOMAIN_RULES](../DOMAIN_RULES.md) catalogs the business rules — who may talk to the bot, what is filtered,
rate-limited or refused — each by a stable `RULE-*` ID, and is **binding for business behaviour**:

- **A cataloged rule changes only in a task that names its `RULE-*` ID**, with the catalog entry and its tagged
  test updated in the same commit. A new rule arrives the same way — never as code first and a catalog line later.
- **Every implemented entry is pinned by a Catch2 case tagged with the same ID** (`[RULE-CHAT-03]`, uppercase with
  hyphens); a `planned` rule has no code and no test until its phase lands. `make rules-check` (in the gate) fails
  on an implemented rule without a pin, a pin naming a case that no longer exists, or a catalog that no longer
  matches its rows.

## The steps

1. Name the `RULE-*` ID in the task file before touching code; a change that alters a cataloged rule without
   naming its ID is out of scope.
2. Add or edit the row in `scripts/gen_domain_rules.py` (the generator owns `docs/DOMAIN_RULES.md`); never edit
   the generated page by hand — `make rules-check` fails when the page and its rows disagree.
3. Add or update the Catch2 case and tag it with the rule ID; a planned rule carries no test until its phase
   lands.
4. Run `python3 scripts/gen_domain_rules.py` to rewrite the page, then `make rules-check` — the gate runs it
   again. The generated page, the row and the tagged test land in one commit.
