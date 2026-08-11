/* ================================================================
   sos_engine.h  —  Embrio DS Edition  (Pure C)
   "Implementation of Linked Lists, Queues, and Hashing in a
    Hospital-Based Maternal Health Monitoring System"

   NEW FEATURES:
     1. Smart Emergency SOS      — weighted scoring O(k)
     2. Nearby Hospital Graph    — Dijkstra's Algorithm
     3. Emergency Priority Queue — max-heap SOS requests
     4. Pregnancy Lifecycle Mgmt — state transition logic
     5. Intelligent Hospital     — multi-criteria greedy ranking
================================================================ */

#ifndef SOS_ENGINE_H
#define SOS_ENGINE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ds_core.h"

/* ================================================================
   FEATURE 1 — SMART EMERGENCY SOS
   Weighted scoring algorithm: O(k) where k = number of symptoms
   Risk levels: LOW(0-29) MODERATE(30-49) HIGH(50-74) CRITICAL(75+)
================================================================ */

/* Each symptom has a weight 1–10 reflecting clinical severity */
typedef struct {
    char symptom[80];
    int  weight;          /* clinical severity weight */
} SymptomWeight;

/* Symptom weight table — defined once */
static const SymptomWeight SYMPTOM_TABLE[] = {
    { "Vaginal bleeding",              10 },
    { "Sudden fluid leakage",           9 },
    { "Severe abdominal pain",          9 },
    { "No fetal movement 12+ hours",    9 },
    { "Severe headache",                7 },
    { "Vision changes / blurring",      7 },
    { "Chest pain",                     8 },
    { "Shortness of breath",            8 },
    { "High fever above 38.5C",         6 },
    { "Sudden swelling face/hands",     6 },
    { "Fainting or dizziness",          7 },
    { "Seizures or convulsions",        10 },
    { "Severe vomiting",                5 },
    { "Painful urination",              3 },
    { "Mild headache",                  2 },
    { "Mild nausea",                    1 },
    { "Back pain",                      3 },
    { "Reduced appetite",               2 },
};
#define SYMPTOM_COUNT ((int)(sizeof(SYMPTOM_TABLE)/sizeof(SYMPTOM_TABLE[0])))

typedef enum {
    RISK_LOW      = 0,
    RISK_MODERATE = 1,
    RISK_HIGH     = 2,
    RISK_CRITICAL = 3
} RiskLevel;

typedef struct {
    int       total_score;
    RiskLevel level;
    char      level_str[12];   /* "LOW"|"MODERATE"|"HIGH"|"CRITICAL" */
    char      advice[256];
    int       notify_doctor;   /* 1 if HIGH or CRITICAL */
    int       call_ambulance;  /* 1 if CRITICAL */
} SOSResult;

/*
 * evaluate_sos()
 * Input:  selected_indices[] = array of indices into SYMPTOM_TABLE
 *         count              = how many symptoms selected
 * Output: SOSResult with score, level, advice
 * Time Complexity: O(k) where k = number of selected symptoms
 */
