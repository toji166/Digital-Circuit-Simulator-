/* circuit_simulator.c
   Digital Logic Circuit Simulator using DAG + Kahn's Topological Sort
   Supports: INPUT, AND, OR, NOT, XOR, NAND, NOR
   Author: ChatGPT
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define ID_LEN 32
#define HASH_SIZE 211   /* prime for simple hash table */

/* Gate types */
typedef enum {
    G_INPUT,
    G_AND,
    G_OR,
    G_NOT,
    G_XOR,
    G_NAND,
    G_NOR,
    G_UNKNOWN
} GateType;

/* Forward */
struct Gate;

/* Linked list node to store neighbors or inputs */
typedef struct GateLink {
    struct Gate *gate;
    struct GateLink *next;
} GateLink;

/* Gate (vertex) */
typedef struct Gate {
    char id[ID_LEN];
    GateType type;
    GateLink *inputs;   /* pointers to source gates (incoming) */
    GateLink *outputs;  /* outgoing neighbors (dest gates) */
    int indegree;       /* number of incoming edges (for Kahn) */
    int output_state;   /* 0/1; -1 = unknown */
    struct Gate *next_all; /* for storing in a global list */
} Gate;

/* Simple hash table entry for state table (chaining) */
typedef struct StateEntry {
    char id[ID_LEN];
    int value;
    struct StateEntry *next;
} StateEntry;

/* Globals: list of all gates */
Gate *all_gates = NULL;

/* Hash table for quick lookup of gate pointer by ID (also used for state table) */
Gate *gate_table[HASH_SIZE] = {0};

/* State table hash */
StateEntry *state_table[HASH_SIZE] = {0};

/* Utility: string to uppercase in-place */
void strtoupper(char *s) {
    while (*s) { *s = toupper((unsigned char)*s); s++; }
}

/* Hash function for strings */
unsigned int str_hash(const char *s) {
    unsigned long h = 2166136261u;
    while (*s) {
        h ^= (unsigned char)*s++;
        h *= 16777619;
    }
    return (unsigned int)(h % HASH_SIZE);
}

/* Gate type from string */
GateType gate_type_from_str(const char *s) {
    char tmp[ID_LEN];
    strncpy(tmp, s, ID_LEN-1); tmp[ID_LEN-1] = '\0';
    strtoupper(tmp);
    if (strcmp(tmp, "INPUT") == 0) return G_INPUT;
    if (strcmp(tmp, "AND") == 0) return G_AND;
    if (strcmp(tmp, "OR") == 0) return G_OR;
    if (strcmp(tmp, "NOT") == 0) return G_NOT;
    if (strcmp(tmp, "XOR") == 0) return G_XOR;
    if (strcmp(tmp, "NAND") == 0) return G_NAND;
    if (strcmp(tmp, "NOR") == 0) return G_NOR;
    return G_UNKNOWN;
}

/* Create or fetch Gate by id (does not set type) */
Gate *get_or_create_gate(const char *id) {
    unsigned int h = str_hash(id);
    Gate *g = gate_table[h];
    while (g) {
        if (strcmp(g->id, id) == 0) return g;
        g = g->next_all; /* careful: we chain through "global list" pointers via bucket -- see storage below */
    }
    /* create new gate */
    Gate *ng = (Gate*)malloc(sizeof(Gate));
    if (!ng) { perror("malloc"); exit(1); }
    strncpy(ng->id, id, ID_LEN-1); ng->id[ID_LEN-1] = '\0';
    ng->type = G_UNKNOWN;
    ng->inputs = NULL;
    ng->outputs = NULL;
    ng->indegree = 0;
    ng->output_state = -1;
    /* insert into bucket: use ng->next_all as bucket chain pointer */
    ng->next_all = gate_table[h];
    gate_table[h] = ng;
    /* also add to global linked list of gates */
    ng->next_all = gate_table[h]; /* already set above */
    /* maintain separate global list via all_gates */
    ng->next_all = all_gates;
    all_gates = ng;
    return ng;
}

