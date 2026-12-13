/*
 * Group 6 : CLR(1) / LALR(1) Parser Generator
 * Compiler Design Lab - Advanced Bottom-Up Parsing [CLO2]
 *
 * Steps:
 *   1. Read the grammar and augment it  (S' -> S)
 *   2. Find FIRST sets
 *   3. Build canonical LR(1) item sets  (closure + goto)
 *   4. Build CLR(1) ACTION/GOTO table, report conflicts
 *   5. Merge states with the same core -> LALR(1) table
 *   6. Parse an input string and print the stack trace
 *
 * Input example:            S -> C C
 *                           C -> c C | d
 *                           (empty line)
 *                  String:  c d d
 *
 * Also accepted:  S->CC   C -> cC | d   A -> a A | #   (# or eps = empty)
 *                 arrows -> => ::= ,  "| x" on a new line continues the rule
 */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>

#define MAXSYM   40     /* max grammar symbols         */
#define MAXPROD  40     /* max productions             */
#define MAXRHS   10     /* max symbols on a right side */
#define MAXITEM  300    /* max items in one state      */
#define MAXSTATE 150    /* max states                  */

/* ================= 1. GRAMMAR ================= */
char sym[MAXSYM][10];          /* symbol names                    */
int  isTerm[MAXSYM];           /* 1 = terminal, 0 = non-terminal  */
int  nSym = 0;

int lhs[MAXPROD];              /* left side of production p       */
int rhs[MAXPROD][MAXRHS];      /* right side symbols              */
int rhsLen[MAXPROD];           /* number of right side symbols    */
int nProd = 1;                 /* production 0 is S' -> S         */
int dollar;                    /* index of the end marker $       */

/* words that mean the empty string; the first one the user types is used for printing */
char *EPS[] = { "#", "eps", "epsilon", "\xCE\xB5", "\xCE\xBB" };      /* # eps epsilon ε λ */
char epsName[10] = "eps";
/* common multi-letter terminals, so  F->id  or  S->ifEthenS  split correctly */
char *KEYWORDS[] = { "id", "num", "if", "then", "else", "while", "do", "for", "int", "float",
                     "char", "true", "false", "print", "return", "begin", "end", "digit", "letter" };
char lhsName[MAXPROD][10];     /* names written on the left of an arrow */
int  nLhs = 0;

#define COUNT(a) (int)(sizeof(a) / sizeof(a[0]))

int isEps(char *t) {
    for (int i = 0; i < COUNT(EPS); i++) if (strcmp(t, EPS[i]) == 0) return 1;
    return 0;
}

int isLhsName(char *t) {
    for (int i = 0; i < nLhs; i++) if (strcmp(t, lhsName[i]) == 0) return 1;
    return 0;
}

int findSym(char *name) {
    for (int i = 0; i < nSym; i++)
        if (strcmp(sym[i], name) == 0) return i;
    return -1;
}

/* return the index of a symbol, add it if it is new */
int getSym(char *name) {
    int i = findSym(name);
    if (i != -1) return i;
    if (nSym == MAXSYM || strlen(name) >= 10) { printf("Error: too many symbols or name too long: %s\n", name); exit(1); }
    strcpy(sym[nSym], name);
    isTerm[nSym] = !(isupper((unsigned char)name[0]) || isLhsName(name));  /* capital or left side = non-terminal */
    return nSym++;
}

/* length of the first symbol in text written without spaces, e.g. "cC" -> 1, "E'T" -> 2, "id+" -> 2 */
int symbolLength(char *s) {
    int best = 0, n;
    for (int i = 0; i < nLhs; i++) {                        /* a known non-terminal name */
        n = (int)strlen(lhsName[i]);
        if (n > best && strncmp(s, lhsName[i], n) == 0) best = n;
    }
    for (int i = 0; i < COUNT(KEYWORDS); i++) {             /* a keyword like id */
        n = (int)strlen(KEYWORDS[i]);
        if (n > best && strncmp(s, KEYWORDS[i], n) == 0) best = n;
    }
    for (int i = 0; i < COUNT(EPS); i++) {                  /* an epsilon word */
        n = (int)strlen(EPS[i]);
        if (n > best && strncmp(s, EPS[i], n) == 0) best = n;
    }
    if (isupper((unsigned char)s[0])) {                     /* capital letter + primes: E' */
        n = 1;
        while (s[n] == '\'') n++;
        if (n > best) best = n;
    }
    if (best == 0) {                                        /* one character (UTF-8 aware) */
        best = 1;
        if ((unsigned char)s[0] >= 0x80) while ((s[best] & 0xC0) == 0x80) best++;
    }
    return best;
}

