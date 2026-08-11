/* ================================================================
   sos.c  —  Embrio DS Edition  (Pure C)
   "Implementation of Linked Lists, Queues, and Hashing in a
    Hospital-Based Maternal Health Monitoring System"

   Dedicated SOS CGI — handles all 5 new emergency features:
     1. Smart Emergency SOS      — weighted scoring O(k)
     2. Nearby Hospital Graph    — Dijkstra's Algorithm
     3. Emergency Priority Queue — max-heap SOS requests
     4. Pregnancy Lifecycle      — state transition logic
     5. Intelligent Hospital     — greedy multi-criteria ranking

   Actions:
     get_symptoms       — return symptom list with weights
     evaluate_sos       — score selected symptoms, notify doctor
     get_hospitals      — Dijkstra + ranked hospital list
     get_preg_status    — pregnancy lifecycle state
     get_sos_queue      — doctor: view priority-ordered SOS queue
     mark_delivered     — doctor: mark pregnancy as delivered
     dismiss_sos        — doctor: acknowledge SOS request

   Compile:
     gcc sos.c -o sos.cgi -lmysqlclient -lm
     (Windows XAMPP)
     gcc sos.c -o sos.cgi -lmysql -lm -I"C:\xampp\mysql\include" -L"C:\xampp\mysql\lib"
================================================================ */

#include "cgi_utils.h"
#include "sos_engine.h"
#include <time.h>

/* ── Global DS instances ─────────────────────────────────────── */
static SOSQueue      g_sos_q;      /* Feature 3 — SOS priority queue  */
static HospitalGraph g_hosp_graph; /* Feature 2 — hospital graph      */
static NotifQueue    g_notif_q;    /* Notification queue — alerts      */

/* ================================================================
   ACTION: get_symptoms
   Returns the full symptom list with weights so the frontend
   can render checkboxes. O(k) where k = SYMPTOM_COUNT.
================================================================ */
static void do_get_symptoms(void) {
    send_header(NULL);
    printf("{\"ok\":true,\"symptoms\":[");
    int i;
    for (i = 0; i < SYMPTOM_COUNT; i++) {
        if (i) printf(",");
        printf("{\"id\":%d,\"label\":\"%s\",\"weight\":%d}",
               i,
               SYMPTOM_TABLE[i].symptom,
               SYMPTOM_TABLE[i].weight);
    }
    printf("]}");
}

