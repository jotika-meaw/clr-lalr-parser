/*  Group 6 : CLR(1) / LALR(1) Parser Generator
 *
 *  1. Read the grammar, add S' -> S     4. Build the CLR(1) table, find conflicts
 *  2. FIRST sets                         5. Merge same-core states -> LALR(1)
 *  3. LR(1) item sets (closure, goto)    6. Parse a string, print the stack
 *
 *  Input:  S -> C C          also OK:  S->CC   C -> cC | d   A -> a A | #
 *          C -> c C | d                arrows -> => ::=   "| d" on a new line
 *          (empty line)                # or eps = epsilon (empty string)
 *  String: c d d
 */
#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX  50     /* max symbols / productions / lines */
#define MAXI 300    /* max items in one state            */
#define MAXS 150    /* max states                        */
#define MAXSTACK 200   /* parser stack size                 */
#define MAXSTEPS 1000  /* parser step limit (same in the web pages) */

void error(char *msg) { printf("Error: %s\n", msg); exit(1); }

/* ================= 1. GRAMMAR ================= */
char sym[MAX][10];                  /* symbol names                    */
int  term[MAX];                     /* 1 = terminal, 0 = non-terminal  */
int  nsym = 0;

int left[MAX], right[MAX][10], len[MAX];   /* production p:  left[p] -> right[p][0..len[p]-1] */
int nprod = 1;                      /* production 0 is S' -> S         */
int dollar;                         /* symbol number of $              */

char heads[MAX][10];                /* names written left of an arrow  */
int  nheads = 0;
char eps[10] = "eps";               /* how epsilon is printed          */
char EPS[][10]   = { "#", "eps", "epsilon", "\xCE\xB5", "\xCE\xBB" };   /* # eps epsilon ε λ */
char WORDS[][10] = { "id", "num", "if", "then", "else", "while", "do", "for", "int", "float",
                     "char", "true", "false", "print", "return", "begin", "end", "digit", "letter" };
#define NEPS   5
#define NWORDS 19

int inList(char *s, char list[][10], int n) {
    for (int i = 0; i < n; i++) if (strcmp(s, list[i]) == 0) return 1;
    return 0;
}

int find(char *s) {                 /* number of symbol s, or -1 */
    for (int i = 0; i < nsym; i++) if (strcmp(sym[i], s) == 0) return i;
    return -1;
}

int add(char *s) {                  /* number of symbol s (added if new) */
    int i = find(s);
    if (i >= 0) return i;
    if (nsym == MAX) error("too many symbols (max 48, plus S' and $)");
    if (strlen(s) > 9) error("symbol name too long (max 9 characters)");
    strcpy(sym[nsym], s);
    term[nsym] = !(isupper((unsigned char)s[0]) || inList(s, heads, nheads));
    return nsym++;
}

int longest(char *s, char list[][10], int n, int best) {   /* longest word of list that starts s */
    for (int i = 0; i < n; i++) {
        int k = (int)strlen(list[i]);
        if (k > best && strncmp(s, list[i], k) == 0) best = k;
    }
    return best;
}

int symLen(char *s) {               /* length of the first symbol in "cC", "E'T", "id+" ... */
    int n = longest(s, heads, nheads, 0);
    n = longest(s, WORDS, NWORDS, n);
    n = longest(s, EPS, NEPS, n);
    if (isupper((unsigned char)s[0])) {          /* capital letter + primes: E' */
        int k = 1;
        while (s[k] == '\'') k++;
        if (k > n) n = k;
    }
    if (n == 0) {                                /* else one character (UTF-8 safe) */
        n = 1;
        while (((unsigned char)s[n] & 0xC0) == 0x80) n++;
    }
    return n;
}