/* Note: above get_or_create_gate has a bug: using next_all for both bucket chain and global list.
   We'll refactor to keep both: bucket->bucket_next and gate->next_all. Redefine properly.
   To keep code simple, we'll rewrite the storage*/

/* Better approach: small rewrite to store gates in a global single linked list and use a simple find by scanning list.
   For moderate-sized circuits scanning is acceptable. We'll implement find_gate() that scans all_gates.
*/

Gate *find_gate_by_id(const char *id) {
    Gate *g = all_gates;
    while (g) {
        if (strcmp(g->id, id) == 0) return g;
        g = g->next_all;
    }
    return NULL;
}

/* Create gate and add to all_gates (if not exists) */
Gate *create_gate(const char *id, GateType type) {
    Gate *g = find_gate_by_id(id);
    if (g) {
        /* if type is known and this is an INPUT override or set if unknown */
        if (g->type == G_UNKNOWN || type == G_INPUT) g->type = type;
        return g;
    }
    g = (Gate*)malloc(sizeof(Gate));
    if (!g) { perror("malloc"); exit(1); }
    strncpy(g->id, id, ID_LEN-1); g->id[ID_LEN-1] = '\0';
    g->type = type;
    g->inputs = NULL;
    g->outputs = NULL;
    g->indegree = 0;
    g->output_state = -1;
    g->next_all = all_gates;
    all_gates = g;
    return g;
}

/* Add link: dest.inputs gets source; source.outputs gets dest */
void add_edge(Gate *src, Gate *dest) {
    if (!src || !dest) return;
    /* add to src.outputs */
    GateLink *l1 = (GateLink*)malloc(sizeof(GateLink));
    l1->gate = dest;
    l1->next = src->outputs;
    src->outputs = l1;
    /* add to dest.inputs (incoming) */
    GateLink *l2 = (GateLink*)malloc(sizeof(GateLink));
    l2->gate = src;
    l2->next = dest->inputs;
    dest->inputs = l2;
}

/* State table operations (hash-based chaining) */
void state_insert_or_update(const char *id, int value) {
    unsigned int h = str_hash(id);
    StateEntry *e = state_table[h];
    while (e) {
        if (strcmp(e->id, id) == 0) { e->value = value; return; }
        e = e->next;
    }
    StateEntry *ne = (StateEntry*)malloc(sizeof(StateEntry));
    strncpy(ne->id, id, ID_LEN-1); ne->id[ID_LEN-1] = '\0';
    ne->value = value;
    ne->next = state_table[h];
    state_table[h] = ne;
}
int state_get(const char *id, int *found) {
    unsigned int h = str_hash(id);
    StateEntry *e = state_table[h];
    while (e) {
        if (strcmp(e->id, id) == 0) { if (found) *found = 1; return e->value; }
        e = e->next;
    }
    if (found) *found = 0;
    return -1;
}

/* Evaluate logic gate using inputs from gate->inputs */
int evaluate_logic(Gate *g) {
    /* For INPUT, the output_state should be preset */
    if (!g) return 0;
    if (g->type == G_INPUT) {
        return g->output_state; /* already set */
    }
    /* gather input values */
    GateLink *in = g->inputs;
    int vals[64]; int count = 0;
    while (in && count < 64) {
        if (in->gate->output_state == -1) {
            /* missing input - treat as 0 (or could be error) */
            vals[count++] = 0;
        } else {
            vals[count++] = in->gate->output_state;
        }
        in = in->next;
    }
    if (count == 0) {
        /* no inputs - return 0 by default */
        return 0;
    }
    int res = 0;
    switch (g->type) {
        case G_AND:
            res = 1;
            for (int i = 0; i < count; ++i) res = res & (vals[i] ? 1 : 0);
            break;
        case G_OR:
            res = 0;
            for (int i = 0; i < count; ++i) res = res | (vals[i] ? 1 : 0);
            break;
        case G_NOT:
            /* NOT typically has 1 input; if more, use first */
            res = vals[0] ? 0 : 1;
            break;
        case G_XOR:
            res = 0;
            for (int i = 0; i < count; ++i) res ^= (vals[i] ? 1 : 0);
            break;
        case G_NAND:
            {
                int a = 1;
                for (int i = 0; i < count; ++i) a &= (vals[i] ? 1 : 0);
                res = a ? 0 : 1;
            }
            break;
        case G_NOR:
            {
                int a = 0;
                for (int i = 0; i < count; ++i) a |= (vals[i] ? 1 : 0);
                res = a ? 0 : 1;
            }
            break;
        default:
            res = 0;
    }
    return res;
}

