/*
 * ============================================================
 *   Group 6 : CLR(1) / LALR(1) Parser Generator
 *   Compiler Design Lab  -  Advanced Bottom-Up Parsing [CLO2]
 * ============================================================
 *
 *  What this program does
 *   1. Reads a grammar (one production per line, '|' for
 *      alternatives, symbols separated by spaces, 'eps' = empty).
 *   2. Augments it with  S' -> S  and computes FIRST sets.
 *   3. Builds the canonical LR(1) item sets (closure + goto).
 *   4. Builds the CLR(1) ACTION/GOTO table and reports every
 *      shift/reduce or reduce/reduce conflict.
 *   5. Merges CLR(1) states with the same core -> LALR(1),
 *      builds its table, reports conflicts, compares #states.
 *   6. Parses input strings and prints the stack trace.
 *
 *  Input format
 *      S -> C C
 *      C -> c C | d
 *      <blank line>          (ends the grammar)
 *      String: c d d         (blank line quits)
 *
 *  Non-terminals start with a capital letter (E, T, E' ...).
 *  Everything else is a terminal. $ is added automatically.
 *
 *  Build :  cl /W4 clr_lalr.c          (Visual Studio / MSVC)
 *           gcc -std=c99 -Wall clr_lalr.c -o clr_lalr
 */

#define _CRT_SECURE_NO_WARNINGS
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_SYM    128      /* grammar symbols (terminals + non-terminals) */
#define MAX_PROD   128      /* productions                                 */
#define MAX_RHS    32       /* symbols on one right-hand side              */
#define MAX_NAME   32       /* length of one symbol name                   */
#define MAX_LINE   2048     /* length of one input line                    */
#define MAX_STEPS  100000   /* safety limit for the parser loop            */

/* ============================================================
 *  1. GRAMMAR
 * ============================================================ */
static char symName[MAX_SYM][MAX_NAME];
static int  symIsTerm[MAX_SYM];
static int  nSym = 0;

static int prodLhs[MAX_PROD];
static int prodLen[MAX_PROD];
static int prodRhs[MAX_PROD][MAX_RHS];
static int nProd = 1;               /* production 0 is reserved for S' -> S */

static int termList[MAX_SYM], nTerm = 0;  /* terminals in order, $ is last  */
static int termIdx[MAX_SYM];              /* symbol -> column in ACTION      */
static int ntList[MAX_SYM], nNT = 0;      /* non-terminals for GOTO columns  */
static int startSym = -1, augStart = -1, endSym = -1;

static void fatal(const char *msg, const char *arg)
{
    fprintf(stderr, "Error: %s%s\n", msg, arg ? arg : "");
    exit(1);
}

static int findSym(const char *name)
{
    for (int i = 0; i < nSym; i++)
        if (strcmp(symName[i], name) == 0) return i;
    return -1;
}

static int addSym(const char *name, int isTerm)
{
    int i = findSym(name);
    if (i >= 0) return i;
    if (nSym >= MAX_SYM) fatal("too many symbols", NULL);
    if (strlen(name) >= MAX_NAME) fatal("symbol name too long: ", name);
    strcpy(symName[nSym], name);
    symIsTerm[nSym] = isTerm;
    return nSym++;
}

/* A symbol is a non-terminal if it starts with a capital letter. */
static int isNonTermName(const char *s) { return isupper((unsigned char)s[0]) != 0; }

/* Split a line into whitespace separated tokens (modifies line). */
static int tokenize(char *line, char **tok, int maxTok)
{
    int n = 0;
    char *p = strtok(line, " \t\r\n");
    while (p && n < maxTok) { tok[n++] = p; p = strtok(NULL, " \t\r\n"); }
    return n;
}

static void addProduction(int lhs, int *rhs, int len)
{
    if (nProd >= MAX_PROD) fatal("too many productions", NULL);
    prodLhs[nProd] = lhs;
    prodLen[nProd] = len;
    for (int i = 0; i < len; i++) prodRhs[nProd][i] = rhs[i];
    nProd++;
}