int allLowerOrDigits(char *t) {
    for (; *t; t++) if (!islower((unsigned char)*t) && !isdigit((unsigned char)*t) && *t != '_') return 0;
    return 1;
}

int hasLetter(char *t) {
    for (; *t; t++) if (isalpha((unsigned char)*t)) return 1;
    return 0;
}

/* add one right-side token; split it if it was written without spaces (CC -> C C) */
void addToken(char *tok, int manyTokens) {
    int len = (int)strlen(tok);
    if (isEps(tok)) {                                       /* epsilon: add nothing */
        if (strcmp(epsName, "eps") == 0) strcpy(epsName, tok);
        return;
    }
    int whole = symbolLength(tok) == len                    /* already one symbol */
             || (manyTokens && (allLowerOrDigits(tok) || !hasLetter(tok)));  /* "then", "==" */
    if (whole) {
        if (rhsLen[nProd] == MAXRHS) { printf("Error: right side too long\n"); exit(1); }
        rhs[nProd][rhsLen[nProd]++] = getSym(tok);
        return;
    }
    while (*tok) {                                          /* split into symbols */
        char piece[10];
        int n = symbolLength(tok);
        if (n > 9) n = 9;
        strncpy(piece, tok, n);
        piece[n] = '\0';
        addToken(piece, 0);
        tok += n;
    }
}

/* one alternative, e.g. "c C" or "cC" or "#" */
void addAlternative(int A, char *alt) {
    char copy[300], *tok;
    int count = 0;
    if (nProd >= MAXPROD) { printf("Error: too many productions\n"); exit(1); }
    strcpy(copy, alt);
    for (tok = strtok(copy, " \t"); tok; tok = strtok(NULL, " \t")) count++;
    lhs[nProd] = A;
    rhsLen[nProd] = 0;
    for (tok = strtok(alt, " \t"); tok; tok = strtok(NULL, " \t")) addToken(tok, count > 1);
    nProd++;                                                /* empty alternative = epsilon */
}

/* cut the line at the arrow ( ->  →  =>  ::= ) and return the right side, or NULL */
char *splitArrow(char *line) {
    char *arrows[] = { "->", "\xE2\x86\x92", "=>", "::=" };
    char *best = NULL;
    int blen = 0;
    for (int i = 0; i < COUNT(arrows); i++) {
        char *p = strstr(line, arrows[i]);
        if (p != NULL && (best == NULL || p < best)) { best = p; blen = (int)strlen(arrows[i]); }
    }
    if (best == NULL) return NULL;
    *best = '\0';
    return best + blen;
}

