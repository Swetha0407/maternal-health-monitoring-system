/* ================================================================
   ds_core.h  —  Embrio DS Edition
   "Implementation of Linked Lists, Queues, and Hashing in a
    Hospital-Based Maternal Health Monitoring System"

   Data Structures defined here:
     1. Linked List       — Patient records
     2. Queue             — Appointment scheduling (FIFO)
     3. Priority Queue    — Emergency / high-risk cases
     4. Hash Table        — Login authentication
     5. Stack             — Navigation history
     6. Linear/Binary Search — Patient lookup
     7. Bubble/Merge Sort — Report sorting
     8. Tree              — Hospital menu hierarchy
     9. Graph             — Doctor–Patient relationships
    10. Notification Queue— In-order notification processing
    11. Array Cache       — Patient DB record cache
================================================================ */

#ifndef DS_CORE_H
#define DS_CORE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ── string constants ─────────────────────────────────────── */
#define STR_MAX   200
#define HASH_SIZE 101     /* prime — hash table buckets        */
#define CACHE_MAX  50     /* patient array cache capacity      */
#define STACK_MAX  64     /* navigation stack depth            */
#define SLOT_MAX   14     /* appointment time slots per day    */
#define GRAPH_MAX  20     /* max nodes in doctor-patient graph */

//LINKED LIST — Patient Records
       
typedef struct PatientNode {
    int    patient_id;
    char   full_name[STR_MAX];
    char   dob[20];
    int    age;
    char   phone[20];
    char   blood_group[6];
    int    pregnancy_week;
    char   lmp_date[20];
    char   emergency_contact[20];
    int    assigned_doctor_id;         /* 0 = unassigned */
    struct PatientNode *next;
} PatientNode;

typedef struct {
    PatientNode *head;
    int          size;
} PatientList;

/* initialise */
static void pl_init(PatientList *l) { l->head = NULL; l->size = 0; }

/* insert at tail */
static void pl_insert_tail(PatientList *l, PatientNode *n) {
    n->next = NULL;
    if (!l->head) { l->head = n; }
    else {
        PatientNode *cur = l->head;
        while (cur->next) cur = cur->next;
        cur->next = n;
    }
    l->size++;
}

/* insert at front */
static void pl_insert_front(PatientList *l, PatientNode *n) {
    n->next = l->head;
    l->head = n;
    l->size++;
}

/* find by id — O(n) linear traversal */
static PatientNode *pl_find_id(PatientList *l, int id) {
    PatientNode *cur = l->head;
    while (cur) { if (cur->patient_id == id) return cur; cur = cur->next; }
    return NULL;
}

/* linear search by name (partial, case-insensitive) */
static PatientNode *pl_search_name(PatientList *l, const char *q) {
    PatientNode *cur = l->head;
    while (cur) {
        /* simple case-insensitive substring */
        char haystack[STR_MAX], needle[STR_MAX];
        int i;
        for (i=0;cur->full_name[i];i++) haystack[i]=(char)(cur->full_name[i]|32);
        haystack[i]='\0';
        for (i=0;q[i];i++) needle[i]=(char)(q[i]|32);
        needle[i]='\0';
        if (strstr(haystack, needle)) return cur;
        cur = cur->next;
    }
    return NULL;
}

/* delete by id */
static int pl_delete(PatientList *l, int id) {
    PatientNode *cur = l->head, *prev = NULL;
    while (cur) {
        if (cur->patient_id == id) {
            if (prev) prev->next = cur->next;
            else      l->head    = cur->next;
            free(cur); l->size--;
            return 1;
        }
        prev = cur; cur = cur->next;
    }
    return 0;
}

/* free entire list */
static void pl_free(PatientList *l) {
    PatientNode *cur = l->head;
    while (cur) { PatientNode *tmp = cur->next; free(cur); cur = tmp; }
    l->head = NULL; l->size = 0;
}

// Queue Implementation — Appointment Scheduling (FIFO)
typedef struct ApptQueueNode {
    int  appointment_id;
    int  patient_id;
    int  doctor_id;
    char appointment_date[20];
    char appointment_time[10];
    char reason[STR_MAX];
    char status[20];               /* pending|confirmed|cancelled|completed */
    struct ApptQueueNode *next;
} ApptQueueNode;