static SOSResult evaluate_sos(const int *selected_indices, int count) {
    SOSResult res;
    memset(&res, 0, sizeof(res));

    /* O(k) — iterate selected symptoms, accumulate weighted score */
    int i;
    for (i = 0; i < count; i++) {
        int idx = selected_indices[i];
        if (idx >= 0 && idx < SYMPTOM_COUNT)
            res.total_score += SYMPTOM_TABLE[idx].weight;
    }

    /* Classify risk level */
    if      (res.total_score >= 75) { res.level = RISK_CRITICAL; strcpy(res.level_str, "CRITICAL"); }
    else if (res.total_score >= 50) { res.level = RISK_HIGH;     strcpy(res.level_str, "HIGH"); }
    else if (res.total_score >= 30) { res.level = RISK_MODERATE; strcpy(res.level_str, "MODERATE"); }
    else                            { res.level = RISK_LOW;      strcpy(res.level_str, "LOW"); }

    /* Advice + flags */
    switch (res.level) {
        case RISK_CRITICAL:
            strcpy(res.advice,
                "CALL 108 IMMEDIATELY. Life-threatening emergency detected. "
                "Do not wait. Your doctor has been notified.");
            res.notify_doctor   = 1;
            res.call_ambulance  = 1;
            break;
        case RISK_HIGH:
            strcpy(res.advice,
                "Go to emergency care NOW. Your doctor has been alerted. "
                "Call 102 if you cannot travel safely.");
            res.notify_doctor   = 1;
            res.call_ambulance  = 0;
            break;
        case RISK_MODERATE:
            strcpy(res.advice,
                "Contact your doctor today. Monitor symptoms closely. "
                "If symptoms worsen, go to emergency immediately.");
            res.notify_doctor   = 0;
            res.call_ambulance  = 0;
            break;
        case RISK_LOW:
            strcpy(res.advice,
                "Rest and monitor your symptoms. Book an appointment "
                "if symptoms persist beyond 24 hours.");
            res.notify_doctor   = 0;
            res.call_ambulance  = 0;
            break;
    }
    return res;
}

/* ================================================================
   FEATURE 2 + 5 — HOSPITAL GRAPH + DIJKSTRA'S ALGORITHM
                   + INTELLIGENT MULTI-CRITERIA RANKING

   Hospitals are nodes in a weighted undirected graph.
   Edge weight = distance in km between hospitals.
   Dijkstra finds shortest path from patient location (node 0)
   to each hospital, then multi-criteria greedy ranking filters
   the top 3 best recommendations.
================================================================ */

#define HOSP_MAX    10    /* max hospitals in graph */
#define HOSP_INF    99999 /* infinity for Dijkstra  */

typedef struct {
    int  id;
    char name[100];
    char address[200];
    char phone[20];
    float distance_km;        /* from patient/Saveetha Hospital */
    int  has_icu;             /* 1 = yes */
    int  has_blood_bank;      /* 1 = yes */
    int  has_maternity;       /* 1 = yes */
    int  available_beds;      /* current count */
    int  is_24h;              /* 24-hour emergency */
    int  ranking_score;       /* computed by greedy ranker */
} Hospital;

/* Adjacency matrix for hospital graph */
typedef struct {
    Hospital nodes[HOSP_MAX];
    int      count;
    float    dist[HOSP_MAX][HOSP_MAX]; /* edge weights (km) */
} HospitalGraph;