/* ================================================================
   ACTION: evaluate_sos
   DS Used:
     Feature 1 — weighted scoring algorithm O(k)
     Feature 3 — insert into SOS Priority Queue
     Notification Queue — alert doctor if HIGH/CRITICAL
   Input POST params:
     symptoms  = comma-separated indices e.g. "0,3,5"
     patient_id (from session)
================================================================ */
static void do_evaluate_sos(MYSQL *conn, Session *s) {
    int pid = s->ref_id;

    /* ── parse comma-separated symptom indices ───────────────── */
    const char *raw = form_get("symptoms");
    int indices[SYMPTOM_COUNT];
    int count = 0;

    char buf[512]; strncpy(buf, raw, 511); buf[511] = '\0';
    char *tok = strtok(buf, ",");
    while (tok && count < SYMPTOM_COUNT) {
        int idx = atoi(tok);
        if (idx >= 0 && idx < SYMPTOM_COUNT)
            indices[count++] = idx;
        tok = strtok(NULL, ",");
    }

    if (count == 0) { json_fail("No symptoms selected"); return; }

    /* ── Feature 1 — evaluate SOS with weighted scoring O(k) ─── */
    SOSResult result = evaluate_sos(indices, count);

    /* ── get patient name ────────────────────────────────────── */
    char pname[STR_MAX] = "Patient";
    char q[256];
    snprintf(q, 256,
        "SELECT full_name FROM patients WHERE patient_id=%d", pid);
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
        if (row) strncpy(pname, row[0], STR_MAX-1);
        if (r) mysql_free_result(r);
    }

    /* ── get assigned doctor ─────────────────────────────────── */
    int did = 0;
    snprintf(q, 256,
        "SELECT doctor_id FROM doctor_patient_assignments "
        "WHERE patient_id=%d LIMIT 1", pid);
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
        if (row) did = atoi(row[0]);
        if (r) mysql_free_result(r);
    }

    /* ── build symptoms summary string ───────────────────────── */
    char symp_summary[256] = "";
    int i;
    for (i = 0; i < count; i++) {
        if (i && strlen(symp_summary) < 200)
            strncat(symp_summary, ", ", 255-strlen(symp_summary));
        strncat(symp_summary,
                SYMPTOM_TABLE[indices[i]].symptom,
                255-strlen(symp_summary));
    }

    /* ── Feature 3 — insert into SOS Priority Queue ─────────── */
    sosq_init(&g_sos_q);

    /* load existing SOS requests from DB into queue */
    snprintf(q, 512,
        "SELECT patient_id,patient_name,risk_score,risk_level,"
        "symptoms_summary,submitted_at,notified "
        "FROM sos_requests "
        "WHERE status='active' ORDER BY submitted_at DESC LIMIT 30");
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW row;
        while ((row = mysql_fetch_row(r))) {
            SOSRequest req;
            memset(&req, 0, sizeof(req));
            req.patient_id  = atoi(row[0]);
            req.risk_score  = atoi(row[2]);
            req.doctor_id   = did;
            req.notified    = atoi(row[6]);
            strncpy(req.patient_name,     row[1], STR_MAX-1);
            strncpy(req.risk_level,       row[3], 11);
            strncpy(req.symptoms_summary, row[4], 255);
            strncpy(req.submitted_at,     row[5], 23);
            sosq_insert(&g_sos_q, &req);
        }
        mysql_free_result(r);
    }

    /* build new SOS request and insert into queue */
    SOSRequest new_req;
    memset(&new_req, 0, sizeof(new_req));
    new_req.patient_id  = pid;
    new_req.risk_score  = result.total_score;
    new_req.doctor_id   = did;
    new_req.notified    = result.notify_doctor;
    strncpy(new_req.patient_name,     pname,        STR_MAX-1);
    strncpy(new_req.risk_level,       result.level_str, 11);
    strncpy(new_req.symptoms_summary, symp_summary, 255);

    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    strftime(new_req.submitted_at, 24, "%Y-%m-%d %H:%M", t);

    sosq_insert(&g_sos_q, &new_req);

    /* ── persist new SOS request to DB ──────────────────────── */
    char e_name[STR_MAX], e_symp[256], e_level[16];
    sql_esc(conn, pname,        e_name,  STR_MAX);
    sql_esc(conn, symp_summary, e_symp,  256);
    sql_esc(conn, result.level_str, e_level, 16);

    snprintf(q, 512,
        "INSERT INTO sos_requests "
        "(patient_id,doctor_id,patient_name,risk_score,risk_level,"
        "symptoms_summary,notified) "
        "VALUES (%d,%d,'%s',%d,'%s','%s',%d)",
        pid, did, e_name, result.total_score,
        e_level, e_symp, result.notify_doctor);
    mysql_query(conn, q);
    int sos_id = (int)mysql_insert_id(conn);

    /* ── Feature 1+3 — notify doctor if HIGH or CRITICAL ────── */
    if (result.notify_doctor && did > 0) {
        nq_init(&g_notif_q);
        char alert_msg[512];
        snprintf(alert_msg, 512,
            "🚨 SOS ALERT from %s. Risk: %s (score: %d). "
            "Symptoms: %s. Immediate attention required.",
            pname, result.level_str, result.total_score, symp_summary);
        nq_enqueue(&g_notif_q, pid, did, alert_msg,
                   result.level == RISK_CRITICAL ? "critical" : "warning",
                   "doctor");
        flush_notif_queue(conn, &g_notif_q);

        /* also update alerts table directly */
        char e_msg[1024]; sql_esc(conn, alert_msg, e_msg, 1024);
        snprintf(q, 1024,
            "INSERT INTO alerts "
            "(patient_id,doctor_id,alert_message,alert_type,target_role) "
            "VALUES (%d,%d,'%s','%s','doctor')",
            pid, did, e_msg,
            result.level == RISK_CRITICAL ? "critical" : "warning");
        mysql_query(conn, q);
    }

    /* ── also run Dijkstra for hospital recs in same response ── */
    build_hospital_graph(&g_hosp_graph);
    float dists[HOSP_MAX];
    dijkstra_from_patient(&g_hosp_graph, dists);

    /* For HIGH/CRITICAL: need ICU + maternity; MODERATE: maternity only */
    int need_icu  = (result.level >= RISK_HIGH) ? 1 : 0;
    int need_bb   = (result.level >= RISK_HIGH) ? 1 : 0;
    HospRank top3[3]; int hcount = 0;
    hcount = recommend_hospitals(&g_hosp_graph, dists,
                                  need_icu, need_bb, 1, top3);

    /* ── serialise all results ───────────────────────────────── */
    char sos_json[512];
    sos_result_json(&result, sos_json, 512);

    char hosp_json[4096];
    hospitals_json(&g_hosp_graph, top3, hcount, dists, hosp_json, 4096);

    char qjson[2048];
    sosq_json(&g_sos_q, qjson, 2048);

    send_header(NULL);
    printf("{\"ok\":true,"
           "%s,"          /* sos_result */
           "%s,"          /* hospitals  */
           "%s,"          /* sos_queue  */
           "\"sos_id\":%d,"
           "\"patient_name\":\"%s\"}",
           sos_json, hosp_json, qjson, sos_id, pname);
}