typedef struct {
    ApptQueueNode *front;   /* dequeue from here */
    ApptQueueNode *rear;    /* enqueue here       */
    int            size;
} ApptQueue;

static void aq_init(ApptQueue *q) { q->front = q->rear = NULL; q->size = 0; }

/* enqueue — O(1) */
static void aq_enqueue(ApptQueue *q, ApptQueueNode *n) {
    n->next = NULL;
    if (!q->rear) { q->front = q->rear = n; }
    else          { q->rear->next = n; q->rear = n; }
    q->size++;
}

/* dequeue — O(1) */
static ApptQueueNode *aq_dequeue(ApptQueue *q) {
    if (!q->front) return NULL;
    ApptQueueNode *n = q->front;
    q->front = q->front->next;
    if (!q->front) q->rear = NULL;
    q->size--;
    n->next = NULL;
    return n;
}

static int aq_empty(ApptQueue *q) { return q->front == NULL; }

static void aq_free(ApptQueue *q) {
    while (!aq_empty(q)) { ApptQueueNode *n = aq_dequeue(q); free(n); }
}

// PRIORITY QUEUE — Emergency / High-Risk Cases

#define PQ_MAX 64

typedef struct {
    int  patient_id;
    char patient_name[STR_MAX];
    char alert_msg[STR_MAX];
    int  priority;              /* 1=normal 2=warning 3=critical */
} PQItem;

typedef struct {
    PQItem data[PQ_MAX];
    int    size;
} PriorityQueue;

static void pq_init(PriorityQueue *pq) { pq->size = 0; }

static void pq_swap(PQItem *a, PQItem *b) { PQItem t=*a; *a=*b; *b=t; }

/* sift-up after insert */
static void pq_sift_up(PriorityQueue *pq, int i) {
    while (i > 0) {
        int par = (i-1)/2;
        if (pq->data[par].priority < pq->data[i].priority) {
            pq_swap(&pq->data[par], &pq->data[i]);
            i = par;
        } else break;
    }
}

/* sift-down after extract */
static void pq_sift_down(PriorityQueue *pq, int i) {
    while (1) {
        int l=2*i+1, r=2*i+2, largest=i;
        if (l<pq->size && pq->data[l].priority>pq->data[largest].priority) largest=l;
        if (r<pq->size && pq->data[r].priority>pq->data[largest].priority) largest=r;
        if (largest==i) break;
        pq_swap(&pq->data[i], &pq->data[largest]);
        i = largest;
    }
}

static void pq_insert(PriorityQueue *pq, int pid, const char *name, const char *msg, int prio) {
    if (pq->size >= PQ_MAX) return;
    int i = pq->size++;
    pq->data[i].patient_id = pid;
    strncpy(pq->data[i].patient_name, name, STR_MAX-1);
    strncpy(pq->data[i].alert_msg,    msg,  STR_MAX-1);
    pq->data[i].priority = prio;
    pq_sift_up(pq, i);
}

static PQItem pq_extract_max(PriorityQueue *pq) {
    PQItem top = pq->data[0];
    pq->data[0] = pq->data[--pq->size];
    if (pq->size > 0) pq_sift_down(pq, 0);
    return top;
}

static int pq_empty(PriorityQueue *pq) { return pq->size == 0; }

/* compute alert priority from vitals */
static int compute_priority(int bps, int bpd, double sg, double tmp) {
    if (bps>160 || bpd>110 || sg>200.0 || tmp>38.5) return 3;
    if (bps>140 || bpd>90  || sg>140.0 || tmp>37.5) return 2;
    return 1;
}

// Hash Table — Login Authentication
typedef struct HashEntry {
    char   email[STR_MAX];
    char   password_hash[64];
    int    user_id;
    int    ref_id;
    char   role[16];             /* patient|doctor|admin */
    int    is_active;
    struct HashEntry *next;      /* chaining */
} HashEntry;

typedef struct {
    HashEntry *buckets[HASH_SIZE];
    int        count;
} HashTable;