/* Build the static hospital graph — Saveetha area, Chennai */
static void build_hospital_graph(HospitalGraph *g) {
    memset(g, 0, sizeof(HospitalGraph));

    /* node 0 = patient location (Saveetha Hospital itself) */
    g->nodes[0] = (Hospital){0,"Saveetha Medical College",
        "Thandalam, Chennai", "044-67109999",
        0.0f, 1,1,1, 30, 1, 0};

    g->nodes[1] = (Hospital){1,"Apollo Hospital Greams Road",
        "21 Greams Lane, Chennai","044-28290200",
        22.5f, 1,1,1, 45, 1, 0};

    g->nodes[2] = (Hospital){2,"Fortis Malar Hospital",
        "52 1st Main Rd, Adyar","044-42890000",
        28.3f, 1,1,1, 20, 1, 0};

    g->nodes[3] = (Hospital){3,"Kauvery Hospital",
        "199 Luz Church Rd, Mylapore","044-40007000",
        26.1f, 1,1,1, 35, 1, 0};

    g->nodes[4] = (Hospital){4,"MIOT International",
        "4/112 Mount Poonamallee Rd","044-42002288",
        8.4f,  1,1,1, 28, 1, 0};

    g->nodes[5] = (Hospital){5,"Sri Ramachandra Hospital",
        "1 Ramachandra Nagar, Porur","044-45928888",
        5.2f,  1,1,1, 40, 1, 0};

    g->nodes[6] = (Hospital){6,"Chettinad Health City",
        "Rajiv Gandhi Salai, Kelambakkam","044-47424242",
        14.7f, 1,0,1, 15, 1, 0};

    g->nodes[7] = (Hospital){7,"Gleneagles Global Hospital",
        "439 Cheran Nagar, Perumbakkam","044-44777000",
        18.9f, 1,1,1, 22, 1, 0};

    g->nodes[8] = (Hospital){8,"MGM Healthcare",
        "Nelson Manickam Rd, Aminjikarai","044-45019000",
        24.6f, 1,1,1, 18, 1, 0};

    g->nodes[9] = (Hospital){9,"Vijaya Hospital",
        "434 NSK Salai, Vadapalani","044-24800800",
        20.1f, 0,1,1, 12, 0, 0};

    g->count = 10;

    /* Build adjacency matrix — direct distances (km) */
    int i, j;
    for (i=0;i<HOSP_MAX;i++)
        for (j=0;j<HOSP_MAX;j++)
            g->dist[i][j] = (i==j) ? 0.0f : HOSP_INF;

    /* Define edges (bidirectional) */
    #define EDGE(a,b,d) g->dist[a][b]=d; g->dist[b][a]=d
    EDGE(0, 5,  5.2f);
    EDGE(0, 4,  8.4f);
    EDGE(0, 6, 14.7f);
    EDGE(0, 7, 18.9f);
    EDGE(0, 9, 20.1f);
    EDGE(0, 3, 26.1f);
    EDGE(0, 2, 28.3f);
    EDGE(0, 8, 24.6f);
    EDGE(0, 1, 22.5f);
    EDGE(4, 5,  4.1f);
    EDGE(5, 6, 12.0f);
    EDGE(6, 7,  6.8f);
    EDGE(7, 2,  9.5f);
    EDGE(2, 3,  4.2f);
    EDGE(3, 9,  5.8f);
    EDGE(9, 8,  6.3f);
    EDGE(8, 1,  3.1f);
    EDGE(1, 3,  3.4f);
    #undef EDGE
}

/*
 * dijkstra_from_patient()
 * Standard Dijkstra using a simple min-distance array.
 * Source = node 0 (patient location).
 * Fills out_dist[] with shortest distance to each hospital.
 * Time Complexity: O(V^2) — acceptable for V=10 hospitals
 */
static void dijkstra_from_patient(HospitalGraph *g, float out_dist[]) {
    int visited[HOSP_MAX] = {0};
    int i, u, v;
    for (i=0;i<g->count;i++) out_dist[i] = HOSP_INF;
    out_dist[0] = 0.0f;

    for (i=0;i<g->count;i++) {
        /* find unvisited node with minimum distance — O(V) */
        float min_d = HOSP_INF; u = -1;
        for (v=0;v<g->count;v++)
            if (!visited[v] && out_dist[v] < min_d)
                { min_d = out_dist[v]; u = v; }
        if (u < 0) break;
        visited[u] = 1;

        /* relax neighbours — O(V) */
        for (v=0;v<g->count;v++) {
            if (!visited[v] && g->dist[u][v] < HOSP_INF) {
                float nd = out_dist[u] + g->dist[u][v];
                if (nd < out_dist[v]) out_dist[v] = nd;
            }
        }
    }
}

/*
 * FEATURE 5 — Greedy Multi-Criteria Hospital Ranking
 * Score each hospital on: distance, beds, ICU, blood bank,
 * maternity care, 24h availability.
 * Returns top-3 hospital indices sorted by score.
 * Time Complexity: O(V log V) — sort after scoring
 */
typedef struct { int idx; int score; float dist; } HospRank;

static int rank_cmp(const void *a, const void *b) {
    const HospRank *ha = (const HospRank*)a;
    const HospRank *hb = (const HospRank*)b;
    if (hb->score != ha->score) return hb->score - ha->score;
    return (ha->dist > hb->dist) ? 1 : -1;
}