/* Parse one grammar line:  A -> x y | z | eps  */
static void readProductionLine(char *line)
{
    char *tok[256];
    int n = tokenize(line, tok, 256);
    if (n == 0) return;
    if (n < 2 || strcmp(tok[1], "->") != 0)
        fatal("expected 'A -> ...' (separate every symbol with a space): ", tok[0]);
    if (!isNonTermName(tok[0]))
        fatal("left side must be a non-terminal (capital letter): ", tok[0]);

    int lhs = addSym(tok[0], 0);
    if (startSym < 0) startSym = lhs;      /* first line = start symbol */

    int rhs[MAX_RHS], len = 0;
    for (int i = 2; i <= n; i++) {
        if (i == n || strcmp(tok[i], "|") == 0) {   /* end of an alternative */
            addProduction(lhs, rhs, len);
            len = 0;
            continue;
        }
        if (strcmp(tok[i], "eps") == 0) continue;   /* empty string */
        if (strcmp(tok[i], "$") == 0) fatal("'$' is added by the program, do not use it", NULL);
        if (len >= MAX_RHS) fatal("right side too long", NULL);
        rhs[len++] = addSym(tok[i], !isNonTermName(tok[i]));
    }
}

/* Build S' -> S, terminal list (with $) and non-terminal list. */
static void finishGrammar(void)
{
    if (startSym < 0) fatal("the grammar is empty", NULL);

    char aug[MAX_NAME];
    strcpy(aug, symName[startSym]);
    do {                                    /* S' , or S'' if S' is used */
        if (strlen(aug) + 2 > MAX_NAME) fatal("start symbol name too long", NULL);
        strcat(aug, "'");
    } while (findSym(aug) >= 0);
    augStart = addSym(aug, 0);
    prodLhs[0] = augStart; prodLen[0] = 1; prodRhs[0][0] = startSym;

    endSym = addSym("$", 1);

    for (int s = 0; s < nSym; s++) {
        termIdx[s] = -1;
        if (symIsTerm[s]) { termIdx[s] = nTerm; termList[nTerm++] = s; }
        else if (s != augStart) ntList[nNT++] = s;
    }
    /* make sure $ is the last column */
    for (int i = 0; i < nTerm; i++)
        if (termList[i] == endSym && i != nTerm - 1) {
            for (int j = i; j < nTerm - 1; j++) { termList[j] = termList[j + 1]; termIdx[termList[j]] = j; }
            termList[nTerm - 1] = endSym; termIdx[endSym] = nTerm - 1;
            break;
        }

    /* every non-terminal must have at least one production */
    for (int i = 0; i < nNT; i++) {
        int found = 0;
        for (int p = 1; p < nProd; p++) if (prodLhs[p] == ntList[i]) found = 1;
        if (!found) fatal("non-terminal has no production: ", symName[ntList[i]]);
    }
}

static void printProduction(int p)
{
    printf("%s ->", symName[prodLhs[p]]);
    if (prodLen[p] == 0) printf(" eps");
    for (int i = 0; i < prodLen[p]; i++) printf(" %s", symName[prodRhs[p][i]]);
}

/* ============================================================
 *  2. FIRST SETS
 * ============================================================ */
static unsigned char first[MAX_SYM][MAX_SYM];  /* first[symbol][terminal column] */
static int nullable[MAX_SYM];

static void computeFirst(void)
{
    for (int s = 0; s < nSym; s++)
        if (symIsTerm[s]) first[s][termIdx[s]] = 1;

    int changed = 1;
    while (changed) {
        changed = 0;
        for (int p = 0; p < nProd; p++) {
            int A = prodLhs[p], allNull = 1;
            for (int i = 0; i < prodLen[p]; i++) {
                int X = prodRhs[p][i];
                for (int t = 0; t < nTerm; t++)
                    if (first[X][t] && !first[A][t]) { first[A][t] = 1; changed = 1; }
                if (!nullable[X]) { allNull = 0; break; }
            }
            if (allNull && !nullable[A]) { nullable[A] = 1; changed = 1; }
        }
    }
}

/* FIRST(seq[0..n-1] la)  ->  out[terminal column] */
static void firstOfSeq(const int *seq, int n, int la, unsigned char *out)
{
    memset(out, 0, (size_t)nTerm);
    for (int i = 0; i < n; i++) {
        for (int t = 0; t < nTerm; t++) if (first[seq[i]][t]) out[t] = 1;
        if (!nullable[seq[i]]) return;
    }
    out[la] = 1;
}

static void printFirstSets(void)
{
    printf("\nFIRST sets:\n");
    for (int i = 0; i < nNT; i++) {
        int A = ntList[i], c = 0;
        printf("  FIRST(%s) = { ", symName[A]);
        for (int t = 0; t < nTerm; t++)
            if (first[A][t]) printf("%s%s", c++ ? ", " : "", symName[termList[t]]);
        if (nullable[A]) printf("%seps", c ? ", " : "");
        printf(" }\n");
    }
}