/* djb2 hash function */
static unsigned int ht_hash(const char *key) {
    unsigned int h = 5381;
    while (*key) h = ((h<<5)+h)^(unsigned char)*key++;
    return h % HASH_SIZE;
}

static void ht_init(HashTable *ht) {
    int i; for (i=0;i<HASH_SIZE;i++) ht->buckets[i]=NULL;
    ht->count = 0;
}

static void ht_insert(HashTable *ht, const char *email,
                      const char *pw_hash, int uid, int ref_id,
                      const char *role, int active) {
    unsigned int idx = ht_hash(email);
    /* check existing → update */
    HashEntry *e = ht->buckets[idx];
    while (e) {
        if (strcmp(e->email, email)==0) {
            strncpy(e->password_hash, pw_hash, 63);
            e->user_id   = uid;
            e->ref_id    = ref_id;
            e->is_active = active;
            strncpy(e->role, role, 15);
            return;
        }
        e = e->next;
    }
    /* new entry */
    HashEntry *n = (HashEntry*)malloc(sizeof(HashEntry));
    strncpy(n->email,         email,   STR_MAX-1);
    strncpy(n->password_hash, pw_hash, 63);
    n->user_id   = uid;
    n->ref_id    = ref_id;
    n->is_active = active;
    strncpy(n->role, role, 15);
    n->next = ht->buckets[idx];
    ht->buckets[idx] = n;
    ht->count++;
}

/* lookup — O(1) average */
static HashEntry *ht_lookup(HashTable *ht, const char *email) {
    unsigned int idx = ht_hash(email);
    HashEntry *e = ht->buckets[idx];
    while (e) { if (strcmp(e->email, email)==0) return e; e=e->next; }
    return NULL;
}

static void ht_delete(HashTable *ht, const char *email) {
    unsigned int idx = ht_hash(email);
    HashEntry *e=ht->buckets[idx], *prev=NULL;
    while (e) {
        if (strcmp(e->email,email)==0) {
            if (prev) prev->next=e->next; else ht->buckets[idx]=e->next;
            free(e); ht->count--; return;
        }
        prev=e; e=e->next;
    }
}

static void ht_free(HashTable *ht) {
    int i;
    for (i=0;i<HASH_SIZE;i++) {
        HashEntry *e=ht->buckets[i];
        while (e) { HashEntry *t=e->next; free(e); e=t; }
        ht->buckets[i]=NULL;
    }
    ht->count=0;
}

/* simple password hash (djb2 variant) — for production use bcrypt */
static void hash_password(const char *pw, char *out) {
    unsigned long h=5381;
    while (*pw) h=((h<<5)+h)^(unsigned char)*pw++;
    snprintf(out, 64, "%016lx", h);
}

/* ================================================================
   5.  STACK — Navigation History
       push/pop page names for back-navigation.
================================================================ */
typedef struct {
    char pages[STACK_MAX][STR_MAX];
    int  top;
} NavStack;

static void ns_init(NavStack *s)  { s->top = -1; }
static int  ns_empty(NavStack *s) { return s->top < 0; }
static int  ns_full(NavStack *s)  { return s->top >= STACK_MAX-1; }

static void ns_push(NavStack *s, const char *page) {
    if (ns_full(s)) return;
    strncpy(s->pages[++s->top], page, STR_MAX-1);
}

static const char *ns_pop(NavStack *s) {
    if (ns_empty(s)) return NULL;
    return s->pages[s->top--];
}

static const char *ns_peek(NavStack *s) {
    if (ns_empty(s)) return NULL;
    return s->pages[s->top];
}

/* ================================================================
   6.  SEARCH — Linear Search & Binary Search on patient array
================================================================ */
typedef struct {
    int  patient_id;
    char full_name[STR_MAX];
    int  pregnancy_week;
    char blood_group[6];
} CacheEntry;

/* Array cache for patients */
typedef struct {
    CacheEntry data[CACHE_MAX];
    int        size;
} PatientCache;

static void cache_init(PatientCache *c) { c->size=0; }