void addToken(char *t, int many) {  /* add a right-side token; split "cC" into c C */
    int n = (int)strlen(t), lower = 1, letter = 0;
    if (inList(t, EPS, NEPS)) {                  /* epsilon adds nothing */
        if (strcmp(eps, "eps") == 0) strcpy(eps, t);
        return;
    }
    for (int i = 0; i < n; i++) {
        if (!islower((unsigned char)t[i]) && !isdigit((unsigned char)t[i]) && t[i] != '_') lower = 0;
        if (isalpha((unsigned char)t[i])) letter = 1;
    }
    if (symLen(t) == n || (many && (lower || !letter))) {   /* one symbol: C  id  E'  then  == */
        if (len[nprod] == 10) error("right side too long (max 10 symbols)");
        right[nprod][len[nprod]++] = add(t);
        return;
    }
    while (*t) {                                 /* written without spaces */
        char part[10];
        int k = symLen(t);
        if (k > 9) k = 9;
        strncpy(part, t, k);
        part[k] = '\0';
        addToken(part, 0);
        t += k;
    }
}

void printProd(int p) {
    printf("%s ->", sym[left[p]]);
    if (len[p] == 0) printf(" %s", eps);
    for (int k = 0; k < len[p]; k++) printf(" %s", sym[right[p][k]]);
}

void addAlt(int A, char *alt) {     /* one alternative: "c C", "cC" or "#" */
    char copy[300], *t;
    int count = 0;
    if (nprod == MAX) error("too many productions (max 49)");
    strcpy(copy, alt);
    for (t = strtok(copy, " \t"); t; t = strtok(NULL, " \t")) count++;
    left[nprod] = A;
    len[nprod] = 0;
    for (t = strtok(alt, " \t"); t; t = strtok(NULL, " \t")) addToken(t, count > 1);
    for (int q = 1; q < nprod; q++)              /* same production written twice: keep one */
        if (left[q] == A && len[q] == len[nprod] && memcmp(right[q], right[nprod], len[q] * sizeof(int)) == 0) {
            printf("Note: duplicate production ignored: ");
            printProd(nprod);
            printf("\n");
            return;
        }
    nprod++;                                     /* empty alternative = epsilon */
}

void readGrammar(void) {
    char line[MAX][300], buf[300], head[MAX][10], extra[10], *body[MAX];
    char *arrows[] = { "->", "=>", "::=", "\xE2\x86\x92" };   /* -> => ::= → */
    int n = 0, start = -1;

    printf("Enter the grammar, empty line to finish (# = epsilon):\n");
    while (fgets(buf, 300, stdin)) {
        if (!strchr(buf, '\n') && !feof(stdin)) error("line too long (max 298 characters)");
        buf[strcspn(buf, "\r\n")] = '\0';
        if (strspn(buf, " \t") == strlen(buf)) {      /* empty line ends the grammar */
            if (n > 0) break;
            continue;
        }
        if (n == MAX) error("too many grammar lines (max 50)");
        strcpy(line[n++], buf);
    }
    if (n == 0) error("empty grammar");

    for (int i = 0; i < n; i++) {               /* pass 1: cut at the arrow, remember left sides */
        char *s = line[i] + strspn(line[i], " \t"), *a = NULL;
        int k = 0;
        if (s[0] == '|') {                       /* "| d" continues the rule above */
            if (i == 0) error("first line starts with |");
            strcpy(head[i], head[i - 1]);
            body[i] = s + 1;
            continue;
        }
        for (int j = 0; j < 4; j++) {            /* first arrow in the line */
            char *p = strstr(s, arrows[j]);
            if (p && (a == NULL || p < a)) { a = p; k = (int)strlen(arrows[j]); }
        }
        if (a == NULL) error("write rules like  A -> x y | z");
        *a = '\0';
        body[i] = a + k;
        if (sscanf(s, "%9s %9s", head[i], extra) != 1) error("left side must be one name");
        if (!inList(head[i], heads, nheads)) strcpy(heads[nheads++], head[i]);
    }

    for (int i = 0; i < n; i++) {               /* pass 2: right sides, split at | */
        int A = add(head[i]);
        char *alt = body[i];
        if (start < 0) start = A;                /* first rule = start symbol */
        while (1) {
            char *bar = strchr(alt, '|');
            if (bar) *bar = '\0';
            addAlt(A, alt);
            if (!bar) break;
            alt = bar + 1;
        }
    }

    char s2[12];                                 /* augment: S' -> S */
    strcpy(s2, sym[start]);
    do {
        if (strlen(s2) > 8) error("start symbol name too long");
        strcat(s2, "'");
    } while (find(s2) >= 0);
    left[0] = add(s2);
    term[left[0]] = 0;
    right[0][0] = start;
    len[0] = 1;
    if (find("$") >= 0) error("do not write $, it is added automatically");
    dollar = add("$");

    for (int i = 0; i < nsym; i++) {             /* every non-terminal needs a production */
        int ok = term[i];
        for (int p = 0; p < nprod; p++) if (left[p] == i) ok = 1;
        if (!ok) { printf("Error: %s has no production\n", sym[i]); exit(1); }
    }
}