/* Simple queue for Gate* pointers */
typedef struct QNode { Gate *g; struct QNode *next; } QNode;
typedef struct Queue { QNode *front, *rear; } Queue;

void q_init(Queue *q) { q->front = q->rear = NULL; }
int q_empty(Queue *q) { return q->front == NULL; }
void q_enqueue(Queue *q, Gate *g) {
    QNode *n = (QNode*)malloc(sizeof(QNode)); n->g = g; n->next = NULL;
    if (q->rear) q->rear->next = n; else q->front = n;
    q->rear = n;
}
Gate *q_dequeue(Queue *q) {
    if (!q->front) return NULL;
    QNode *n = q->front; Gate *g = n->g;
    q->front = n->next;
    if (!q->front) q->rear = NULL;
    free(n);
    return g;
}

/* Trim leading/trailing whitespace */
char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    if (*s == 0) return s;
    char *end = s + strlen(s) - 1;
    while (end > s && isspace((unsigned char)*end)) end--;
    end[1] = '\0';
    return s;
}

/* Parse input file lines:
   - "INPUT id value"   e.g. INPUT A 1
   - "GATE id TYPE"     e.g. GATE G1 AND
   - "EDGE src dest"    e.g. EDGE A G1
   - "OUTPUT id"        e.g. OUTPUT Z
   Blank lines and lines starting with # are ignored.
*/
void parse_input(FILE *fp, char outputs[][ID_LEN], int *num_outputs) {
    char line[256];
    *num_outputs = 0;
    while (fgets(line, sizeof(line), fp)) {
        char *s = trim(line);
        if (*s == '\0' || *s == '#') continue;
        char tok1[32], tok2[64], tok3[64];
        int n = sscanf(s, "%31s %63s %63s", tok1, tok2, tok3);
        if (n < 2) continue;
        strtoupper(tok1);
        if (strcmp(tok1, "INPUT") == 0) {
            if (n < 3) { fprintf(stderr, "Bad INPUT line: %s\n", s); continue; }
            Gate *g = create_gate(tok2, G_INPUT);
            int val = atoi(tok3) ? 1 : 0;
            g->output_state = val;
            state_insert_or_update(g->id, val);
        } else if (strcmp(tok1, "GATE") == 0) {
            if (n < 3) { fprintf(stderr, "Bad GATE line: %s\n", s); continue; }
            GateType t = gate_type_from_str(tok3);
            create_gate(tok2, t);
        } else if (strcmp(tok1, "EDGE") == 0) {
            if (n < 3) { fprintf(stderr, "Bad EDGE line: %s\n", s); continue; }
            Gate *src = find_gate_by_id(tok2);
            if (!src) src = create_gate(tok2, G_UNKNOWN);
            Gate *dst = find_gate_by_id(tok3);
            if (!dst) dst = create_gate(tok3, G_UNKNOWN);
            add_edge(src, dst);
        } else if (strcmp(tok1, "OUTPUT") == 0) {
            strncpy(outputs[*num_outputs], tok2, ID_LEN-1);
            outputs[*num_outputs][ID_LEN-1] = '\0';
            (*num_outputs)++;
        } else {
            /* allow lines like "A -> G1" or "A G1" (two tokens) */
            char *p = strstr(s, "->");
            if (p) {
                char left[64], right[64];
                if (sscanf(s, "%63s -> %63s", left, right) == 2) {
                    Gate *src = find_gate_by_id(left);
                    if (!src) src = create_gate(left, G_UNKNOWN);
                    Gate *dst = find_gate_by_id(right);
                    if (!dst) dst = create_gate(right, G_UNKNOWN);
                    add_edge(src, dst);
                }
            } else {
                /* maybe it's "A B" meaning edge from A to B */
                char a[64], b[64];
                if (sscanf(s, "%63s %63s", a, b) == 2) {
                    Gate *src = find_gate_by_id(a);
                    if (!src) src = create_gate(a, G_UNKNOWN);
                    Gate *dst = find_gate_by_id(b);
                    if (!dst) dst = create_gate(b, G_UNKNOWN);
                    add_edge(src, dst);
                }
            }
        }
    }
}