static void cache_add(PatientCache *c, int id, const char *name,
                      int week, const char *bg) {
    if (c->size >= CACHE_MAX) return;
    int i = c->size++;
    c->data[i].patient_id      = id;
    c->data[i].pregnancy_week  = week;
    strncpy(c->data[i].full_name,   name, STR_MAX-1);
    strncpy(c->data[i].blood_group, bg,   5);
}

/* linear search by name — O(n) */
static int linear_search_name(PatientCache *c, const char *name) {
    int i;
    for (i=0;i<c->size;i++)
        if (strstr(c->data[i].full_name, name)) return i;
    return -1;
}

/* binary search by id (requires sorted array) — O(log n) */
static int binary_search_id(PatientCache *c, int id) {
    int lo=0, hi=c->size-1;
    while (lo<=hi) {
        int mid=(lo+hi)/2;
        if      (c->data[mid].patient_id==id) return mid;
        else if (c->data[mid].patient_id <id) lo=mid+1;
        else                                   hi=mid-1;
    }
    return -1;
}

/* ================================================================
   7.  SORTING — Bubble Sort & Merge Sort
       Bubble Sort  : small appointment lists
       Merge Sort   : larger health-record lists by date string
================================================================ */

/* bubble sort cache by patient_id ascending */
static void bubble_sort_cache(PatientCache *c) {
    int i,j;
    for (i=0;i<c->size-1;i++)
        for (j=0;j<c->size-1-i;j++)
            if (c->data[j].patient_id > c->data[j+1].patient_id) {
                CacheEntry t=c->data[j]; c->data[j]=c->data[j+1]; c->data[j+1]=t;
            }
}

/* appointment array for merge sort */
typedef struct {
    int  appointment_id;
    int  patient_id;
    char appointment_date[20];
    char status[20];
} ApptRecord;

static void merge(ApptRecord *arr, int l, int m, int r) {
    int n1=m-l+1, n2=r-m, i,j,k;
    ApptRecord *L=(ApptRecord*)malloc(n1*sizeof(ApptRecord));
    ApptRecord *R=(ApptRecord*)malloc(n2*sizeof(ApptRecord));
    for (i=0;i<n1;i++) L[i]=arr[l+i];
    for (j=0;j<n2;j++) R[j]=arr[m+1+j];
    i=j=0; k=l;
    while (i<n1&&j<n2) {
        if (strcmp(L[i].appointment_date, R[j].appointment_date)<=0) arr[k++]=L[i++];
        else arr[k++]=R[j++];
    }
    while (i<n1) arr[k++]=L[i++];
    while (j<n2) arr[k++]=R[j++];
    free(L); free(R);
}

static void merge_sort(ApptRecord *arr, int l, int r) {
    if (l<r) { int m=(l+r)/2; merge_sort(arr,l,m); merge_sort(arr,m+1,r); merge(arr,l,m,r); }
}

/* ================================================================
   8.  TREE — Hospital Menu Hierarchy
       Each node = one page/section with up to 6 children.
================================================================ */
#define TREE_CHILDREN 6
#define TREE_NODES    32

typedef struct MenuNode {
    int  id;
    char label[80];
    char url[STR_MAX];
    char role[16];               /* who can see: patient|doctor|admin|all */
    int  children[TREE_CHILDREN];
    int  child_count;
    int  parent;
} MenuNode;

typedef struct {
    MenuNode nodes[TREE_NODES];
    int      count;
    int      root;
} MenuTree;

static void mt_init(MenuTree *t) { t->count=0; t->root=0; }

static int mt_add(MenuTree *t, const char *label, const char *url,
                  const char *role, int parent_id) {
    if (t->count >= TREE_NODES) return -1;
    int id = t->count++;
    MenuNode *n = &t->nodes[id];
    n->id          = id;
    n->child_count = 0;
    n->parent      = parent_id;
    strncpy(n->label, label, 79);
    strncpy(n->url,   url,   STR_MAX-1);
    strncpy(n->role,  role,  15);
    /* register as child of parent */
    if (parent_id >= 0 && t->nodes[parent_id].child_count < TREE_CHILDREN)
        t->nodes[parent_id].children[t->nodes[parent_id].child_count++] = id;
    return id;
}