/* ================= 2. FIRST SETS ================= */
int first[MAX][MAX];                /* first[X][t] = 1 : terminal t is in FIRST(X) */
int nullable[MAX];                  /* 1 : X can derive epsilon                    */

void computeFirst(void) {
    for (int i = 0; i < nsym; i++) if (term[i]) first[i][i] = 1;
    for (int changed = 1; changed; ) {          /* repeat until nothing changes */
        changed = 0;
        for (int p = 0; p < nprod; p++) {
            int A = left[p], k;
            for (k = 0; k < len[p]; k++) {
                int X = right[p][k];
                for (int t = 0; t < nsym; t++)
                    if (first[X][t] && !first[A][t]) first[A][t] = changed = 1;
                if (!nullable[X]) break;
            }
            if (k == len[p] && !nullable[A]) nullable[A] = changed = 1;
        }
    }
}

void firstOf(int *s, int n, int la, int out[]) {   /* out = FIRST(s[0..n-1] la) */
    for (int t = 0; t < nsym; t++) out[t] = 0;
    for (int k = 0; k < n; k++) {
        for (int t = 0; t < nsym; t++) if (first[s[k]][t]) out[t] = 1;
        if (!nullable[s[k]]) return;
    }
    out[la] = 1;
}

/* ================= 3. LR(1) ITEM SETS ================= */
typedef struct { int p, dot, la; } Item;           /* [ A -> x . y , la ] */
typedef struct { Item it[MAXI]; int n; } State;

State I[MAXS];                      /* I0, I1, I2 ...                   */
int nI = 0;
int go[MAXS][MAX];                  /* go[i][X] = GOTO(Ii, X), -1 = none */
int edgeFrom[MAXS * MAX], edgeSym[MAXS * MAX], edgeTo[MAXS * MAX], nedge = 0;

int has(State *s, int p, int dot, int la) {        /* la = -1 : any lookahead */
    for (int i = 0; i < s->n; i++)
        if (s->it[i].p == p && s->it[i].dot == dot && (la < 0 || s->it[i].la == la)) return 1;
    return 0;
}

void addItem(State *s, int p, int dot, int la) {
    if (has(s, p, dot, la)) return;
    if (s->n == MAXI) error("too many items in one state (max 300)");
    s->it[s->n].p = p;
    s->it[s->n].dot = dot;
    s->it[s->n].la = la;
    s->n++;
}

/* CLOSURE: [A -> x . B y, a]  adds  [B -> . z, b]  for every b in FIRST(y a) */
void closure(State *s) {
    int f[MAX];
    for (int i = 0; i < s->n; i++) {             /* s->n grows inside the loop */
        Item a = s->it[i];
        if (a.dot == len[a.p] || term[right[a.p][a.dot]]) continue;
        int B = right[a.p][a.dot];
        firstOf(&right[a.p][a.dot + 1], len[a.p] - a.dot - 1, a.la, f);
        for (int p = 0; p < nprod; p++)
            if (left[p] == B)
                for (int t = 0; t < nsym; t++)
                    if (f[t]) addItem(s, p, 0, t);
    }
}