/* ================================================================
   ACTION: get_hospitals
   DS Used:
     Feature 2 — Dijkstra's Algorithm on hospital graph
     Feature 5 — Greedy multi-criteria ranking
   Input POST params:
     need_icu, need_blood_bank, need_maternity (0|1)
================================================================ */
static void do_get_hospitals(void) {
    int need_icu  = atoi(form_get("need_icu"));
    int need_bb   = atoi(form_get("need_blood_bank"));
    int need_mat  = atoi(form_get("need_maternity"));
    if (!need_mat) need_mat = 1; /* always want maternity */

    /* ── Feature 2 — build graph + run Dijkstra ─────────────── */
    build_hospital_graph(&g_hosp_graph);
    float dists[HOSP_MAX];
    dijkstra_from_patient(&g_hosp_graph, dists);

    /* ── Feature 5 — multi-criteria greedy ranking ───────────── */
    HospRank top3[3];
    int count = recommend_hospitals(&g_hosp_graph, dists,
                                     need_icu, need_bb, need_mat, top3);

    char hosp_json[4096];
    hospitals_json(&g_hosp_graph, top3, count, dists, hosp_json, 4096);

    send_header(NULL);
    printf("{\"ok\":true,%s}", hosp_json);
}

/* ================================================================
   ACTION: get_preg_status
   DS Used:
     Feature 4 — Pregnancy lifecycle state machine O(1)
================================================================ */
static void do_get_preg_status(MYSQL *conn, Session *s) {
    int pid = s->ref_id;

    char q[256];
    snprintf(q, 256,
        "SELECT pregnancy_week, is_delivered "
        "FROM patients WHERE patient_id=%d", pid);

    int week = 0, is_delivered = 0;
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
        if (row) {
            week         = atoi(row[0]);
            is_delivered = row[1] ? atoi(row[1]) : 0;
        }
        if (r) mysql_free_result(r);
    }

    /* ── Feature 4 — evaluate state O(1) ────────────────────── */
    PregnancyStatus ps = evaluate_pregnancy_state(pid, week, is_delivered);

    /* ── auto-update DB if OVERDUE — flag for doctor attention ── */
    if (ps.flag_overdue) {
        snprintf(q, 256,
            "INSERT INTO alerts "
            "(patient_id,alert_message,alert_type,target_role) "
            "VALUES (%d,'Pregnancy overdue (>42 weeks). "
            "Immediate obstetric review required.','critical','both') "
            "ON DUPLICATE KEY UPDATE status='unread'", pid);
        /* only insert once per day */
        char check_q[256];
        snprintf(check_q, 256,
            "SELECT COUNT(*) FROM alerts WHERE patient_id=%d "
            "AND alert_type='critical' AND DATE(alert_date)=CURDATE()", pid);
        if (!mysql_query(conn, check_q)) {
            MYSQL_RES *r = mysql_store_result(conn);
            MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
            int already = row ? atoi(row[0]) : 0;
            if (r) mysql_free_result(r);
            if (!already) mysql_query(conn, q);
        }
    }

    char ps_json[512];
    pregnancy_status_json(&ps, ps_json, 512);

    send_header(NULL);
    printf("{\"ok\":true,%s}", ps_json);
}

/* ================================================================
   ACTION: get_sos_queue  (doctor only)
   DS Used:
     Feature 3 — drain SOS Priority Queue for doctor dashboard
     Highest-risk patients displayed first
================================================================ */
static void do_get_sos_queue(MYSQL *conn, Session *s) {
    int did = s->ref_id;

    sosq_init(&g_sos_q);

    /* load active SOS requests for this doctor's patients */
    char q[512];
    snprintf(q, 512,
        "SELECT sr.sos_id,sr.patient_id,sr.patient_name,"
        "sr.risk_score,sr.risk_level,sr.symptoms_summary,"
        "sr.submitted_at,sr.notified "
        "FROM sos_requests sr "
        "JOIN doctor_patient_assignments dpa "
        "ON sr.patient_id=dpa.patient_id "
        "WHERE dpa.doctor_id=%d AND sr.status='active' "
        "ORDER BY sr.submitted_at DESC LIMIT 30", did);

    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW row;
        while ((row = mysql_fetch_row(r))) {
            SOSRequest req;
            memset(&req, 0, sizeof(req));
            req.patient_id  = atoi(row[1]);
            req.risk_score  = atoi(row[3]);
            req.doctor_id   = did;
            req.notified    = atoi(row[7]);
            strncpy(req.patient_name,     row[2], STR_MAX-1);
            strncpy(req.risk_level,       row[4], 11);
            strncpy(req.symptoms_summary, row[5], 255);
            strncpy(req.submitted_at,     row[6], 23);
            /* insert into priority queue — max-heap orders by risk_score */
            sosq_insert(&g_sos_q, &req);
        }
        mysql_free_result(r);
    }

    char qjson[4096];
    sosq_json(&g_sos_q, qjson, 4096);

    send_header(NULL);
    printf("{\"ok\":true,%s,\"count\":%d}", qjson, g_sos_q.size);
}