/* ============================================================
 *  3. CANONICAL LR(1) ITEM SETS
 *     item  = [A -> alpha . beta , a]  =  (prod, dot, lookahead)
 *     core  = (prod, dot) without the lookahead
 * ============================================================ */
typedef struct { int prod, dot, la; } Item;

typedef struct {
    Item *it;               /* items in the order they were added      */
    int   n, cap;
    unsigned char *bits;    /* bitmap of items -> fast "already there?" */
} State;

static int itemBase[MAX_PROD];   /* core id = itemBase[prod] + dot */
static int nCore, nItemBits, bitsBytes;

static State *st = NULL;         /* all CLR(1) states */
static int nSt = 0, capSt = 0;
static int (*gt)[MAX_SYM] = NULL; /* gt[state][symbol] = next state or -1 */

typedef struct { int from, sym, to; } Trans;
static Trans *trans = NULL;
static int nTrans = 0, capTrans = 0;

static void setupItemIds(void)
{
    nCore = 0;
    for (int p = 0; p < nProd; p++) { itemBase[p] = nCore; nCore += prodLen[p] + 1; }
    nItemBits = nCore * nTerm;
    bitsBytes = (nItemBits + 7) / 8;
}

static int itemId(int p, int d, int la) { return (itemBase[p] + d) * nTerm + la; }
static int getBit(const unsigned char *b, int i) { return (b[i >> 3] >> (i & 7)) & 1; }
static void setBit(unsigned char *b, int i) { b[i >> 3] |= (unsigned char)(1 << (i & 7)); }

static State newState(void)
{
    State s;
    s.n = 0; s.cap = 16;
    s.it = (Item *)malloc(sizeof(Item) * (size_t)s.cap);
    s.bits = (unsigned char *)calloc((size_t)bitsBytes, 1);
    if (!s.it || !s.bits) fatal("out of memory", NULL);
    return s;
}

static void freeState(State *s) { free(s->it); free(s->bits); }

static void addItem(State *s, int p, int d, int la)
{
    int id = itemId(p, d, la);
    if (getBit(s->bits, id)) return;
    setBit(s->bits, id);
    if (s->n == s->cap) {
        s->cap *= 2;
        s->it = (Item *)realloc(s->it, sizeof(Item) * (size_t)s->cap);
        if (!s->it) fatal("out of memory", NULL);
    }
    s->it[s->n].prod = p; s->it[s->n].dot = d; s->it[s->n].la = la;
    s->n++;
}

/* CLOSURE: for [A -> alpha . B beta, a] add [B -> . gamma, b] for every b in FIRST(beta a) */
static void closure(State *s)
{
    unsigned char f[MAX_SYM];
    for (int i = 0; i < s->n; i++) {
        Item x = s->it[i];
        if (x.dot >= prodLen[x.prod]) continue;
        int B = prodRhs[x.prod][x.dot];
        if (symIsTerm[B]) continue;
        firstOfSeq(&prodRhs[x.prod][x.dot + 1], prodLen[x.prod] - x.dot - 1, x.la, f);
        for (int q = 0; q < nProd; q++) {
            if (prodLhs[q] != B) continue;
            for (int t = 0; t < nTerm; t++)
                if (f[t]) addItem(s, q, 0, t);
        }
    }
}

static int findState(const State *s)
{
    for (int i = 0; i < nSt; i++)
        if (memcmp(st[i].bits, s->bits, (size_t)bitsBytes) == 0) return i;
    return -1;
}

static int pushState(State s)
{
    if (nSt == capSt) {
        capSt = capSt ? capSt * 2 : 32;
        st = (State *)realloc(st, sizeof(State) * (size_t)capSt);
        gt = (int (*)[MAX_SYM])realloc(gt, sizeof(*gt) * (size_t)capSt);
        if (!st || !gt) fatal("out of memory", NULL);
    }
    st[nSt] = s;
    for (int x = 0; x < MAX_SYM; x++) gt[nSt][x] = -1;
    return nSt++;
}