int same(State *a, State *b, int core) {          /* same items? core = 1 : ignore lookaheads */
    for (int i = 0; i < a->n; i++) if (!has(b, a->it[i].p, a->it[i].dot, core ? -1 : a->it[i].la)) return 0;
    for (int i = 0; i < b->n; i++) if (!has(a, b->it[i].p, b->it[i].dot, core ? -1 : b->it[i].la)) return 0;
    return 1;
}

void buildStates(void) {
    addItem(&I[0], 0, 0, dollar);                /* I0 = closure([S' -> .S, $]) */
    closure(&I[0]);
    nI = 1;
    for (int i = 0; i < nI; i++) {
        for (int x = 0; x < nsym; x++) go[i][x] = -1;
        for (int k = 0; k < I[i].n; k++) {       /* every symbol X after a dot */
            Item a = I[i].it[k];
            if (a.dot == len[a.p]) continue;
            int X = right[a.p][a.dot];
            if (go[i][X] != -1) continue;

            State s;                             /* s = GOTO(Ii, X): move the dot over X */
            s.n = 0;
            for (int m = 0; m < I[i].n; m++) {
                Item b = I[i].it[m];
                if (b.dot < len[b.p] && right[b.p][b.dot] == X) addItem(&s, b.p, b.dot + 1, b.la);
            }
            closure(&s);

            int j = 0;                           /* old state or new state? */
            while (j < nI && !same(&I[j], &s, 0)) j++;
            if (j == nI) {
                if (nI == MAXS) error("too many states (max 150)");
                I[nI++] = s;
            }
            go[i][X] = j;
            edgeFrom[nedge] = i; edgeSym[nedge] = X; edgeTo[nedge] = j; nedge++;
        }
    }
}

/* print items like [C->.cC,c/d]; for LALR the lookaheads of all members are joined */
void printItems(int mem[], int m) {
    State *s = &I[mem[0]];
    for (int k = 0; k < s->n; k++) {
        int p = s->it[k].p, d = s->it[k].dot, done = 0, c = 0;
        for (int j = 0; j < k; j++) if (s->it[j].p == p && s->it[j].dot == d) done = 1;
        if (done) continue;                      /* this core is already printed */
        printf(" [%s->", sym[left[p]]);
        for (int x = 0; x <= len[p]; x++) {
            if (x == d) printf(".");
            if (x < len[p]) printf("%s", sym[right[p][x]]);
        }
        printf(",");
        for (int t = 0; t < nsym; t++) {
            int found = 0;
            for (int q = 0; q < m; q++) if (has(&I[mem[q]], p, d, t)) found = 1;
            if (found) printf("%s%s", c++ ? "/" : "", sym[t]);
        }
        printf("]");
    }
    printf("\n");
}

/* ================= 4. ACTION / GOTO TABLE ================= */
typedef struct {
    char type[MAXS][MAX];           /* 's' shift  'r' reduce  'a' accept  'g' goto  0 empty */
    int  val[MAXS][MAX];            /* state number or production number                   */
    char xt[MAXS][MAX][4];          /* other actions of a conflict cell (up to 4)          */
    int  xv[MAXS][MAX][4];
    char nx[MAXS][MAX];             /* how many other actions                              */
    char name[MAXS][20];            /* row name, e.g. "36"                                 */
    int  rows, conflicts;
} Table;

Table clr, lalr;

void cellText(Table *T, char type, int v, char *buf) {
    if (type == 's') sprintf(buf, "s%s", T->name[v]);
    else if (type == 'r') sprintf(buf, "r%d", v);
    else if (type == 'a') strcpy(buf, "acc");
    else if (type == 'g') strcpy(buf, T->name[v]);
    else buf[0] = '\0';
}