void readGrammar(void) {
    char lines[MAXPROD][300], left[MAXPROD][300], *right[MAXPROD];
    int nLines = 0, start = -1;

    printf("Enter the grammar (empty line to finish):\n");
    printf("  A -> x y | z     arrow can be -> => ::=   # or eps = empty   spaces optional (S->CC)\n");
    while (nLines < MAXPROD && fgets(lines[nLines], 300, stdin)) {
        char *t = lines[nLines];
        t[strcspn(t, "\r\n")] = '\0';
        if (strspn(t, " \t") == strlen(t)) {                /* empty line */
            if (nLines > 0) break;
            continue;
        }
        nLines++;
    }
    if (nLines == 0) { printf("Error: empty grammar\n"); exit(1); }

    /* pass 1: find the left side of every line, so we know all non-terminals */
    for (int i = 0; i < nLines; i++) {
        char *t = lines[i] + strspn(lines[i], " \t");
        if (t[0] == '|') {                                  /* "| d" continues the line above */
            if (i == 0) { printf("Error: first line starts with |\n"); exit(1); }
            strcpy(left[i], left[i - 1]);
            right[i] = t + 1;
            continue;
        }
        right[i] = splitArrow(t);
        char *name = strtok(t, " \t");
        if (right[i] == NULL || name == NULL || strtok(NULL, " \t") != NULL) {
            printf("Error in line %d: write it like  A -> x y | z\n", i + 1);
            exit(1);
        }
        if (strlen(name) >= 10) { printf("Error: name too long: %s\n", name); exit(1); }
        strcpy(left[i], name);
        if (!isLhsName(name)) strcpy(lhsName[nLhs++], name);
    }

    /* pass 2: read the right sides, alternatives are separated by | */
    for (int i = 0; i < nLines; i++) {
        int A = getSym(left[i]);
        if (start == -1) start = A;                         /* first line = start symbol */
        char *alt = right[i];
        while (1) {
            char *bar = strchr(alt, '|');
            if (bar != NULL) *bar = '\0';
            addAlternative(A, alt);
            if (bar == NULL) break;
            alt = bar + 1;
        }
    }

    /* augment: add S' -> S as production 0 */
    char name[12];
    strcpy(name, sym[start]);
    do strcat(name, "'"); while (findSym(name) != -1);   /* S', or S'' if S' is used */
    lhs[0] = getSym(name);
    isTerm[lhs[0]] = 0;
    rhs[0][0] = start;
    rhsLen[0] = 1;
    if (findSym("$") != -1) { printf("Error: do not write $, it is added automatically\n"); exit(1); }
    dollar = getSym("$");

    /* every non-terminal needs a production */
    for (int i = 0; i < nSym; i++) {
        int found = 0;
        for (int p = 0; p < nProd; p++) if (lhs[p] == i) found = 1;
        if (!isTerm[i] && !found) { printf("Error: %s has no production\n", sym[i]); exit(1); }
    }
}

void printProduction(int p) {
    printf("%s ->", sym[lhs[p]]);
    if (rhsLen[p] == 0) printf(" %s", epsName);
    for (int k = 0; k < rhsLen[p]; k++) printf(" %s", sym[rhs[p][k]]);
}

/* ================= 2. FIRST SETS ================= */
int first[MAXSYM][MAXSYM];     /* first[X][t] = 1 if terminal t is in FIRST(X) */
int nullable[MAXSYM];          /* 1 if X can derive eps                         */

void computeFirst(void) {
    for (int i = 0; i < nSym; i++)
        if (isTerm[i]) first[i][i] = 1;        /* FIRST(a) = {a} */

    int changed = 1;
    while (changed) {                          /* repeat until nothing changes */
        changed = 0;
        for (int p = 0; p < nProd; p++) {
            int A = lhs[p], k;
            for (k = 0; k < rhsLen[p]; k++) {
                int X = rhs[p][k];
                for (int t = 0; t < nSym; t++)
                    if (first[X][t] && !first[A][t]) { first[A][t] = 1; changed = 1; }
                if (!nullable[X]) break;       /* stop at first non-nullable symbol */
            }
            if (k == rhsLen[p] && !nullable[A]) { nullable[A] = 1; changed = 1; }
        }
    }
}

/* out[] = FIRST( seq[0..n-1] la ) */
void firstOfString(int seq[], int n, int la, int out[]) {
    for (int t = 0; t < nSym; t++) out[t] = 0;
    for (int k = 0; k < n; k++) {
        for (int t = 0; t < nSym; t++)
            if (first[seq[k]][t]) out[t] = 1;
        if (!nullable[seq[k]]) return;
    }
    out[la] = 1;                               /* everything was nullable */
}

/* ================= 3. LR(1) ITEMS AND STATES ================= */
typedef struct {
    int prod, dot, la;         /* [ A -> alpha . beta , la ] */
} Item;

typedef struct {
    Item item[MAXITEM];
    int n;
} State;

State st[MAXSTATE];
int nState = 0;
int go[MAXSTATE][MAXSYM];      /* go[i][X] = state reached from Ii on X (-1 = none) */
int tFrom[MAXSTATE * MAXSYM], tSym[MAXSTATE * MAXSYM], tTo[MAXSTATE * MAXSYM], nTrans = 0;

