# Group 6 — CLR(1) / LALR(1) Parser Generator

**Live:** [presentation](https://clr-lalr-parser-generator.vercel.app) · [simulator](https://clr-lalr-parser-generator.vercel.app/simulation)

## Files

| File | What it is |
|---|---|
| `clr_lalr.c` | The C program (simple version, for presenting) |
| `clr_lalr.exe` | Compiled program |
| `build.bat` | Rebuilds `clr_lalr.exe` with Visual Studio |
| `run_tests.bat` | Runs all tests in `tests/` and prints PASS/FAIL (35 checks) |
| `presentation.html` | **The presentation**: slide show with Morph-style animations and live simulation; open in Chrome or Edge |
| `simulation.html` | Single-page interactive simulator (all parts on one page) |
| `tests/*.txt` | Ready-made inputs (grammar, empty line, string, empty line) |
| `backup_full_version/` | Older, longer versions of the program (same results) |
| `.vscode/` | Settings so VS Code can build and run with F5 |

## Grammar input rules (same in the C program and both web pages)

| You can write | Example | Meaning |
|---|---|---|
| Spaces between symbols (lab format) | `C -> c C \| d` | c, C / d |
| No spaces | `C->cC\|d`, `S->aSb\|ab` | split into single symbols |
| Epsilon | `#`, `eps`, `epsilon`, `ε`, `λ`, or an empty alternative `A -> a \|` | empty string |
| Any arrow | `->`, `→`, `=>`, `::=` | |
| Alternatives on new lines | `A -> a A` then a line `\| b` | continues the rule above |
| Same left side twice | `A -> a` and `A -> b` | two productions |
| Primes | `E'`, `T''` | one non-terminal |
| Lowercase non-terminals | `expr -> expr + term` | every left side is a non-terminal |
| Multi-letter terminals | `id`, `num`, `if`, `then` … or any word when written with spaces | one terminal |

- Non-terminals: every name on the left of an arrow, and anything starting with a capital letter.
- The first rule's left side is the start symbol; `$` is added by the program (do not write it).
- Epsilon is printed the way you wrote it (e.g. `A -> #`).
- A production written twice (e.g. `S -> BbBa` on two lines) is kept once, with a note.
- Input strings may also be written without spaces (`cdd`, `id+id*id`); `#` or `eps` = empty string.
- Tokens without spaces are split by longest match: known non-terminals, keywords (`id`, `num`,
  `if`, `then`, `else`, `while`, …), a capital letter with primes, otherwise one character.

## Presenting with presentation.html

Double-click `presentation.html` (best in Chrome or Edge, which show the Morph animations; works offline).

| Key / button | Does |
|---|---|
| → , Space, Enter, **Next** | Next animation step, then next slide (like PowerPoint) |
| ← , Backspace | Back |
| **E** or **Edit input** | Open the grammar/string editor on any slide; the slide updates while you type |
| **Show all steps** | Jump to the end of the current slide's animation |
| **F** / **Full screen** | Full screen |
| Home / End | First / last slide |

Slide 4 ("Type a grammar and watch it build") has the editor on the slide itself, with live results.
Type member names on the title slide; they are remembered in this browser.

Slides: title · task · theory · live input · augmented grammar + FIRST · closure of I0 (item by item) ·
GOTO graph (state by state) · CLR states · CLR table (row by row) · same-core states → merge (morph) ·
LALR table · CLR vs LALR · parse animation (token by token, with the table cell used) · stack trace ·
code structure · key code · thank you.

## Run in VS Code (File → Open Folder → this folder)

| Key | Does |
|---|---|
| **F5** | Build and run; type the grammar, an empty line, then the string |
| **Ctrl+Shift+B** | Build only |
| **Terminal → Run Task… → Run demo test** | Build and run `tests\demo.txt` |
| **Terminal → Run Task… → Run a test file…** | Pick any test grammar from a list |

From a terminal:

```powershell
.\build.bat
```

```powershell
Get-Content tests\demo.txt | .\clr_lalr.exe
```

Other compilers also work: `gcc clr_lalr.c -o clr_lalr`

## How the code is organised (for explaining)

The program has 6 parts, in the same order as the algorithm. Each member can explain one part.

**Main variables**

| Name | Meaning |
|---|---|
| `sym[i]`, `term[i]`, `nsym` | name of symbol i; 1 = terminal, 0 = non-terminal; number of symbols |
| `left[p]`, `right[p][k]`, `len[p]`, `nprod` | production p is `left[p] -> right[p][0..len[p]-1]` |
| `Item {p, dot, la}` | LR(1) item [A → α · β , la] (production, dot position, lookahead) |
| `I[i]`, `nI` | the states I0, I1, … (each is a list of items) |
| `go[i][X]` | GOTO(Ii, X) |
| `Table` (`clr`, `lalr`) | `type[r][x]` = s / r / a / g, `val[r][x]` = number, `name[r]` = "36" |
| `grp[i]`, `mem[g][]` | LALR state of Ii; CLR states merged into LALR state g |
| `st[]`, `sy[]`, `top`, `in[]`, `ip` | parser: state stack, symbol stack, input and its position |

### 1. Grammar — `readGrammar`, `addAlt`, `addToken`, `add`
- Pass 1 cuts each line at the arrow (`->`, `=>`, `::=`, `→`) and remembers the left sides.
- Pass 2 splits the right side at `|` (`addAlt`). `addToken` skips epsilon (`#`, `eps`, …)
  and splits text written without spaces (`cC` → `c C`) with `symLen` (longest name first).
- `add` gives every symbol a number. Left sides and capital letters are non-terminals.
- Augment: production 0 is `S' -> S`, and `$` is added.

### 2. FIRST sets — `computeFirst`, `firstOf`
- `first[X][t] = 1` means terminal t is in FIRST(X); `nullable[X] = 1` means X ⇒ ε.
- Repeat over all productions until nothing changes. `firstOf` gives FIRST(β a) for lookaheads.

### 3. LR(1) item sets — `closure`, `buildStates`
- **closure**: for [A → α · B β , a] add [B → · γ , b] for each b in FIRST(β a).
- **goto**: take items with X after the dot, move the dot, then closure.
- `buildStates` starts with I0 = closure([S' → ·S , $]); `same(a, b, 0)` checks if a state already exists.

### 4. ACTION / GOTO table — `buildTable`, `setCell`
- dot before terminal t → **shift**; dot at the end → **reduce** on the lookahead;
  [S' → S· , $] → **accept**; GOTO for non-terminals.
- `setCell` reports a **conflict** if a cell already has a different action.

### 5. LALR(1) — `merge`
- `same(a, b, 1)` compares cores (items without lookaheads). Same core → same LALR state
  (I3 + I6 → I36), lookaheads joined. `buildTable` is used again with `grp[]`.
- Merging can only create **reduce/reduce** conflicts (see `tests/not_lalr.txt`).

### 6. Parser — `parse`
- Look at ACTION[top state, input]: **s** push symbol and state; **r** pop `len[p]` entries,
  push the left side and its GOTO; **acc** accept; empty → ERROR.

## Test grammars

| File | Shows |
|---|---|
| `demo.txt` | The lab demo: 10 CLR states → 7 LALR states, accepted |
| `expr.txt` | E → E + T grammar: 22 CLR states → 12 LALR states |
| `not_lalr.txt` | CLR(1) but **not** LALR(1): merging I6+I9 gives reduce/reduce conflicts → parses with the CLR(1) table |
| `ambiguous.txt` | E → E + E \| E * E: shift/reduce conflicts in both tables → parsing disabled |
| `eps.txt` | A production with `eps` |
| `slr_fail.txt` | S → L = R grammar: 14 → 10 states |
| `hash_eps.txt` | Epsilon written as `#` |
| `no_spaces.txt` | `E->TE'`, `E'->+TE'\|#` … written without spaces (30 → 16 states) |
| `lowercase.txt` | Lowercase non-terminals (`expr`, `term`, `factor`) and a `\|` continuation line |
| `user_eps.txt` | S → AaAb \| BbBa, A → #, B → #: CLR(1) and LALR(1), 10 states, accepts ab and ba |

| `eps_empty.txt` | S → a S b \| #: accepts the empty input `#` and `aabb`, rejects `aab` |
| `invalid_input.txt` | Unknown symbol `x` and incomplete input are rejected |
| `nested_parens.txt` | S → ( S ) S \| #: nested parentheses accepted, unbalanced rejected |
| `nullable.txt` | Nullable A and B: FIRST(S) = { c a b }, closure with ε |
| `multichar.txt` | Terminals `id` and `num`, input written as `id+num+id` |
| `undefined_nt.txt` | `S -> A b` with no rule for A → grammar error |
| `duplicate.txt` | A production written twice → ignored with a note |
| `both_conflict.txt` | S → A \| B, A → a, B → a: conflicts in both tables → parsing disabled |
| `three_conflict.txt` | S → A \| B \| C, all → a: cell shows `r4/r5/r6`, 2 conflicts, parsing disabled |
| `merge3_conflict.txt` | LALR merges 3 states with the same conflict: counted once (2 conflicts) |
| `step_limit.txt` | Long unit chain, 99 symbols: stops at the 1000-step limit |
| `too_many_lines.txt` | 51 grammar lines → error |
| `long_line.txt` | A grammar line over 298 characters → error |

Run them all with `run_tests.bat` (or VS Code: Terminal → Run Task… → Run all tests).
To parse the empty string, type `#` or `eps` at the String prompt (an empty line quits).

## Which table is used for parsing

| CLR(1) conflicts | LALR(1) conflicts | Parsing |
|---|---|---|
| 0 | 0 | uses the LALR(1) table |
| 0 | more than 0 | uses the CLR(1) table |
| more than 0 | more than 0 | not done: "Grammar is not CLR(1) or LALR(1)" |

A conflict cell is shown with both actions, e.g. `s3/r1` (shift 3 or reduce 1), and every conflict is listed
before the table. The C program and both web pages follow the same rules and give the same results
(checked on all files in `tests/`).

## Limits

The C program uses fixed-size arrays. Every limit stops with a clear error message (tested in `run_tests.bat`):

| Limit | Value | Error message |
|---|---|---|
| Grammar lines | 50 | `too many grammar lines (max 50)` |
| Characters in one line | 298 | `line too long (max 298 characters)` (an input-string line is skipped) |
| Symbols you write | 48 (the program adds `S'` and `$`, 50 in total) | `too many symbols (max 48, plus S' and $)` |
| Symbol name length | 9 characters | `symbol name too long (max 9 characters)` |
| Productions you write | 49 (the program adds `S' -> S`) | `too many productions (max 49)` |
| Symbols on one right side | 10 | `right side too long (max 10 symbols)` |
| States | 150 | `too many states (max 150)` |
| Items in one state | 300 | `too many items in one state (max 300)` |
| Input string | 99 symbols | `input too long (max 99 symbols)` |
| Parser stack | 200 entries | `stack full` / `stack full during reduction` |
| Parser steps | 1000 | `step limit (1000) reached` → `Result: parsing stopped` (not "rejected") |
| Actions shown in one conflict cell | 5 (e.g. `r4/r5/r6`) | — |

The web pages use the same step limit (1000) and the same conflict rules, but have no fixed-size arrays,
so the line, symbol, production and state limits above apply only to the C program.

Other rules:
- Without spaces, text is split by longest match (known non-terminals, `id`, `num`, `if`, `then`, …,
  a capital letter with primes, otherwise one character). Put spaces around unusual multi-letter terminals.
- `|` always separates alternatives, so it cannot be a terminal; `$` is reserved for the end marker.
- With more than 10 CLR states, merged names use `_` (e.g. `I6_9`); very long merged names end with `+`.
- Each conflict is counted once, even when LALR merges three or more states with the same conflicting actions.
- The web pages need Chrome or Edge for the Morph animations; everything else works in any browser, offline.