void setCell(Table *T, int r, int c, char type, int v) {
    char *t0 = &T->type[r][c], a[24], b[24];
    int *v0 = &T->val[r][c];
    if (*t0 == 0) { *t0 = type; *v0 = v; return; }
    if (*t0 == type && *v0 == v) return;                       /* same action again */
    for (int k = 0; k < T->nx[r][c]; k++)                      /* conflict already counted */
        if (T->xt[r][c][k] == type && T->xv[r][c][k] == v) return;
    cellText(T, *t0, *v0, a);                    /* a different action = conflict */
    cellText(T, type, v, b);
    printf("  Conflict in state %s on '%s': %s (%s vs %s)\n", T->name[r], sym[c],
           (type == 's' || *t0 == 's') ? "shift/reduce" : "reduce/reduce", a, b);
    T->conflicts++;
    if (type == 's' || (type == 'r' && *t0 == 'r' && v < *v0)) {   /* keep shift, or the smaller rule */
        char tt = *t0; int vv = *v0;
        *t0 = type; *v0 = v;
        type = tt; v = vv;                       /* the old one becomes an "other" action */
    }
    if (T->nx[r][c] < 4) {
        T->xt[r][c][(int)T->nx[r][c]] = type;
        T->xv[r][c][(int)T->nx[r][c]] = v;
        T->nx[r][c]++;
    }
}

void buildTable(Table *T, int map[]) {           /* map[i] = row of state Ii */
    for (int i = 0; i < nI; i++) {
        int r = map[i];
        for (int k = 0; k < I[i].n; k++) {
            Item a = I[i].it[k];
            if (a.dot < len[a.p]) {              /* [A -> x . t y, b]  shift t */
                int t = right[a.p][a.dot];
                if (term[t]) setCell(T, r, t, 's', map[go[i][t]]);
            }
            else if (a.p == 0) setCell(T, r, dollar, 'a', 0);   /* [S' -> S . , $]  accept */
            else setCell(T, r, a.la, 'r', a.p);                 /* [A -> x . , b]   reduce */
        }
        for (int X = 0; X < nsym; X++)
            if (!term[X] && go[i][X] != -1) { T->type[r][X] = 'g'; T->val[r][X] = map[go[i][X]]; }
    }
}

void printTable(Table *T, char *title) {
    char buf[120];
    printf("\n%s table:\nState |", title);
    for (int pass = 0; pass < 2; pass++) {       /* pass 0: terminals, pass 1: non-terminals */
        for (int x = 0; x < nsym; x++)
            if (term[x] == !pass && x != left[0]) printf(" %-5s", sym[x]);
        if (pass == 0) printf(" |");
    }
    printf("\n");
    for (int r = 0; r < T->rows; r++) {
        printf("%-5s |", T->name[r]);
        for (int pass = 0; pass < 2; pass++) {
            for (int x = 0; x < nsym; x++)
                if (term[x] == !pass && x != left[0]) {
                    cellText(T, T->type[r][x], T->val[r][x], buf);
                    for (int k = 0; k < T->nx[r][x]; k++) {   /* conflict: all actions, e.g. r4/r5/r6 */
                        strcat(buf, "/");
                        cellText(T, T->xt[r][x][k], T->xv[r][x][k], buf + strlen(buf));
                    }
                    printf(" %-5s", buf);
                }
            if (pass == 0) printf(" |");
        }
        printf("\n");
    }
}

/* ================= 5. LALR(1): MERGE SAME-CORE STATES ================= */
int grp[MAXS];                      /* grp[i] = LALR state of Ii        */
int mem[MAXS][MAXS], nmem[MAXS];    /* members of each LALR state       */
int ng = 0;