static void addTrans(int from, int sym, int to)
{
    if (nTrans == capTrans) {
        capTrans = capTrans ? capTrans * 2 : 64;
        trans = (Trans *)realloc(trans, sizeof(Trans) * (size_t)capTrans);
        if (!trans) fatal("out of memory", NULL);
    }
    trans[nTrans].from = from; trans[nTrans].sym = sym; trans[nTrans].to = to;
    nTrans++;
}

/* Build the canonical collection of LR(1) item sets (BFS order). */
static void buildCLR(void)
{
    State s0 = newState();
    addItem(&s0, 0, 0, termIdx[endSym]);          /* [S' -> .S , $] */
    closure(&s0);
    pushState(s0);

    for (int s = 0; s < nSt; s++) {
        /* symbols after the dot, in order of first appearance */
        int order[MAX_SYM], no = 0;
        unsigned char seen[MAX_SYM] = {0};
        for (int i = 0; i < st[s].n; i++) {
            Item x = st[s].it[i];
            if (x.dot < prodLen[x.prod]) {
                int X = prodRhs[x.prod][x.dot];
                if (!seen[X]) { seen[X] = 1; order[no++] = X; }
            }
        }
        /* GOTO(I, X) */
        for (int k = 0; k < no; k++) {
            int X = order[k];
            State ns = newState();
            for (int i = 0; i < st[s].n; i++) {
                Item x = st[s].it[i];
                if (x.dot < prodLen[x.prod] && prodRhs[x.prod][x.dot] == X)
                    addItem(&ns, x.prod, x.dot + 1, x.la);
            }
            closure(&ns);
            int to = findState(&ns);
            if (to < 0) to = pushState(ns);
            else freeState(&ns);
            gt[s][X] = to;
            addTrans(s, X, to);
        }
    }
}

/* Print items grouped by core:  [C->.cC,c/d]
 * order : item order of 'base';  lookaheads : read from 'laBits' */
static void printItemSet(const State *base, const unsigned char *laBits)
{
    unsigned char *done = (unsigned char *)calloc((size_t)nCore, 1);
    for (int i = 0; i < base->n; i++) {
        Item x = base->it[i];
        int core = itemBase[x.prod] + x.dot;
        if (done[core]) continue;
        done[core] = 1;
        printf(" [%s->", symName[prodLhs[x.prod]]);
        for (int k = 0; k <= prodLen[x.prod]; k++) {
            if (k == x.dot) printf(".");
            if (k < prodLen[x.prod]) printf("%s", symName[prodRhs[x.prod][k]]);
        }
        printf(",");
        int c = 0;
        for (int t = 0; t < nTerm; t++)
            if (getBit(laBits, core * nTerm + t)) printf("%s%s", c++ ? "/" : "", symName[termList[t]]);
        printf("]");
    }
    free(done);
}

static void printCLRStates(void)
{
    printf("\nCLR(1) states (%d): (lookahead after the comma)\n", nSt);
    for (int s = 0; s < nSt; s++) {
        printf("I%d:", s);
        printItemSet(&st[s], st[s].bits);
        printf("\n");
    }
    printf("\nTransitions:");
    for (int i = 0; i < nTrans; i++) {
        if (i % 7 == 0) printf("\n ");
        printf(" I%d-%s->I%d", trans[i].from, symName[trans[i].sym], trans[i].to);
    }
    printf("\n");
}

/* ============================================================
 *  4. ACTION / GOTO TABLE (used for both CLR(1) and LALR(1))
 * ============================================================ */
typedef struct { char type; int val; } Act;   /* type: 0 none, 's' shift, 'r' reduce, 'a' accept */

typedef struct {
    const char *title;
    int    rows;
    char **name;        /* row name, e.g. "36" */
    Act   *act;         /* rows * nTerm */
    int   *go;          /* rows * nSym  (-1 = empty) */
    int    conflicts;
} Table;

static void actToStr(const Table *T, Act a, char *buf, size_t sz)
{
    if (a.type == 's')      snprintf(buf, sz, "s%s", T->name[a.val]);
    else if (a.type == 'r') snprintf(buf, sz, "r%d", a.val);
    else if (a.type == 'a') snprintf(buf, sz, "acc");
    else buf[0] = 0;
}

/* Put an action in a cell; detect and report conflicts.
 * Resolution (only so parsing can still run): shift beats reduce,
 * smaller production number wins a reduce/reduce conflict. */