int hasItem(State *s, int p, int d, int la) {
    for (int i = 0; i < s->n; i++)
        if (s->item[i].prod == p && s->item[i].dot == d && s->item[i].la == la) return 1;
    return 0;
}

void addItem(State *s, int p, int d, int la) {
    if (hasItem(s, p, d, la)) return;
    if (s->n == MAXITEM) { printf("Error: too many items\n"); exit(1); }
    s->item[s->n].prod = p;
    s->item[s->n].dot = d;
    s->item[s->n].la = la;
    s->n++;
}

/* CLOSURE: for [A -> alpha . B beta, a] add [B -> . gamma, b] for every b in FIRST(beta a) */
void closure(State *s) {
    int f[MAXSYM];
    for (int i = 0; i < s->n; i++) {           /* s->n grows while we loop */
        Item it = s->item[i];
        if (it.dot == rhsLen[it.prod]) continue;          /* dot at the end */
        int B = rhs[it.prod][it.dot];
        if (isTerm[B]) continue;                          /* dot before a terminal */
        firstOfString(&rhs[it.prod][it.dot + 1], rhsLen[it.prod] - it.dot - 1, it.la, f);
        for (int p = 0; p < nProd; p++)
            if (lhs[p] == B)
                for (int t = 0; t < nSym; t++)
                    if (f[t]) addItem(s, p, 0, t);
    }
}

/* two states are equal if they have exactly the same items */
int sameState(State *a, State *b) {
    if (a->n != b->n) return 0;
    for (int i = 0; i < a->n; i++)
        if (!hasItem(b, a->item[i].prod, a->item[i].dot, a->item[i].la)) return 0;
    return 1;
}

void buildStates(void) {
    st[0].n = 0;
    addItem(&st[0], 0, 0, dollar);             /* I0 = closure([S' -> .S, $]) */
    closure(&st[0]);
    nState = 1;

    for (int i = 0; i < nState; i++) {
        for (int X = 0; X < nSym; X++) go[i][X] = -1;
        for (int k = 0; k < st[i].n; k++) {    /* every symbol X after a dot */
            Item it = st[i].item[k];
            if (it.dot == rhsLen[it.prod]) continue;
            int X = rhs[it.prod][it.dot];
            if (go[i][X] != -1) continue;      /* X already done */

            State ns;                          /* ns = GOTO(Ii, X) */
            ns.n = 0;
            for (int m = 0; m < st[i].n; m++) {
                Item a = st[i].item[m];
                if (a.dot < rhsLen[a.prod] && rhs[a.prod][a.dot] == X)
                    addItem(&ns, a.prod, a.dot + 1, a.la);    /* move the dot */
            }
            closure(&ns);

            int j;                             /* is it an old state? */
            for (j = 0; j < nState; j++)
                if (sameState(&st[j], &ns)) break;
            if (j == nState) {                 /* new state */
                if (nState == MAXSTATE) { printf("Error: too many states\n"); exit(1); }
                st[nState++] = ns;
            }
            go[i][X] = j;
            tFrom[nTrans] = i; tSym[nTrans] = X; tTo[nTrans] = j; nTrans++;
        }
    }
}

/* Print the items of a state as [C->.cC,c/d].
   For LALR we pass several CLR states and join their lookaheads. */
void printItems(int mem[], int m) {
    State *s = &st[mem[0]];
    for (int k = 0; k < s->n; k++) {
        int p = s->item[k].prod, d = s->item[k].dot, done = 0;
        for (int j = 0; j < k; j++)            /* same core printed before? */
            if (s->item[j].prod == p && s->item[j].dot == d) done = 1;
        if (done) continue;

        printf(" [%s->", sym[lhs[p]]);
        for (int x = 0; x <= rhsLen[p]; x++) {
            if (x == d) printf(".");
            if (x < rhsLen[p]) printf("%s", sym[rhs[p][x]]);
        }
        printf(",");
        int c = 0;
        for (int t = 0; t < nSym; t++) {       /* all lookaheads of this core */
            int found = 0;
            for (int q = 0; q < m; q++)
                if (hasItem(&st[mem[q]], p, d, t)) found = 1;
            if (found) printf("%s%s", c++ ? "/" : "", sym[t]);
        }
        printf("]");
    }
    printf("\n");
}