/*
 * recommend_hospitals()
 * need_icu, need_blood_bank, need_maternity: filter flags
 * Fills results[3] with top-3 recommended hospital indices.
 * Returns count of valid recommendations (0-3).
 */
static int recommend_hospitals(HospitalGraph *g,
                                float dijkstra_dist[],
                                int need_icu,
                                int need_blood_bank,
                                int need_maternity,
                                HospRank results[3]) {
    HospRank ranked[HOSP_MAX];
    int n = 0, i;

    for (i = 1; i < g->count; i++) {   /* skip node 0 = patient loc */
        Hospital *h = &g->nodes[i];
        if (dijkstra_dist[i] >= HOSP_INF) continue;

        /* Feature 5 — Filter stage */
        if (need_icu        && !h->has_icu)        continue;
        if (need_blood_bank && !h->has_blood_bank) continue;
        if (need_maternity  && !h->has_maternity)  continue;
        if (h->available_beds <= 0)                continue;

        /* Feature 5 — Greedy scoring (higher = better) */
        int score = 0;
        score += h->has_icu        ? 30 : 0;
        score += h->has_blood_bank ? 20 : 0;
        score += h->has_maternity  ? 25 : 0;
        score += h->is_24h         ? 15 : 0;
        score += h->available_beds > 20 ? 10 :
                 h->available_beds > 10 ?  5 : 2;
        /* distance penalty: subtract 1 point per 5km */
        score -= (int)(dijkstra_dist[i] / 5.0f);
        if (score < 0) score = 0;

        ranked[n].idx   = i;
        ranked[n].score = score;
        ranked[n].dist  = dijkstra_dist[i];
        h->ranking_score = score;
        n++;
    }

    /* Sort by score descending, then distance ascending */
    qsort(ranked, n, sizeof(HospRank), rank_cmp);

    int take = n < 3 ? n : 3;
    for (i = 0; i < take; i++) results[i] = ranked[i];
    return take;
}

/* ================================================================
   FEATURE 3 — EMERGENCY PRIORITY QUEUE (SOS Requests)
   Extends the PriorityQueue in ds_core.h with SOS-specific data.
================================================================ */

#define SOS_PQ_MAX 32

typedef struct {
    int   patient_id;
    char  patient_name[STR_MAX];
    int   risk_score;          /* from evaluate_sos()  */
    char  risk_level[12];      /* LOW/MODERATE/HIGH/CRITICAL */
    char  symptoms_summary[256];
    char  submitted_at[24];
    int   doctor_id;
    int   notified;            /* 1 = doctor notified  */
} SOSRequest;

typedef struct {
    SOSRequest data[SOS_PQ_MAX];
    int        size;
} SOSQueue;

static void sosq_init(SOSQueue *q) { q->size = 0; }

static void sosq_swap(SOSQueue *q, int a, int b) {
    SOSRequest t = q->data[a]; q->data[a] = q->data[b]; q->data[b] = t;
}

/* Sift up after insert — max-heap on risk_score */
static void sosq_sift_up(SOSQueue *q, int i) {
    while (i > 0) {
        int p = (i-1)/2;
        if (q->data[p].risk_score < q->data[i].risk_score)
            { sosq_swap(q, p, i); i = p; }
        else break;
    }
}

/* Sift down after extract */
static void sosq_sift_down(SOSQueue *q, int i) {
    while (1) {
        int l=2*i+1, r=2*i+2, hi=i;
        if (l<q->size && q->data[l].risk_score>q->data[hi].risk_score) hi=l;
        if (r<q->size && q->data[r].risk_score>q->data[hi].risk_score) hi=r;
        if (hi==i) break;
        sosq_swap(q, i, hi); i = hi;
    }
}