static void setAction(Table *T, int row, int t, Act a)
{
    Act *cell = &T->act[row * nTerm + t];
    if (cell->type == 0) { *cell = a; return; }
    if (cell->type == a.type && cell->val == a.val) return;

    char s1[96], s2[96];
    actToStr(T, *cell, s1, sizeof s1);
    actToStr(T, a, s2, sizeof s2);
    const char *kind = (cell->type == 's' || a.type == 's') ? "shift/reduce"
                     : (cell->type == 'r' && a.type == 'r') ? "reduce/reduce" : "accept/reduce";
    T->conflicts++;
    printf("  ** %s conflict in state %s on '%s': %s vs %s\n",
           kind, T->name[row], symName[termList[t]], s1, s2);

    if (a.type == 's') *cell = a;
    else if (cell->type == 'r' && a.type == 'r' && a.val < cell->val) *cell = a;
}

/* map[s] = row of CLR state s (identity for CLR, group for LALR) */
static void buildTable(Table *T, const int *map)
{
    T->act = (Act *)calloc((size_t)T->rows * (size_t)nTerm, sizeof(Act));
    T->go  = (int *)malloc(sizeof(int) * (size_t)T->rows * (size_t)nSym);
    if (!T->act || !T->go) fatal("out of memory", NULL);
    for (int i = 0; i < T->rows * nSym; i++) T->go[i] = -1;
    T->conflicts = 0;

    printf("\nBuilding %s table...\n", T->title);
    for (int s = 0; s < nSt; s++) {
        int r = map[s];
        for (int i = 0; i < st[s].n; i++) {
            Item x = st[s].it[i];
            Act a;
            if (x.dot < prodLen[x.prod]) {                 /* [A -> a . t b , x] : shift */
                int X = prodRhs[x.prod][x.dot];
                if (!symIsTerm[X]) continue;
                a.type = 's'; a.val = map[gt[s][X]];
                setAction(T, r, termIdx[X], a);
            } else if (x.prod == 0) {                      /* [S' -> S . , $]   : accept */
                a.type = 'a'; a.val = 0;
                setAction(T, r, x.la, a);
            } else {                                       /* [A -> a . , x]     : reduce */
                a.type = 'r'; a.val = x.prod;
                setAction(T, r, x.la, a);
            }
        }
        for (int k = 0; k < nNT; k++) {                    /* GOTO part */
            int A = ntList[k];
            if (gt[s][A] >= 0) T->go[r * nSym + A] = map[gt[s][A]];
        }
    }
    if (T->conflicts == 0) printf("  no conflicts\n");
}

static void printTable(const Table *T)
{
    char buf[96];
    int cw = 4, sw = 5;
    for (int r = 0; r < T->rows; r++) {
        int l = (int)strlen(T->name[r]);
        if (l > sw) sw = l;
        if (l + 2 > cw) cw = l + 2;
    }
    for (int i = 0; i < nTerm; i++) if ((int)strlen(symName[termList[i]]) + 1 > cw) cw = (int)strlen(symName[termList[i]]) + 1;
    for (int i = 0; i < nNT; i++)   if ((int)strlen(symName[ntList[i]]) + 1 > cw)   cw = (int)strlen(symName[ntList[i]]) + 1;

    printf("\n%s table:\n", T->title);
    printf("%-*s |", sw, "State");
    for (int i = 0; i < nTerm; i++) printf(" %-*s", cw, symName[termList[i]]);
    printf(" |");
    for (int i = 0; i < nNT; i++) printf(" %-*s", cw, symName[ntList[i]]);
    printf("\n");
    for (int i = 0; i < sw + 3 + (nTerm + nNT) * (cw + 1); i++) putchar('-');
    printf("\n");

    for (int r = 0; r < T->rows; r++) {
        printf("%-*s |", sw, T->name[r]);
        for (int i = 0; i < nTerm; i++) {
            actToStr(T, T->act[r * nTerm + i], buf, sizeof buf);
            printf(" %-*s", cw, buf);
        }
        printf(" |");
        for (int i = 0; i < nNT; i++) {
            int g = T->go[r * nSym + ntList[i]];
            printf(" %-*s", cw, g >= 0 ? T->name[g] : "");
        }
        printf("\n");
    }
}

/* ============================================================
 *  5. LALR(1): merge CLR(1) states that have the same core
 * ============================================================ */
static int *lalrOf;       /* CLR state -> LALR state */
static int  nLalr;
static int **members;     /* members[g] = CLR states in group g */
static int  *nMembers;