/* ================= 4. ACTION / GOTO TABLE ================= */
typedef struct {
    char type[MAXSTATE][MAXSYM];   /* 's' shift, 'r' reduce, 'a' accept, 'g' goto, 0 empty */
    int  val[MAXSTATE][MAXSYM];    /* state number or production number                    */
    char name[MAXSTATE][20];       /* row name, e.g. "36"                                  */
    int  rows, conflicts;
} Table;

Table clr, lalr;

void cellText(Table *T, char type, int val, char *buf) {
    if (type == 's') sprintf(buf, "s%s", T->name[val]);
    else if (type == 'r') sprintf(buf, "r%d", val);
    else if (type == 'a') strcpy(buf, "acc");
    else if (type == 'g') strcpy(buf, T->name[val]);
    else strcpy(buf, "");
}

void addAction(Table *T, int row, int col, char type, int val) {
    char old[20], now[20];
    if (T->type[row][col] == 0) {              /* empty cell */
        T->type[row][col] = type;
        T->val[row][col] = val;
        return;
    }
    if (T->type[row][col] == type && T->val[row][col] == val) return;   /* same action */

    cellText(T, T->type[row][col], T->val[row][col], old);
    cellText(T, type, val, now);
    printf("  Conflict in state %s on '%s': %s (%s vs %s)\n", T->name[row], sym[col],
           (type == 's' || T->type[row][col] == 's') ? "shift/reduce" : "reduce/reduce", old, now);
    T->conflicts++;
    /* resolve like yacc: prefer shift; in reduce/reduce keep the smaller production */
    if (type == 's') { T->type[row][col] = 's'; T->val[row][col] = val; }
    else if (type == 'r' && T->type[row][col] == 'r' && val < T->val[row][col]) T->val[row][col] = val;
}

/* map[i] = row of CLR state i  (CLR: map[i] = i,  LALR: map[i] = merged state) */
void buildTable(Table *T, int map[]) {
    for (int i = 0; i < nState; i++) {
        int row = map[i];
        for (int k = 0; k < st[i].n; k++) {
            Item it = st[i].item[k];
            if (it.dot < rhsLen[it.prod]) {                    /* [A -> x . a y, b] */
                int a = rhs[it.prod][it.dot];
                if (isTerm[a]) addAction(T, row, a, 's', map[go[i][a]]);
            } else if (it.prod == 0) {                         /* [S' -> S . , $]   */
                addAction(T, row, dollar, 'a', 0);
            } else {                                           /* [A -> x . , b]    */
                addAction(T, row, it.la, 'r', it.prod);
            }
        }
        for (int X = 0; X < nSym; X++)                         /* GOTO part */
            if (!isTerm[X] && go[i][X] != -1) {
                T->type[row][X] = 'g';
                T->val[row][X] = map[go[i][X]];
            }
    }
}

void printTable(Table *T, char *title) {
    char buf[20];
    printf("\n%s table:\nState |", title);
    for (int t = 0; t < nSym; t++) if (isTerm[t]) printf(" %-5s", sym[t]);
    printf(" |");
    for (int X = 0; X < nSym; X++) if (!isTerm[X] && X != lhs[0]) printf(" %-5s", sym[X]);
    printf("\n");
    for (int r = 0; r < T->rows; r++) {
        printf("%-5s |", T->name[r]);
        for (int t = 0; t < nSym; t++)
            if (isTerm[t]) { cellText(T, T->type[r][t], T->val[r][t], buf); printf(" %-5s", buf); }
        printf(" |");
        for (int X = 0; X < nSym; X++)
            if (!isTerm[X] && X != lhs[0]) { cellText(T, T->type[r][X], T->val[r][X], buf); printf(" %-5s", buf); }
        printf("\n");
    }
}