static void sosq_insert(SOSQueue *q, SOSRequest *req) {
    if (q->size >= SOS_PQ_MAX) return;
    q->data[q->size] = *req;
    sosq_sift_up(q, q->size++);
}

static SOSRequest sosq_extract_max(SOSQueue *q) {
    SOSRequest top = q->data[0];
    q->data[0] = q->data[--q->size];
    if (q->size > 0) sosq_sift_down(q, 0);
    return top;
}

static int sosq_empty(SOSQueue *q) { return q->size == 0; }

/* ================================================================
   FEATURE 4 — PREGNANCY LIFECYCLE STATE MACHINE
   States: EARLY(0-12) | SECOND(13-26) | THIRD(27-36) |
           NEAR_DELIVERY(37-42) | OVERDUE(>42) | DELIVERED
   Time Complexity: O(1) — single state evaluation
================================================================ */

typedef enum {
    PREG_EARLY        = 0,   /* weeks 1–12  */
    PREG_SECOND       = 1,   /* weeks 13–26 */
    PREG_THIRD        = 2,   /* weeks 27–36 */
    PREG_NEAR_DELIVERY= 3,   /* weeks 37–42 */
    PREG_OVERDUE      = 4,   /* weeks > 42  */
    PREG_DELIVERED    = 5,   /* marked by doctor */
    PREG_ARCHIVED     = 6,   /* record archived  */
} PregState;

typedef struct {
    int       patient_id;
    int       current_week;
    PregState state;
    char      state_label[32];
    char      trimester[32];
    char      advice[256];
    int       flag_near_delivery;
    int       flag_overdue;
    int       disable_preg_features; /* 1 after delivery/archive */
} PregnancyStatus;

/*
 * evaluate_pregnancy_state()
 * O(1) — single conditional decision tree
 */
static PregnancyStatus evaluate_pregnancy_state(int patient_id,
                                                 int week,
                                                 int is_delivered) {
    PregnancyStatus ps;
    memset(&ps, 0, sizeof(ps));
    ps.patient_id   = patient_id;
    ps.current_week = week;

    if (is_delivered) {
        ps.state = PREG_DELIVERED;
        strcpy(ps.state_label, "Delivered");
        strcpy(ps.trimester,   "Post-partum");
        strcpy(ps.advice,
            "Congratulations! Pregnancy record archived. "
            "Please attend post-natal check-ups.");
        ps.disable_preg_features = 1;
        return ps;
    }

    if (week > 42) {
        ps.state       = PREG_OVERDUE;
        ps.flag_overdue = 1;
        strcpy(ps.state_label, "Overdue");
        strcpy(ps.trimester,   "Overdue");
        strcpy(ps.advice,
            "⚠️ Pregnancy is overdue (>42 weeks). "
            "Contact your doctor immediately for induction assessment.");
    } else if (week >= 37) {
        ps.state             = PREG_NEAR_DELIVERY;
        ps.flag_near_delivery = 1;
        strcpy(ps.state_label, "Near Delivery");
        strcpy(ps.trimester,   "Third Trimester");
        strcpy(ps.advice,
            "You are near delivery (37-42 weeks). "
            "Pack your hospital bag. Watch for contractions.");
    } else if (week >= 27) {
        ps.state = PREG_THIRD;
        strcpy(ps.state_label, "Third Trimester");
        strcpy(ps.trimester,   "Third Trimester");
        strcpy(ps.advice,
            "Baby gaining weight rapidly. "
            "Weekly check-ups recommended. Start birth plan.");
    } else if (week >= 13) {
        ps.state = PREG_SECOND;
        strcpy(ps.state_label, "Second Trimester");
        strcpy(ps.trimester,   "Second Trimester");
        strcpy(ps.advice,
            "Energy improving. Anatomy scan at week 20. "
            "Iron-rich diet important.");
    } else if (week >= 1) {
        ps.state = PREG_EARLY;
        strcpy(ps.state_label, "First Trimester");
        strcpy(ps.trimester,   "First Trimester");
        strcpy(ps.advice,
            "Critical organ development phase. "
            "Take folic acid daily. Avoid alcohol and smoking.");
    } else {
        ps.state = PREG_EARLY;
        strcpy(ps.state_label, "Not Started");
        strcpy(ps.trimester,   "—");
        strcpy(ps.advice, "Enter your last menstrual period date.");
    }

    ps.disable_preg_features = 0;
    return ps;
}