void merge(void) {
    for (int i = 0; i < nI; i++) {
        int g = 0;
        while (g < ng && !same(&I[mem[g][0]], &I[i], 1)) g++;
        if (g == ng) ng++;
        grp[i] = g;
        mem[g][nmem[g]++] = i;
    }
    for (int g = 0; g < ng; g++)                 /* name: I3 + I6 -> "36" ("3_16" if > 10 states) */
        for (int k = 0; k < nmem[g]; k++) {
            char num[10];
            sprintf(num, (k > 0 && nI > 10) ? "_%d" : "%d", mem[g][k]);
            if (strlen(lalr.name[g]) + strlen(num) > 15) { strcat(lalr.name[g], "+"); break; }   /* too long */
            strcat(lalr.name[g], num);
        }
}

/* ================= 6. PARSER ================= */
void parse(Table *T, char *line) {
    int in[100], n = 0, st[MAXSTACK], sy[MAXSTACK], top = 0, ip = 0, step;   /* st = state stack, sy = symbol stack */
    for (char *w = strtok(line, " \t"); w; w = strtok(NULL, " \t")) {
        if (inList(w, EPS, NEPS)) continue;      /* # = empty string */
        while (*w) {                             /* "cdd" is read as c d d */
            int best = -1, bl = 0;
            for (int s = 0; s < nsym; s++) {
                int k = (int)strlen(sym[s]);
                if (term[s] && s != dollar && k > bl && strncmp(w, sym[s], k) == 0) { best = s; bl = k; }
            }
            if (best < 0) { printf("Error: '%s' is not a terminal of the grammar\n", w); return; }
            if (n == 99) { printf("Error: input too long (max 99 symbols)\n"); return; }
            in[n++] = best;
            w += bl;
        }
    }
    in[n] = dollar;
    st[0] = 0;

    printf("\n%-28s %18s   %s\n", "Stack", "Input", "Action");
    for (step = 0; step < MAXSTEPS; step++) {
        int ws = printf("%s", T->name[st[0]]), wi = 0;     /* stack: 0 c 36 d 47 */
        for (int i = 1; i <= top; i++) ws += printf(" %s %s", sym[sy[i]], T->name[st[i]]);
        for (int i = ip; i <= n; i++) wi += (int)strlen(sym[in[i]]) + (i < n);
        printf("%*s", (ws < 28 ? 28 - ws : 0) + 1 + (wi < 18 ? 18 - wi : 0), "");
        for (int i = ip; i <= n; i++) printf(i < n ? "%s " : "%s", sym[in[i]]);   /* input: d d $ */
        printf("   ");

        int s = st[top], a = in[ip], v = T->val[s][a];
        char type = T->type[s][a];
        if (type == 's') {                       /* SHIFT: push a and state v */
            printf("s%s\n", T->name[v]);
            if (top + 1 >= MAXSTACK) { printf("Error: stack full\n"); break; }
            top++; sy[top] = a; st[top] = v; ip++;
        } else if (type == 'r') {                /* REDUCE by rule v: pop, then GOTO */
            printf("r%d: ", v); printProd(v); printf("\n");
            if (top < len[v]) { printf("Error: stack underflow\n"); break; }
            top -= len[v];
            if (T->type[st[top]][left[v]] != 'g') { printf("Error: no GOTO\n"); break; }
            if (top + 1 >= MAXSTACK) { printf("Error: stack full during reduction\n"); break; }
            top++; sy[top] = left[v]; st[top] = T->val[st[top - 1]][left[v]];
        } else if (type == 'a') {                /* ACCEPT */
            printf("ACCEPTED\n\nResult: the string is ACCEPTED\n");
            return;
        } else {                                 /* empty cell */
            printf("ERROR (no action for state %s on '%s')\n", T->name[s], sym[a]);
            break;
        }
    }
    if (step == MAXSTEPS) printf("Error: step limit (%d) reached\n\nResult: parsing stopped\n", MAXSTEPS);
    else printf("\nResult: the string is REJECTED\n");
}