/* ================= 5. LALR(1): MERGE SAME-CORE STATES ================= */
int group[MAXSTATE];           /* group[i] = LALR state of CLR state i */
int mem[MAXSTATE][MAXSTATE];   /* mem[g]   = CLR states merged into g  */
int nMem[MAXSTATE];
int nGroup = 0;

int hasCore(State *s, int p, int d) {
    for (int i = 0; i < s->n; i++)
        if (s->item[i].prod == p && s->item[i].dot == d) return 1;
    return 0;
}

/* same core = same items when we ignore the lookahead */
int sameCore(State *a, State *b) {
    for (int i = 0; i < a->n; i++) if (!hasCore(b, a->item[i].prod, a->item[i].dot)) return 0;
    for (int i = 0; i < b->n; i++) if (!hasCore(a, b->item[i].prod, b->item[i].dot)) return 0;
    return 1;
}

void mergeStates(void) {
    for (int i = 0; i < nState; i++) {
        int g;
        for (g = 0; g < nGroup; g++)
            if (sameCore(&st[mem[g][0]], &st[i])) break;
        if (g == nGroup) nGroup++;             /* new group */
        group[i] = g;
        mem[g][nMem[g]++] = i;
    }
    /* name of merged state: I3 + I6 -> "36"  (with "_" if numbers have 2 digits) */
    for (int g = 0; g < nGroup; g++) {
        char num[10];
        lalr.name[g][0] = '\0';
        for (int k = 0; k < nMem[g]; k++) {
            sprintf(num, (k > 0 && nState > 10) ? "_%d" : "%d", mem[g][k]);
            strcat(lalr.name[g], num);
        }
    }
}

/* ================= 6. PARSER ================= */
void parse(Table *T, char *line) {
    int input[100], n = 0;
    char *tok = strtok(line, " \t\r\n");
    while (tok != NULL) {
        char *t = tok;
        while (*t && !isEps(tok)) {            /* "cdd" is read as c d d (longest terminal first) */
            int best = -1, blen = 0;
            for (int s = 0; s < nSym; s++) {
                int len = (int)strlen(sym[s]);
                if (isTerm[s] && s != dollar && len > blen && strncmp(t, sym[s], len) == 0) { best = s; blen = len; }
            }
            if (best == -1 || n >= 99) {
                printf("Error: '%s' is not a terminal of the grammar\n", t);
                return;
            }
            input[n++] = best;
            t += blen;
        }
        tok = strtok(NULL, " \t\r\n");
    }
    input[n] = dollar;                         /* add end marker */

    int stState[200], stSym[200], top = 0, ip = 0;
    stState[0] = 0;                            /* stack starts with state 0 */

    printf("\n%-28s %18s   %s\n", "Stack", "Input", "Action");
    for (int step = 0; step < 500; step++) {
        char stack[600] = "", inp[600] = "";
        for (int i = 0; i <= top; i++) {       /* stack as text: 0 c 36 d 47 */
            if (i > 0) { strcat(stack, " "); strcat(stack, sym[stSym[i]]); strcat(stack, " "); }
            strcat(stack, T->name[stState[i]]);
        }
        for (int i = ip; i <= n; i++) {        /* remaining input as text */
            strcat(inp, sym[input[i]]);
            if (i < n) strcat(inp, " ");
        }
        printf("%-28s %18s   ", stack, inp);

        int s = stState[top], a = input[ip];
        char type = T->type[s][a];
        int val = T->val[s][a];

        if (type == 's') {                     /* SHIFT: push symbol and state */
            printf("s%s\n", T->name[val]);
            if (top == 198) { printf("Error: stack full\n"); break; }
            top++;
            stSym[top] = a;
            stState[top] = val;
            ip++;
        } else if (type == 'r') {              /* REDUCE: pop |rhs|, then GOTO */
            printf("r%d: ", val);
            printProduction(val);
            printf("\n");
            top -= rhsLen[val];
            int A = lhs[val];
            if (T->type[stState[top]][A] != 'g') { printf("Error: no GOTO\n"); break; }
            top++;
            stSym[top] = A;
            stState[top] = T->val[stState[top - 1]][A];
        } else if (type == 'a') {              /* ACCEPT */
            printf("ACCEPTED\n");
            printf("\nResult: the string is ACCEPTED\n");
            return;
        } else {                               /* empty cell = ERROR */
            printf("ERROR (no action for state %s on '%s')\n", T->name[s], sym[a]);
            break;
        }
    }
    printf("\nResult: the string is REJECTED\n");
}