/* ================================================================
   JSON SERIALISERS — emit each feature's result as JSON
================================================================ */

/* Feature 1 — SOS evaluation result */
static void sos_result_json(const SOSResult *r, char *out, int len) {
    snprintf(out, len,
        "\"sos_result\":{"
        "\"score\":%d,"
        "\"level\":\"%s\","
        "\"advice\":\"%s\","
        "\"notify_doctor\":%d,"
        "\"call_ambulance\":%d"
        "}",
        r->total_score, r->level_str, r->advice,
        r->notify_doctor, r->call_ambulance);
}

/* Feature 2+5 — Hospital recommendations */
static void hospitals_json(HospitalGraph *g,
                           HospRank *results, int count,
                           float *dists,
                           char *out, int len) {
    int used = 0, i;
    used += snprintf(out+used, len-used, "\"hospitals\":[");
    for (i = 0; i < count; i++) {
        Hospital *h = &g->nodes[results[i].idx];
        if (i) { out[used++] = ','; }
        used += snprintf(out+used, len-used,
            "{"
            "\"name\":\"%s\","
            "\"address\":\"%s\","
            "\"phone\":\"%s\","
            "\"distance_km\":%.1f,"
            "\"has_icu\":%d,"
            "\"has_blood_bank\":%d,"
            "\"has_maternity\":%d,"
            "\"available_beds\":%d,"
            "\"is_24h\":%d,"
            "\"score\":%d"
            "}",
            h->name, h->address, h->phone,
            dists[results[i].idx],
            h->has_icu, h->has_blood_bank,
            h->has_maternity, h->available_beds,
            h->is_24h, h->ranking_score);
    }
    snprintf(out+used, len-used, "]");
}

/* Feature 4 — Pregnancy lifecycle status */
static void pregnancy_status_json(const PregnancyStatus *ps,
                                   char *out, int len) {
    snprintf(out, len,
        "\"preg_status\":{"
        "\"week\":%d,"
        "\"state\":\"%s\","
        "\"trimester\":\"%s\","
        "\"advice\":\"%s\","
        "\"near_delivery\":%d,"
        "\"overdue\":%d,"
        "\"disable_preg_features\":%d"
        "}",
        ps->current_week,
        ps->state_label,
        ps->trimester,
        ps->advice,
        ps->flag_near_delivery,
        ps->flag_overdue,
        ps->disable_preg_features);
}

/* Feature 3 — SOS Priority Queue JSON (top entries) */
static void sosq_json(SOSQueue *q, char *out, int len) {
    /* non-destructive peek — copy queue, drain copy */
    SOSQueue tmp = *q;
    int used = 0, first = 1;
    used += snprintf(out+used, len-used, "\"sos_queue\":[");
    while (!sosq_empty(&tmp)) {
        SOSRequest r = sosq_extract_max(&tmp);
        if (!first) { out[used++] = ','; }
        first = 0;
        used += snprintf(out+used, len-used,
            "{"
            "\"patient_id\":%d,"
            "\"patient_name\":\"%s\","
            "\"risk_score\":%d,"
            "\"risk_level\":\"%s\","
            "\"symptoms\":\"%s\","
            "\"submitted_at\":\"%s\","
            "\"notified\":%d"
            "}",
            r.patient_id, r.patient_name,
            r.risk_score, r.risk_level,
            r.symptoms_summary, r.submitted_at, r.notified);
    }
    snprintf(out+used, len-used, "]");
}

#endif /* SOS_ENGINE_H */