/* Initialize indegrees by counting incoming links */
void initialize_indegrees() {
    Gate *g = all_gates;
    while (g) {
        int cnt = 0;
        GateLink *in = g->inputs;
        while (in) { cnt++; in = in->next; }
        g->indegree = cnt;
        g = g->next_all;
    }
}



/* Kahn's Topological Sort + simulate */
void topological_simulate() {
    initialize_indegrees();
    Queue q; q_init(&q);
    /* enqueue all gates with indegree 0 (primary inputs or independent nodes) */
    Gate *g = all_gates;
    while (g) {
        if (g->indegree == 0) q_enqueue(&q, g);
        g = g->next_all;
    }

    int processed = 0;
    while (!q_empty(&q)) {
        Gate *cur = q_dequeue(&q);
        /* Evaluate logic */
        if (cur->type != G_INPUT) {
            cur->output_state = evaluate_logic(cur);
            state_insert_or_update(cur->id, cur->output_state);
        } else {
            /* ensure state_table matches input gate */
            state_insert_or_update(cur->id, cur->output_state);
        }
        processed++;

        /* reduce indegree of neighbors */
        GateLink *out = cur->outputs;
        while (out) {
            Gate *nbr = out->gate;
            nbr->indegree--;
            if (nbr->indegree == 0) q_enqueue(&q, nbr);
            out = out->next;
        }
    }
    /* Optionally check for cycle if processed < total gates */
    int total = 0;
    g = all_gates;
    while (g) { total++; g = g->next_all; }
    if (processed < total) {
        fprintf(stderr, "Warning: Graph may contain cycles or unreachable nodes. Processed %d of %d gates.\n", processed, total);
    }
}




/* Print all gate states (state table) */
void print_states() {
    printf("Gate states (State Table):\n");
    Gate *g = all_gates;
    while (g) {
        printf("  %s : %d", g->id, (g->output_state == -1 ? 0 : g->output_state));
        if (g->type == G_INPUT) printf(" (INPUT)");
        printf("\n");
        g = g->next_all;
    }
}

/* Main */
int main(int argc, char **argv) {
    FILE *fp = stdin;
    if (argc >= 2) {
        fp = fopen(argv[1], "r");
        if (!fp) { perror("fopen"); return 1; }
    } else {
        printf("Reading circuit definition from stdin. (Provide filename as first arg to read file.)\n");
        printf("Enter lines (end with EOF / Ctrl+D):\n");
    }

    char outputs[128][ID_LEN];
    int num_outputs = 0;

    parse_input(fp, outputs, &num_outputs);

    if (fp != stdin) fclose(fp);

    /* If some gates have inputs/outputs but no declared type, leave them G_UNKNOWN.
       Typically primary inputs should be declared explicitly as INPUT id value. */

    /* run simulation */
    topological_simulate();

    /* results */
    print_states();
    if (num_outputs > 0) {
        printf("\nFinal outputs:\n");
        for (int i = 0; i < num_outputs; ++i) {
            int found = 0;
            int val = state_get(outputs[i], &found);
            printf("  %s = %s\n", outputs[i], found ? (val ? "1" : "0") : "UNDEFINED");
        }
    } else {
        printf("\nNo OUTPUT lines given. Add lines like: OUTPUT Z\n");
    }

    return 0;
}