static void buildLALRGroups(void)
{
    unsigned char **core = (unsigned char **)malloc(sizeof(unsigned char *) * (size_t)nSt);
    int coreBytes = (nCore + 7) / 8;
    for (int s = 0; s < nSt; s++) {
        core[s] = (unsigned char *)calloc((size_t)coreBytes, 1);
        for (int i = 0; i < st[s].n; i++) setBit(core[s], itemBase[st[s].it[i].prod] + st[s].it[i].dot);
    }
    lalrOf   = (int *)malloc(sizeof(int) * (size_t)nSt);
    members  = (int **)malloc(sizeof(int *) * (size_t)nSt);
    nMembers = (int *)calloc((size_t)nSt, sizeof(int));
    int *rep = (int *)malloc(sizeof(int) * (size_t)nSt);
    nLalr = 0;
    for (int s = 0; s < nSt; s++) {
        int g;
        for (g = 0; g < nLalr; g++)
            if (memcmp(core[rep[g]], core[s], (size_t)coreBytes) == 0) break;
        if (g == nLalr) { rep[nLalr] = s; members[nLalr] = (int *)malloc(sizeof(int) * (size_t)nSt); nLalr++; }
        lalrOf[s] = g;
        members[g][nMembers[g]++] = s;
    }
    for (int s = 0; s < nSt; s++) free(core[s]);
    free(core); free(rep);
}

/* Name of a LALR state: member numbers joined, e.g. 3+6 -> "36".
 * With more than 10 CLR states numbers can have 2 digits, so we use "3_16". */
static char *groupName(int g)
{
    char buf[1024] = "";
    for (int i = 0; i < nMembers[g]; i++) {
        char num[16];
        snprintf(num, sizeof num, "%s%d", (i && nSt > 10) ? "_" : "", members[g][i]);
        if (strlen(buf) + strlen(num) < sizeof buf) strcat(buf, num);
    }
    char *r = (char *)malloc(strlen(buf) + 1);
    strcpy(r, buf);
    return r;
}

static void printMerging(char **lname)
{
    printf("\nMerging (states with the same core):");
    int any = 0;
    for (int g = 0; g < nLalr; g++) {
        if (nMembers[g] < 2) continue;
        printf("%s ", any++ ? "," : "");
        for (int i = 0; i < nMembers[g]; i++) printf("%sI%d", i ? "+" : "", members[g][i]);
        printf(" = I%s", lname[g]);
    }
    if (!any) printf(" none (no two states share a core)");
    printf(" -> %d states\n", nLalr);

    printf("\nLALR(1) states (%d):\n", nLalr);
    unsigned char *u = (unsigned char *)malloc((size_t)bitsBytes);
    for (int g = 0; g < nLalr; g++) {
        memset(u, 0, (size_t)bitsBytes);
        for (int i = 0; i < nMembers[g]; i++)
            for (int b = 0; b < bitsBytes; b++) u[b] |= st[members[g][i]].bits[b];
        printf("I%s:", lname[g]);
        printItemSet(&st[members[g][0]], u);
        printf("\n");
    }
    free(u);
}

/* ============================================================
 *  6. PARSER (stack trace)
 * ============================================================ */
static char *dupStr(const char *s)
{
    char *r = (char *)malloc(strlen(s) + 1);
    if (!r) fatal("out of memory", NULL);
    strcpy(r, s);
    return r;
}

/* append to a growing string */
static void sappend(char **buf, size_t *len, size_t *cap, const char *s)
{
    size_t l = strlen(s);
    if (*len + l + 1 > *cap) {
        while (*len + l + 1 > *cap) *cap = *cap ? *cap * 2 : 128;
        *buf = (char *)realloc(*buf, *cap);
        if (!*buf) fatal("out of memory", NULL);
    }
    memcpy(*buf + *len, s, l + 1);
    *len += l;
}