/* ================================================================
   ACTION: mark_delivered  (doctor only)
   DS Used:
     Feature 4 — transition to DELIVERED state, archive record
================================================================ */
static void do_mark_delivered(MYSQL *conn, Session *s) {
    if (strcmp(s->role, "doctor") != 0) {
        json_fail("Only doctors can mark deliveries"); return;
    }
    int pid = atoi(form_get("patient_id"));
    if (!pid) { json_fail("Patient ID required"); return; }

    /* ── Feature 4 — transition to DELIVERED state ───────────── */
    PregnancyStatus ps = evaluate_pregnancy_state(pid, 40, 1);

    /* Update DB — set is_delivered flag, archive pregnancy data */
    char q[512];
    snprintf(q, 512,
        "UPDATE patients SET "
        "is_delivered=1, pregnancy_week=0, lmp_date=NULL "
        "WHERE patient_id=%d", pid);
    int ok = (mysql_query(conn, q) == 0);

    if (ok) {
        /* archive: insert into pregnancy_archive if table exists */
        snprintf(q, 512,
            "INSERT IGNORE INTO pregnancy_archive "
            "(patient_id,delivery_date,delivered_by) "
            "VALUES (%d,NOW(),%d)",
            pid, s->ref_id);
        mysql_query(conn, q); /* ok if table doesn't exist */

        /* send congratulations notification */
        nq_init(&g_notif_q);
        nq_enqueue(&g_notif_q, pid, s->ref_id,
            "Your delivery has been recorded. "
            "Congratulations! Please attend post-natal check-ups.",
            "info", "patient");
        flush_notif_queue(conn, &g_notif_q);

        char ps_json[512];
        pregnancy_status_json(&ps, ps_json, 512);

        send_header(NULL);
        printf("{\"ok\":true,\"message\":\"Pregnancy marked as delivered.\","
               "%s}", ps_json);
    } else {
        json_fail("Could not update patient record");
    }
}

/* ================================================================
   ACTION: dismiss_sos  (doctor only)
   Mark an SOS request as resolved
================================================================ */
static void do_dismiss_sos(MYSQL *conn, Session *s) {
    if (strcmp(s->role, "doctor") != 0) {
        json_fail("Only doctors can dismiss SOS"); return;
    }
    int sos_id = atoi(form_get("sos_id"));
    if (!sos_id) { json_fail("SOS ID required"); return; }

    char q[256];
    snprintf(q, 256,
        "UPDATE sos_requests SET status='resolved' "
        "WHERE sos_id=%d", sos_id);
    int ok = (mysql_query(conn, q) == 0) &&
             (mysql_affected_rows(conn) > 0);
    ok ? json_ok(NULL) : json_fail("Could not dismiss SOS");
}

/* ================================================================
   MAIN
================================================================ */
int main(void) {
    form_parse();
    const char *action = form_get("action");
    if (!action[0]) action = "get_symptoms";

    /* get_symptoms and get_hospitals don't need auth */
    if (strcmp(action, "get_symptoms") == 0) {
        do_get_symptoms();
        return 0;
    }
    if (strcmp(action, "get_hospitals") == 0) {
        do_get_hospitals();
        return 0;
    }

    /* all other actions need a valid session */
    MYSQL   *conn = db_connect();
    Session  s    = get_session(conn);
    if (!s.valid) {
        json_fail("Unauthorized"); mysql_close(conn); return 0;
    }

    if      (strcmp(action, "evaluate_sos")    == 0) do_evaluate_sos(conn, &s);
    else if (strcmp(action, "get_preg_status") == 0) do_get_preg_status(conn, &s);
    else if (strcmp(action, "get_sos_queue")   == 0) do_get_sos_queue(conn, &s);
    else if (strcmp(action, "mark_delivered")  == 0) do_mark_delivered(conn, &s);
    else if (strcmp(action, "dismiss_sos")     == 0) do_dismiss_sos(conn, &s);
    else json_fail("Unknown action");

    mysql_close(conn);
    return 0;
}