/* Build the Embrio menu tree */
static void mt_build_embrio(MenuTree *t) {
    mt_init(t);
    int root  = mt_add(t, "Embrio",            "/",                             "all",     -1);
    int pub   = mt_add(t, "Public",            "/shared/index.html",            "all",     root);
                mt_add(t, "Login",             "/shared/login.html",            "all",     pub);
                mt_add(t, "Register",          "/patient/register.html",        "patient", pub);
    int pat   = mt_add(t, "Patient Portal",    "/patient/dashboard.html",       "patient", root);
                mt_add(t, "Dashboard",         "/patient/dashboard.html",       "patient", pat);
                mt_add(t, "Health Records",    "/patient/records.html",         "patient", pat);
                mt_add(t, "Pregnancy & Baby",  "/patient/pregnancy.html",       "patient", pat);
                mt_add(t, "Appointments",      "/patient/appointments.html",    "patient", pat);
                mt_add(t, "Emergency",         "/patient/emergency.html",       "patient", pat);
    int doc   = mt_add(t, "Doctor Portal",     "/doctor/dashboard.html",        "doctor",  root);
                mt_add(t, "Dashboard",         "/doctor/dashboard.html",        "doctor",  doc);
                mt_add(t, "My Patients",       "/doctor/patients.html",         "doctor",  doc);
                mt_add(t, "Add Vitals",        "/doctor/vitals.html",           "doctor",  doc);
                mt_add(t, "Medical Notes",     "/doctor/notes.html",            "doctor",  doc);
                mt_add(t, "Appointments",      "/doctor/appointments.html",     "doctor",  doc);
    int adm   = mt_add(t, "Admin Portal",      "/admin/dashboard.html",         "admin",   root);
                mt_add(t, "Dashboard",         "/admin/dashboard.html",         "admin",   adm);
                mt_add(t, "Patients",          "/admin/patients.html",          "admin",   adm);
                mt_add(t, "Doctors",           "/admin/doctors.html",           "admin",   adm);
                mt_add(t, "Assignments",       "/admin/assignments.html",       "admin",   adm);
    t->root = root;
}

/* ================================================================
   9.  GRAPH — Doctor–Patient Relationships
       Adjacency list: each doctor node has a linked list of
       connected patient node IDs.
================================================================ */
typedef struct GraphEdge {
    int              patient_id;
    struct GraphEdge *next;
} GraphEdge;

typedef struct {
    int        doctor_id;
    char       doctor_name[STR_MAX];
    GraphEdge *patients;   /* adjacency list */
    int        degree;     /* number of assigned patients */
} GraphNode;

typedef struct {
    GraphNode nodes[GRAPH_MAX];
    int       node_count;
} DPGraph;

static void graph_init(DPGraph *g) {
    int i;
    for (i=0;i<GRAPH_MAX;i++) { g->nodes[i].doctor_id=-1; g->nodes[i].patients=NULL; g->nodes[i].degree=0; }
    g->node_count=0;
}

static int graph_add_doctor(DPGraph *g, int doc_id, const char *name) {
    if (g->node_count >= GRAPH_MAX) return -1;
    int i = g->node_count++;
    g->nodes[i].doctor_id = doc_id;
    strncpy(g->nodes[i].doctor_name, name, STR_MAX-1);
    g->nodes[i].patients = NULL;
    g->nodes[i].degree   = 0;
    return i;
}

static int graph_find_doctor(DPGraph *g, int doc_id) {
    int i; for (i=0;i<g->node_count;i++) if (g->nodes[i].doctor_id==doc_id) return i;
    return -1;
}

static void graph_add_edge(DPGraph *g, int doc_id, int pat_id) {
    int idx = graph_find_doctor(g, doc_id);
    if (idx < 0) return;
    /* check duplicate */
    GraphEdge *e = g->nodes[idx].patients;
    while (e) { if (e->patient_id==pat_id) return; e=e->next; }
    GraphEdge *ne = (GraphEdge*)malloc(sizeof(GraphEdge));
    ne->patient_id       = pat_id;
    ne->next             = g->nodes[idx].patients;
    g->nodes[idx].patients = ne;
    g->nodes[idx].degree++;
}