/* ================= MAIN ================= */
int main(void) {
    char line[300];

    /* 1. grammar */
    readGrammar();
    printf("\nProductions:\n");
    for (int p = 0; p < nProd; p++) { printf("  %d) ", p); printProduction(p); printf("\n"); }

    /* 2. FIRST sets */
    computeFirst();
    printf("\nFIRST sets:\n");
    for (int X = 0; X < nSym; X++) {
        if (isTerm[X] || X == lhs[0]) continue;
        printf("  FIRST(%s) = {", sym[X]);
        for (int t = 0; t < nSym; t++) if (first[X][t]) printf(" %s", sym[t]);
        if (nullable[X]) printf(" eps");
        printf(" }\n");
    }

    /* 3. CLR(1) item sets */
    buildStates();
    printf("\nCLR(1) states (%d): (lookahead after the comma)\n", nState);
    for (int i = 0; i < nState; i++) {
        int one[1] = { i };
        printf("I%d:", i);
        printItems(one, 1);
    }
    printf("\nTransitions:");
    for (int k = 0; k < nTrans; k++) {
        if (k % 7 == 0) printf("\n ");
        printf(" I%d-%s->I%d", tFrom[k], sym[tSym[k]], tTo[k]);
    }
    printf("\n");

    /* 4. CLR(1) table */
    int same[MAXSTATE];
    for (int i = 0; i < nState; i++) { same[i] = i; sprintf(clr.name[i], "%d", i); }
    clr.rows = nState;
    printf("\nBuilding CLR(1) table...\n");
    buildTable(&clr, same);
    printTable(&clr, "CLR(1)");
    if (clr.conflicts == 0) printf("\nDecision: CLR(1) (no conflict)\n");
    else printf("\nDecision: NOT CLR(1) - %d conflict(s), grammar is not LR(1)\n", clr.conflicts);

    /* 5. LALR(1) */
    mergeStates();
    printf("\nMerging:");
    int any = 0;
    for (int g = 0; g < nGroup; g++) {
        if (nMem[g] < 2) continue;
        printf("%s ", any++ ? "," : "");
        for (int k = 0; k < nMem[g]; k++) printf("%sI%d", k ? "+" : "", mem[g][k]);
        printf(" = I%s", lalr.name[g]);
    }
    if (!any) printf(" no states with the same core");
    printf(" -> %d states\n", nGroup);

    printf("\nLALR(1) states (%d):\n", nGroup);
    for (int g = 0; g < nGroup; g++) { printf("I%s:", lalr.name[g]); printItems(mem[g], nMem[g]); }

    lalr.rows = nGroup;
    printf("\nBuilding LALR(1) table...\n");
    buildTable(&lalr, group);
    printTable(&lalr, "LALR(1)");
    if (lalr.conflicts == 0) printf("\nDecision: LALR(1) (no conflict after merging)\n");
    else if (clr.conflicts == 0) printf("\nDecision: NOT LALR(1) - merging made %d conflict(s), use CLR(1)\n", lalr.conflicts);
    else printf("\nDecision: NOT LALR(1) - %d conflict(s)\n", lalr.conflicts);
    printf("\nComparison: CLR(1) = %d states, LALR(1) = %d states\n", nState, nGroup);

    /* 6. parse strings (LALR table if it has no conflict, else CLR table) */
    Table *T = &lalr;
    if (lalr.conflicts > 0 && clr.conflicts == 0) T = &clr;
    printf("\nParsing with the %s table.\n", T == &lalr ? "LALR(1)" : "CLR(1)");
    while (1) {
        printf("\nString (empty line to quit): ");
        if (!fgets(line, sizeof line, stdin)) break;
        line[strcspn(line, "\r\n")] = '\0';         /* remove the newline */
        if (strspn(line, " \t") == strlen(line)) break;   /* empty line = quit */
        printf("%s\n", line);
        parse(T, line);
    }
    return 0;
}