static void parseString(const Table *T, char *line)
{
    char *tok[1024];
    int n = tokenize(line, tok, 1023);
    int *in = (int *)malloc(sizeof(int) * (size_t)(n + 1));
    for (int i = 0; i < n; i++) {
        int s = findSym(tok[i]);
        if (strcmp(tok[i], "eps") == 0) { n--; for (int j = i; j < n; j++) tok[j] = tok[j + 1]; i--; continue; }
        if (s < 0 || !symIsTerm[s] || s == endSym) {
            printf("Error: '%s' is not a terminal of this grammar.\n", tok[i]);
            free(in);
            return;
        }
        in[i] = s;
    }
    in[n] = endSym;

    int cap = 64, top = 0;
    int *stState = (int *)malloc(sizeof(int) * (size_t)cap);
    int *stSym   = (int *)malloc(sizeof(int) * (size_t)cap);
    stState[0] = 0; stSym[0] = -1;

    int nSteps = 0, capSteps = 64, ip = 0, accepted = 0;
    char **colStack = (char **)malloc(sizeof(char *) * (size_t)capSteps);
    char **colInput = (char **)malloc(sizeof(char *) * (size_t)capSteps);
    char **colAct   = (char **)malloc(sizeof(char *) * (size_t)capSteps);

    for (int step = 0; step < MAX_STEPS; step++) {
        /* stack and remaining input as text */
        char *sb = NULL; size_t sl = 0, sc = 0;
        for (int i = 0; i <= top; i++) {
            if (i) { sappend(&sb, &sl, &sc, " "); sappend(&sb, &sl, &sc, symName[stSym[i]]); sappend(&sb, &sl, &sc, " "); }
            sappend(&sb, &sl, &sc, T->name[stState[i]]);
        }
        char *ib = NULL; size_t il = 0, ic = 0;
        for (int i = ip; i <= n; i++) { if (i > ip) sappend(&ib, &il, &ic, " "); sappend(&ib, &il, &ic, symName[in[i]]); }

        char ab[512];
        int done = 0;
        int s = stState[top], a = in[ip];
        Act act = T->act[s * nTerm + termIdx[a]];

        if (act.type == 's') {
            snprintf(ab, sizeof ab, "s%s", T->name[act.val]);
            if (top + 1 >= cap) {
                cap *= 2;
                stState = (int *)realloc(stState, sizeof(int) * (size_t)cap);
                stSym   = (int *)realloc(stSym, sizeof(int) * (size_t)cap);
            }
            top++; stState[top] = act.val; stSym[top] = a; ip++;
        } else if (act.type == 'r') {
            int p = act.val, len = 0;
            len = snprintf(ab, sizeof ab, "r%d: %s ->", p, symName[prodLhs[p]]);
            if (prodLen[p] == 0) len += snprintf(ab + len, sizeof ab - (size_t)len, " eps");
            for (int k = 0; k < prodLen[p] && len < (int)sizeof ab - 40; k++)
                len += snprintf(ab + len, sizeof ab - (size_t)len, " %s", symName[prodRhs[p][k]]);
            top -= prodLen[p];
            int g = T->go[stState[top] * nSym + prodLhs[p]];
            if (g < 0) { snprintf(ab + len, sizeof ab - (size_t)len, "  -> ERROR: empty GOTO"); done = 1; }
            else { top++; stState[top] = g; stSym[top] = prodLhs[p]; }
        } else if (act.type == 'a') {
            snprintf(ab, sizeof ab, "ACCEPTED");
            accepted = 1; done = 1;
        } else {
            snprintf(ab, sizeof ab, "ERROR: no action for state %s on '%s'", T->name[s], symName[a]);
            done = 1;
        }

        if (nSteps == capSteps) {
            capSteps *= 2;
            colStack = (char **)realloc(colStack, sizeof(char *) * (size_t)capSteps);
            colInput = (char **)realloc(colInput, sizeof(char *) * (size_t)capSteps);
            colAct   = (char **)realloc(colAct, sizeof(char *) * (size_t)capSteps);
        }
        colStack[nSteps] = sb; colInput[nSteps] = ib; colAct[nSteps] = dupStr(ab);
        nSteps++;
        if (done) break;
    }

    int w1 = 5, w2 = 5;
    for (int i = 0; i < nSteps; i++) {
        if ((int)strlen(colStack[i]) > w1) w1 = (int)strlen(colStack[i]);
        if ((int)strlen(colInput[i]) > w2) w2 = (int)strlen(colInput[i]);
    }
    printf("\n%-*s   %-*s   %s\n", w1, "Stack", w2, "Input", "Action");
    for (int i = 0; i < w1 + w2 + 20; i++) putchar('-');
    printf("\n");
    for (int i = 0; i < nSteps; i++) {
        printf("%-*s   %*s   %s\n", w1, colStack[i], w2, colInput[i], colAct[i]);
        free(colStack[i]); free(colInput[i]); free(colAct[i]);
    }
    printf("\nResult: the string is %s\n", accepted ? "ACCEPTED" : "REJECTED");

    free(colStack); free(colInput); free(colAct);
    free(stState); free(stSym); free(in);
}