static int graph_is_assigned(DPGraph *g, int doc_id, int pat_id) {
    int idx = graph_find_doctor(g, doc_id);
    if (idx < 0) return 0;
    GraphEdge *e = g->nodes[idx].patients;
    while (e) { if (e->patient_id==pat_id) return 1; e=e->next; }
    return 0;
}

static void graph_remove_edge(DPGraph *g, int doc_id, int pat_id) {
    int idx = graph_find_doctor(g, doc_id);
    if (idx < 0) return;
    GraphEdge *e=g->nodes[idx].patients, *prev=NULL;
    while (e) {
        if (e->patient_id==pat_id) {
            if (prev) prev->next=e->next; else g->nodes[idx].patients=e->next;
            free(e); g->nodes[idx].degree--; return;
        }
        prev=e; e=e->next;
    }
}

static void graph_free(DPGraph *g) {
    int i;
    for (i=0;i<g->node_count;i++) {
        GraphEdge *e=g->nodes[i].patients;
        while (e) { GraphEdge *t=e->next; free(e); e=t; }
        g->nodes[i].patients=NULL;
    }
}

/* ================================================================
   10. NOTIFICATION QUEUE — processed in order received (FIFO)
================================================================ */
typedef struct NotifNode {
    int  patient_id;
    int  doctor_id;
    char message[STR_MAX];
    char type[12];           /* info|warning|critical */
    char target[10];         /* patient|doctor|both   */
    struct NotifNode *next;
} NotifNode;

typedef struct {
    NotifNode *front;
    NotifNode *rear;
    int        size;
} NotifQueue;

static void nq_init(NotifQueue *q) { q->front=q->rear=NULL; q->size=0; }

static void nq_enqueue(NotifQueue *q, int pid, int did,
                       const char *msg, const char *type, const char *target) {
    NotifNode *n = (NotifNode*)malloc(sizeof(NotifNode));
    n->patient_id = pid; n->doctor_id = did;
    strncpy(n->message, msg,    STR_MAX-1);
    strncpy(n->type,    type,   11);
    strncpy(n->target,  target, 9);
    n->next = NULL;
    if (!q->rear) { q->front=q->rear=n; }
    else          { q->rear->next=n; q->rear=n; }
    q->size++;
}

static NotifNode *nq_dequeue(NotifQueue *q) {
    if (!q->front) return NULL;
    NotifNode *n=q->front;
    q->front=q->front->next;
    if (!q->front) q->rear=NULL;
    q->size--; n->next=NULL;
    return n;
}

static void nq_free(NotifQueue *q) {
    while (q->front) { NotifNode *n=nq_dequeue(q); free(n); }
}

/* ================================================================
   11. ARRAY CACHE — Temporary storage of DB-fetched records
       Fixed-size array; populated from MySQL, used for quick
       in-memory search / sort before rendering JSON.
================================================================ */
/* PatientCache already defined above in section 6 */

/* ── health record cache ────────────────────────────────────── */
typedef struct {
    int    monitor_id;
    int    patient_id;
    int    bp_systolic;
    int    bp_diastolic;
    double weight;
    double sugar_level;
    double temperature;
    char   symptoms[STR_MAX];
    char   record_date[24];
} HealthRecord;

typedef struct {
    HealthRecord data[CACHE_MAX];
    int          size;
} HealthCache;

static void hc_init(HealthCache *c)  { c->size=0; }

static void hc_add(HealthCache *c, HealthRecord *r) {
    if (c->size >= CACHE_MAX) return;
    c->data[c->size++] = *r;
}

/* bubble sort health cache by date (descending) */
static void hc_sort_desc(HealthCache *c) {
    int i,j;
    for (i=0;i<c->size-1;i++)
        for (j=0;j<c->size-1-i;j++)
            if (strcmp(c->data[j].record_date, c->data[j+1].record_date) < 0) {
                HealthRecord t=c->data[j]; c->data[j]=c->data[j+1]; c->data[j+1]=t;
            }
}

#endif /* DS_CORE_H */