/* ================= MAIN ================= */
int main(void) {
    char line[300];
    int self[MAXS];

    readGrammar();                               /* 1 */
    printf("\nProductions:\n");
    for (int p = 0; p < nprod; p++) { printf("  %d) ", p); printProd(p); printf("\n"); }

    computeFirst();                              /* 2 */
    printf("\nFIRST sets:\n");
    for (int X = 0; X < nsym; X++) {
        if (term[X] || X == left[0]) continue;
        printf("  FIRST(%s) = {", sym[X]);
        for (int t = 0; t < nsym; t++) if (first[X][t]) printf(" %s", sym[t]);
        printf("%s }\n", nullable[X] ? " eps" : "");
    }

    buildStates();                               /* 3 */
    printf("\nCLR(1) states (%d): (lookahead after the comma)\n", nI);
    for (int i = 0; i < nI; i++) { printf("I%d:", i); self[i] = i; printItems(&self[i], 1); }
    printf("\nTransitions:");
    for (int e = 0; e < nedge; e++) {
        if (e % 7 == 0) printf("\n ");
        printf(" I%d-%s->I%d", edgeFrom[e], sym[edgeSym[e]], edgeTo[e]);
    }
    printf("\n");

    for (int i = 0; i < nI; i++) sprintf(clr.name[i], "%d", i);   /* 4 */
    clr.rows = nI;
    printf("\nBuilding CLR(1) table...\n");
    buildTable(&clr, self);
    printTable(&clr, "CLR(1)");
    if (clr.conflicts == 0) printf("\nDecision: CLR(1) (no conflict)\n");
    else printf("\nDecision: NOT CLR(1) - %d conflict(s), grammar is not LR(1)\n", clr.conflicts);

    merge();                                     /* 5 */
    printf("\nMerging:");
    int any = 0;
    for (int g = 0; g < ng; g++) {
        if (nmem[g] < 2) continue;
        printf("%s ", any++ ? "," : "");
        for (int k = 0; k < nmem[g]; k++) printf("%sI%d", k ? "+" : "", mem[g][k]);
        printf(" = I%s", lalr.name[g]);
    }
    printf("%s -> %d states\n", any ? "" : " no states with the same core", ng);
    printf("\nLALR(1) states (%d):\n", ng);
    for (int g = 0; g < ng; g++) { printf("I%s:", lalr.name[g]); printItems(mem[g], nmem[g]); }
    lalr.rows = ng;
    printf("\nBuilding LALR(1) table...\n");
    buildTable(&lalr, grp);
    printTable(&lalr, "LALR(1)");
    if (lalr.conflicts == 0) printf("\nDecision: LALR(1) (no conflict after merging)\n");
    else if (clr.conflicts == 0) printf("\nDecision: NOT LALR(1) - merging made %d conflict(s), use CLR(1)\n", lalr.conflicts);
    else printf("\nDecision: NOT LALR(1) - %d conflict(s)\n", lalr.conflicts);
    printf("\nComparison: CLR(1) = %d states, LALR(1) = %d states\n", nI, ng);

    Table *T;                                    /* 6: choose a conflict-free table */
    if (lalr.conflicts == 0) T = &lalr;
    else if (clr.conflicts == 0) T = &clr;
    else {
        printf("\nERROR: Grammar is not CLR(1) or LALR(1).\n");
        printf("Parsing cannot proceed with a conflict-free table.\n");
        return 0;
    }
    printf("\nParsing with the %s table.\n", T == &lalr ? "LALR(1)" : "CLR(1)");
    while (1) {
        printf("\nString (empty line to quit): ");
        if (!fgets(line, sizeof line, stdin)) break;
        if (!strchr(line, '\n') && !feof(stdin)) {   /* longer than the buffer */
            int ch;
            while ((ch = getchar()) != '\n' && ch != EOF) {}
            printf("Error: line too long (max 298 characters)\n");
            continue;
        }
        line[strcspn(line, "\r\n")] = '\0';
        if (strspn(line, " \t") == strlen(line)) break;
        printf("%s\n", line);
        parse(T, line);
    }
    return 0;
}