/* ============================================================
 *  MAIN
 * ============================================================ */
static int readLine(char *buf, int size)
{
    if (!fgets(buf, size, stdin)) return 0;
    if ((unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF)
        memmove(buf, buf + 3, strlen(buf + 3) + 1);       /* skip UTF-8 BOM */
    buf[strcspn(buf, "\r\n")] = 0;
    return 1;
}

static int isBlank(const char *s)
{
    while (*s) { if (!isspace((unsigned char)*s)) return 0; s++; }
    return 1;
}

int main(void)
{
    char line[MAX_LINE];

    printf("==============================================\n");
    printf("   CLR(1) / LALR(1) Parser Generator  (Group 6)\n");
    printf("==============================================\n");
    printf("Enter the grammar, one production per line.\n");
    printf("Use | for alternatives, eps for empty, spaces between symbols.\n");
    printf("Finish with an empty line.\n\n");

    while (readLine(line, sizeof line)) {
        if (isBlank(line)) { if (startSym >= 0) break; else continue; }
        readProductionLine(line);
    }
    finishGrammar();

    /* ---- augmented grammar ---- */
    printf("\nProductions (augmented):\n");
    for (int p = 0; p < nProd; p++) { printf("  %d) ", p); printProduction(p); printf("\n"); }
    printf("Terminals    :");
    for (int i = 0; i < nTerm; i++) printf(" %s", symName[termList[i]]);
    printf("\nNon-terminals:");
    for (int i = 0; i < nNT; i++) printf(" %s", symName[ntList[i]]);
    printf("\n");

    computeFirst();
    printFirstSets();

    /* ---- CLR(1) ---- */
    setupItemIds();
    buildCLR();
    printCLRStates();

    int *identity = (int *)malloc(sizeof(int) * (size_t)nSt);
    char **clrName = (char **)malloc(sizeof(char *) * (size_t)nSt);
    for (int s = 0; s < nSt; s++) {
        char b[16]; snprintf(b, sizeof b, "%d", s);
        identity[s] = s; clrName[s] = dupStr(b);
    }
    Table clr = { "CLR(1)", nSt, clrName, NULL, NULL, 0 };
    buildTable(&clr, identity);
    printTable(&clr);
    if (clr.conflicts == 0) printf("\nDecision: CLR(1) (no conflict)\n");
    else printf("\nDecision: NOT CLR(1) - %d conflict(s), the grammar is not LR(1)\n", clr.conflicts);

    /* ---- LALR(1) ---- */
    buildLALRGroups();
    char **lname = (char **)malloc(sizeof(char *) * (size_t)nLalr);
    for (int g = 0; g < nLalr; g++) lname[g] = groupName(g);
    printMerging(lname);

    Table lalr = { "LALR(1)", nLalr, lname, NULL, NULL, 0 };
    buildTable(&lalr, lalrOf);
    printTable(&lalr);
    if (lalr.conflicts == 0)
        printf("\nDecision: LALR(1) (no conflict after merging)\n");
    else if (clr.conflicts == 0)
        printf("\nDecision: NOT LALR(1) - merging created %d conflict(s); the grammar is CLR(1) only\n", lalr.conflicts);
    else
        printf("\nDecision: NOT LALR(1) - %d conflict(s) (the grammar is not even CLR(1))\n", lalr.conflicts);

    printf("\nComparison: CLR(1) = %d states, LALR(1) = %d states", nSt, nLalr);
    if (nSt > nLalr) printf("  (merging saved %d state(s))\n", nSt - nLalr);
    else printf("  (same number of states)\n");

    /* ---- choose the table for parsing ---- */
    const Table *use = &lalr;
    if (lalr.conflicts == 0) printf("\nParsing with the LALR(1) table.\n");
    else if (clr.conflicts == 0) { use = &clr; printf("\nLALR(1) has conflicts, parsing with the CLR(1) table.\n"); }
    else printf("\nWarning: conflicts exist, parsing uses shift over reduce / lower production first.\n");

    for (;;) {
        printf("\nString: ");
        fflush(stdout);
        if (!readLine(line, sizeof line) || isBlank(line)) break;
        printf("(parsing: %s)\n", line);
        parseString(use, line);
    }
    printf("\nBye.\n");
    return 0;
}
