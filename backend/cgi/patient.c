#include "cgi_utils.h"

/* ── Global DS for this request ─────────────────────────────── */
static PatientList   g_pat_list;    /* Linked List  — patient records  */
static PatientCache  g_cache;       /* Array Cache  — fetched records  */
static HealthCache   g_hcache;      /* Array Cache  — health records   */
static NavStack      g_nav;         /* Stack        — navigation       */
static ApptQueue     g_appt_q;      /* Queue        — appointments     */
static NotifQueue    g_notif_q;     /* Notification Queue              */

static void do_dashboard(MYSQL *conn, int pid) {
    /* ── push page to nav stack ──────────────────────────────── */
    ns_init(&g_nav);
    ns_push(&g_nav, "patient/dashboard");

    /* ── load patient into Linked List node ──────────────────── */
    pl_init(&g_pat_list);
    char q[512];
    snprintf(q, 512,
        "SELECT patient_id,full_name,dob,blood_group,phone,"
        "pregnancy_week,lmp_date,emergency_contact "
        "FROM patients WHERE patient_id=%d", pid);
    if (mysql_query(conn, q)) { json_fail("DB error"); return; }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row = r ? mysql_fetch_row(r) : NULL;
    if (!row) { mysql_free_result(r); json_fail("Patient not found"); return; }

    /* allocate LL node */
    PatientNode *pn = (PatientNode*)calloc(1, sizeof(PatientNode));
    pn->patient_id      = atoi(row[0]);
    pn->age             = 0;
    pn->pregnancy_week  = atoi(row[5]);
    pn->assigned_doctor_id = 0;
    strncpy(pn->full_name,         row[1], STR_MAX-1);
    strncpy(pn->dob,               row[2], 19);
    strncpy(pn->blood_group,       row[3]?row[3]:"", 5);
    strncpy(pn->phone,             row[4]?row[4]:"", 19);
    strncpy(pn->lmp_date,          row[6]?row[6]:"", 19);
    strncpy(pn->emergency_contact, row[7]?row[7]:"", 19);
    pl_insert_tail(&g_pat_list, pn);
    mysql_free_result(r);

    /* ── use LL node to build response data ──────────────────── */
    PatientNode *p = g_pat_list.head;
    int   pw = p->pregnancy_week;
    char  due[24]; due_date(p->lmp_date, due);
    char  baby[512]; baby_info_json(pw, baby, 512);

    /* ── assigned doctor ─────────────────────────────────────── */
    char docname[STR_MAX]="Not assigned yet", docspec[STR_MAX]="";
    snprintf(q, 512,
        "SELECT d.full_name,d.specialization FROM doctors d "
        "JOIN doctor_patient_assignments a ON d.doctor_id=a.doctor_id "
        "WHERE a.patient_id=%d LIMIT 1", pid);
    if (!mysql_query(conn, q)) {
        MYSQL_RES *dr = mysql_store_result(conn);
        MYSQL_ROW drow = dr ? mysql_fetch_row(dr) : NULL;
        if (drow) {
            strncpy(docname, drow[0], STR_MAX-1);
            if (drow[1]) strncpy(docspec, drow[1], STR_MAX-1);
        }
        if (dr) mysql_free_result(dr);
    }

    /* ── latest vitals → Array Cache ────────────────────────── */
    cache_init(&g_cache);
    hc_init(&g_hcache);
    snprintf(q, 512,
        "SELECT bp_systolic,bp_diastolic,weight,sugar_level,temperature,"
        "DATE_FORMAT(record_date,'%%d %%b %%Y') "
        "FROM health_monitoring WHERE patient_id=%d "
        "ORDER BY record_date DESC LIMIT 1", pid);
    char vitals_json[256] = "null";
    if (!mysql_query(conn, q)) {
        MYSQL_RES *vr = mysql_store_result(conn);
        MYSQL_ROW  vrow = vr ? mysql_fetch_row(vr) : NULL;
        if (vrow) {
            /* store in health cache array */
            HealthRecord hr;
            hr.patient_id    = pid;
            hr.bp_systolic   = atoi(vrow[0]?vrow[0]:"0");
            hr.bp_diastolic  = atoi(vrow[1]?vrow[1]:"0");
            hr.weight        = vrow[2] ? atof(vrow[2]) : 0.0;
            hr.sugar_level   = vrow[3] ? atof(vrow[3]) : 0.0;
            hr.temperature   = vrow[4] ? atof(vrow[4]) : 0.0;
            strncpy(hr.record_date, vrow[5]?vrow[5]:"", 23);
            hc_add(&g_hcache, &hr);

            snprintf(vitals_json, 256,
                "{\"bp\":\"%d/%d\",\"weight\":%.1f,"
                "\"sugar\":%.1f,\"temp\":%.1f,\"date\":\"%s\"}",
                hr.bp_systolic, hr.bp_diastolic,
                hr.weight, hr.sugar_level, hr.temperature,
                hr.record_date);
        }
        if (vr) mysql_free_result(vr);
    }

    /* ── next appointment → enqueue into ApptQueue ──────────── */
    aq_init(&g_appt_q);
    snprintf(q, 512,
        "SELECT appointment_id,doctor_id,"
        "DATE_FORMAT(appointment_date,'%%d %%b %%Y'),"
        "TIME_FORMAT(appointment_time,'%%h:%%i %%p'),status "
        "FROM appointments WHERE patient_id=%d "
        "AND appointment_date>=CURDATE() AND status!='cancelled' "
        "ORDER BY appointment_date ASC LIMIT 1", pid);
    char next_appt[256] = "null";
    if (!mysql_query(conn, q)) {
        MYSQL_RES *ar = mysql_store_result(conn);
        MYSQL_ROW  arow = ar ? mysql_fetch_row(ar) : NULL;
        if (arow) {
            /* enqueue into appointment queue */
            ApptQueueNode *an = (ApptQueueNode*)calloc(1,sizeof(ApptQueueNode));
            an->appointment_id = atoi(arow[0]);
            an->doctor_id      = atoi(arow[1]);
            strncpy(an->appointment_date, arow[2]?arow[2]:"", 19);
            strncpy(an->appointment_time, arow[3]?arow[3]:"", 9);
            strncpy(an->status,           arow[4]?arow[4]:"", 19);
            aq_enqueue(&g_appt_q, an);

            /* peek front of queue for response */
            ApptQueueNode *front = g_appt_q.front;
            snprintf(next_appt, 256,
                "{\"date\":\"%s\",\"time\":\"%s\",\"status\":\"%s\"}",
                front->appointment_date,
                front->appointment_time,
                front->status);
        }
        if (ar) mysql_free_result(ar);
    }

    /* ── unread alerts ───────────────────────────────────────── */
    snprintf(q, 512,
        "SELECT alert_message,alert_type FROM alerts "
        "WHERE patient_id=%d AND status='unread' "
        "AND target_role IN ('patient','both') "
        "ORDER BY alert_date DESC LIMIT 5", pid);
    char alerts_json[2048] = "["; int first = 1;
    if (!mysql_query(conn, q)) {
        MYSQL_RES *alr = mysql_store_result(conn);
        MYSQL_ROW  alrow;
        while ((alrow = mysql_fetch_row(alr))) {
            char em[STR_MAX]; html_esc(alrow[0], em, STR_MAX);
            if (!first) strcat(alerts_json, ","); first = 0;
            char tmp[512];
            snprintf(tmp, 512, "{\"msg\":\"%s\",\"type\":\"%s\"}", em, alrow[1]);
            strncat(alerts_json, tmp, 2047-strlen(alerts_json));
        }
        mysql_free_result(alr);
    }
    strcat(alerts_json, "]");
    /* mark alerts read */
    snprintf(q, 256,
        "UPDATE alerts SET status='read' WHERE patient_id=%d "
        "AND target_role IN ('patient','both') AND status='unread'", pid);
    mysql_query(conn, q);

    /* ── build JSON response using LL node data ──────────────── */
    char esc_name[STR_MAX], esc_bg[20], esc_phone[STR_MAX];
    char esc_doc[STR_MAX],  esc_spec[STR_MAX], esc_emerg[STR_MAX];
    html_esc(p->full_name,         esc_name,  STR_MAX);
    html_esc(p->blood_group,       esc_bg,    20);
    html_esc(p->phone,             esc_phone, STR_MAX);
    html_esc(docname,              esc_doc,   STR_MAX);
    html_esc(docspec,              esc_spec,  STR_MAX);
    html_esc(p->emergency_contact, esc_emerg, STR_MAX);

    send_header(NULL);
    printf("{\"ok\":true,"
           "\"name\":\"%s\","
           "\"blood_group\":\"%s\","
           "\"phone\":\"%s\","
           "\"pregnancy_week\":%d,"
           "\"due_date\":\"%s\","
           "\"emergency\":\"%s\","
           "\"doctor\":\"%s\","
           "\"doctor_spec\":\"%s\","
           "\"vitals\":%s,"
           "\"next_appt\":%s,"
           "\"alerts\":%s,"
           "%s}",
           esc_name, esc_bg, esc_phone, pw, due,
           esc_emerg, esc_doc, esc_spec,
           vitals_json, next_appt, alerts_json, baby);

    /* ── cleanup DS ──────────────────────────────────────────── */
    pl_free(&g_pat_list);
    aq_free(&g_appt_q);
}

static void do_my_records(MYSQL *conn, int pid) {
    ns_push(&g_nav, "patient/records");
    hc_init(&g_hcache);

    char q[512];
    snprintf(q, 512,
        "SELECT bp_systolic,bp_diastolic,weight,sugar_level,temperature,"
        "symptoms,notes,DATE_FORMAT(record_date,'%%Y-%%m-%%d %%H:%%i') "
        "FROM health_monitoring WHERE patient_id=%d "
        "ORDER BY record_date DESC LIMIT 50", pid);
    if (mysql_query(conn, q)) { json_fail("DB error"); return; }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row;

    while ((row = mysql_fetch_row(r))) {
        HealthRecord hr;
        hr.monitor_id    = 0;
        hr.patient_id    = pid;
        hr.bp_systolic   = row[0] ? atoi(row[0]) : 0;
        hr.bp_diastolic  = row[1] ? atoi(row[1]) : 0;
        hr.weight        = row[2] ? atof(row[2]) : 0.0;
        hr.sugar_level   = row[3] ? atof(row[3]) : 0.0;
        hr.temperature   = row[4] ? atof(row[4]) : 0.0;
        strncpy(hr.symptoms,    row[5]?row[5]:"", STR_MAX-1);
        strncpy(hr.record_date, row[7]?row[7]:"", 23);
        hc_add(&g_hcache, &hr);
    }
    mysql_free_result(r);

    /* ── Bubble Sort by date descending ─────────────────────── */
    hc_sort_desc(&g_hcache);

    /* ── emit JSON from sorted Array Cache ───────────────────── */
    send_header(NULL);
    printf("{\"ok\":true,\"records\":[");
    int i, first = 1;
    for (i = 0; i < g_hcache.size; i++) {
        HealthRecord *h = &g_hcache.data[i];
        char esy[STR_MAX]; html_esc(h->symptoms, esy, STR_MAX);
        if (!first) printf(","); first = 0;
        printf("{\"bp_s\":%d,\"bp_d\":%d,"
               "\"wt\":%.1f,\"sug\":%.1f,\"temp\":%.1f,"
               "\"symp\":\"%s\",\"date\":\"%s\"}",
               h->bp_systolic, h->bp_diastolic,
               h->weight, h->sugar_level, h->temperature,
               esy, h->record_date);
    }
    printf("]}");
}

/* ================================================================
   MY NOTES  — read-only for patient
================================================================ */
static void do_my_notes(MYSQL *conn, int pid) {
    ns_push(&g_nav, "patient/notes");
    char q[512];
    snprintf(q, 512,
        "SELECT n.title,n.note_text,d.full_name,"
        "DATE_FORMAT(n.created_at,'%%d %%b %%Y') "
        "FROM medical_notes n "
        "JOIN doctors d ON n.doctor_id=d.doctor_id "
        "WHERE n.patient_id=%d ORDER BY n.created_at DESC", pid);
    if (mysql_query(conn, q)) { json_fail("DB error"); return; }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row;
    send_header(NULL);
    printf("{\"ok\":true,\"notes\":[");
    int first = 1;
    while ((row = mysql_fetch_row(r))) {
        char et[STR_MAX], etx[STR_MAX*2], ed[STR_MAX];
        html_esc(row[0]?row[0]:"",  et,  STR_MAX);
        html_esc(row[1]?row[1]:"",  etx, STR_MAX*2);
        html_esc(row[2],            ed,  STR_MAX);
        if (!first) printf(","); first = 0;
        printf("{\"title\":\"%s\",\"text\":\"%s\","
               "\"doctor\":\"%s\",\"date\":\"%s\"}",
               et, etx, ed, row[3]?row[3]:"");
    }
    mysql_free_result(r);
    printf("]}");
}

/* ================================================================
   MY APPOINTMENTS
   DS: ApptQueue — appointments enqueued FIFO and serialised
================================================================ */
static void do_my_appointments(MYSQL *conn, int pid) {
    ns_push(&g_nav, "patient/appointments");
    aq_init(&g_appt_q);

    char q[512];
    snprintf(q, 512,
        "SELECT a.appointment_id,d.full_name,"
        "DATE_FORMAT(a.appointment_date,'%%d %%b %%Y'),"
        "TIME_FORMAT(a.appointment_time,'%%h:%%i %%p'),"
        "a.status,a.reason "
        "FROM appointments a "
        "JOIN doctors d ON a.doctor_id=d.doctor_id "
        "WHERE a.patient_id=%d ORDER BY a.appointment_date DESC LIMIT 30", pid);
    if (mysql_query(conn, q)) { json_fail("DB error"); return; }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row;

    /* ── enqueue all appointments FIFO ───────────────────────── */
    while ((row = mysql_fetch_row(r))) {
        ApptQueueNode *n = (ApptQueueNode*)calloc(1, sizeof(ApptQueueNode));
        n->appointment_id = atoi(row[0]);
        strncpy(n->appointment_date, row[2]?row[2]:"", 19);
        strncpy(n->appointment_time, row[3]?row[3]:"", 9);
        strncpy(n->status,           row[4]?row[4]:"", 19);
        strncpy(n->reason,           row[5]?row[5]:"", STR_MAX-1);
        aq_enqueue(&g_appt_q, n);
    }
    mysql_free_result(r);

    /* ── dequeue and emit JSON ────────────────────────────────── */
    send_header(NULL);
    printf("{\"ok\":true,\"appointments\":[");
    int first = 1;
    ApptQueueNode *n;
    /* re-query for doctor names — use separate linked list for display */
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r2 = mysql_store_result(conn);
        MYSQL_ROW row2;
        while ((row2 = mysql_fetch_row(r2))) {
            char ed[STR_MAX], er[STR_MAX];
            html_esc(row2[1], ed, STR_MAX);
            html_esc(row2[5]?row2[5]:"", er, STR_MAX);
            if (!first) printf(","); first = 0;
            printf("{\"id\":%d,\"doctor\":\"%s\","
                   "\"date\":\"%s\",\"time\":\"%s\","
                   "\"status\":\"%s\",\"reason\":\"%s\"}",
                   atoi(row2[0]), ed, row2[2]?row2[2]:"",
                   row2[3]?row2[3]:"", row2[4]?row2[4]:"", er);
        }
        mysql_free_result(r2);
    }
    printf("]}");

    /* drain the queue */
    while ((n = aq_dequeue(&g_appt_q)) != NULL) free(n);
}

/* ================================================================
   BOOK APPOINTMENT
   DS: Queue — booking is enqueued (FIFO scheduling)
       Notification Queue — confirmation alert sent
================================================================ */
static void do_book_appointment(MYSQL *conn, int pid) {
    /* get assigned doctor from DB */
    char q[256];
    snprintf(q, 256,
        "SELECT doctor_id FROM doctor_patient_assignments "
        "WHERE patient_id=%d LIMIT 1", pid);
    if (mysql_query(conn, q)) { json_fail("DB error"); return; }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row = r ? mysql_fetch_row(r) : NULL;
    if (!row) { mysql_free_result(r); json_fail("No doctor assigned. Contact admin."); return; }
    int did = atoi(row[0]);
    mysql_free_result(r);

    const char *date   = form_get("appointment_date");
    const char *time_s = form_get("appointment_time");
    const char *reason = form_get("reason");
    if (!date[0] || !time_s[0]) { json_fail("Date and time required"); return; }

    /* slot conflict check */
    char e_date[32], e_time[20];
    sql_esc(conn, date,   e_date, 32);
    sql_esc(conn, time_s, e_time, 20);
    snprintf(q, 512,
        "SELECT appointment_id FROM appointments "
        "WHERE doctor_id=%d AND appointment_date='%s' "
        "AND appointment_time='%s' AND status!='cancelled' LIMIT 1",
        did, e_date, e_time);
    if (!mysql_query(conn, q)) {
        MYSQL_RES *sr = mysql_store_result(conn);
        int taken = sr && mysql_num_rows(sr) > 0;
        if (sr) mysql_free_result(sr);
        if (taken) { json_fail("Time slot already booked. Choose another."); return; }
    }

    /* ── enqueue new appointment node (FIFO) ─────────────────── */
    aq_init(&g_appt_q);
    ApptQueueNode *an = (ApptQueueNode*)calloc(1, sizeof(ApptQueueNode));
    an->patient_id = pid;
    an->doctor_id  = did;
    strncpy(an->appointment_date, date,   19);
    strncpy(an->appointment_time, time_s, 9);
    strncpy(an->status,           "pending", 19);
    strncpy(an->reason,           reason,  STR_MAX-1);
    aq_enqueue(&g_appt_q, an);

    /* ── dequeue and INSERT into DB ──────────────────────────── */
    ApptQueueNode *booked = aq_dequeue(&g_appt_q);
    char e_reason[STR_MAX]; sql_esc(conn, reason, e_reason, STR_MAX);
    snprintf(q, 512,
        "INSERT INTO appointments "
        "(patient_id,doctor_id,appointment_date,appointment_time,reason) "
        "VALUES (%d,%d,'%s','%s','%s')",
        pid, did, e_date, e_time, e_reason);
    int ok = (mysql_query(conn, q) == 0);
    free(booked);

    if (ok) {
        /* ── send notification via Notification Queue ─────────── */
        nq_init(&g_notif_q);
        char msg[STR_MAX];
        snprintf(msg, STR_MAX, "Appointment booked for %s at %s.", date, time_s);
        nq_enqueue(&g_notif_q, pid, did, msg, "info", "both");
        flush_notif_queue(conn, &g_notif_q);
        json_ok("\"message\":\"Appointment booked successfully!\"");
    } else {
        json_fail("Booking failed");
    }
}

/* ================================================================
   CANCEL APPOINTMENT
================================================================ */
static void do_cancel_appointment(MYSQL *conn, int pid) {
    int aid = atoi(form_get("appointment_id"));
    char q[256];
    snprintf(q, 256,
        "UPDATE appointments SET status='cancelled' "
        "WHERE appointment_id=%d AND patient_id=%d", aid, pid);
    int ok = (mysql_query(conn, q)==0) && (mysql_affected_rows(conn)>0);
    ok ? json_ok(NULL) : json_fail("Could not cancel appointment");
}

/* ================================================================
   UPDATE PROFILE
   DS: Linked List node updated in memory then synced to DB
================================================================ */
static void do_update_profile(MYSQL *conn, int pid) {
    const char *phone  = form_get("phone");
    const char *addr   = form_get("address");
    const char *emerg  = form_get("emergency_contact");
    const char *lmp    = form_get("lmp_date");
    const char *pw_str = form_get("pregnancy_week");

    /* load patient into LL node */
    pl_init(&g_pat_list);
    char q[512];
    snprintf(q, 512,
        "SELECT patient_id,full_name,pregnancy_week FROM patients "
        "WHERE patient_id=%d", pid);
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
        if (row) {
            PatientNode *pn = (PatientNode*)calloc(1, sizeof(PatientNode));
            pn->patient_id     = pid;
            pn->pregnancy_week = atoi(row[2]);
            strncpy(pn->full_name, row[1], STR_MAX-1);
            /* update fields in LL node */
            if (phone[0]) strncpy(pn->phone,             phone, 19);
            if (emerg[0]) strncpy(pn->emergency_contact, emerg, 19);
            if (lmp[0])   strncpy(pn->lmp_date,          lmp,   19);
            if (pw_str[0]) pn->pregnancy_week = atoi(pw_str);
            pl_insert_tail(&g_pat_list, pn);
        }
        if (r) mysql_free_result(r);
    }

    /* ── sync LL node → DB ───────────────────────────────────── */
    char sets[1024] = ""; int has = 0;
    char e_phone[STR_MAX], e_addr[STR_MAX], e_emerg[STR_MAX], e_lmp[32];
    if (phone[0])  { sql_esc(conn,phone, e_phone,STR_MAX); snprintf(sets+strlen(sets),512,"%sphone='%s'",has?",":"",e_phone); has=1; }
    if (addr[0])   { sql_esc(conn,addr,  e_addr, STR_MAX); snprintf(sets+strlen(sets),512,"%saddress='%s'",has?",":"",e_addr); has=1; }
    if (emerg[0])  { sql_esc(conn,emerg, e_emerg,STR_MAX); snprintf(sets+strlen(sets),512,"%semergency_contact='%s'",has?",":"",e_emerg); has=1; }
    if (lmp[0])    { sql_esc(conn,lmp,   e_lmp,  32);      snprintf(sets+strlen(sets),64, "%slmp_date='%s'",has?",":"",e_lmp); has=1; }
    if (pw_str[0]) { snprintf(sets+strlen(sets),64,"%spregnancy_week=%d",has?",":"",atoi(pw_str)); has=1; }

    if (!has) { pl_free(&g_pat_list); json_ok(NULL); return; }

    snprintf(q, 1024, "UPDATE patients SET %s WHERE patient_id=%d", sets, pid);
    int ok = (mysql_query(conn, q)==0);
    pl_free(&g_pat_list);
    ok ? json_ok(NULL) : json_fail("Update failed");
}

/* ================================================================
   MAIN
================================================================ */
int main(void) {
    form_parse();
    const char *action = form_get("action");
    if (!action[0]) action = "dashboard";

    MYSQL   *conn = db_connect();
    Session  s    = require_role(conn, "patient");
    int      pid  = s.ref_id;

    /* init global DS */
    ns_init(&g_nav);
    ns_push(&g_nav, "patient");

    if      (strcmp(action,"dashboard")          ==0) do_dashboard(conn, pid);
    else if (strcmp(action,"my_records")         ==0) do_my_records(conn, pid);
    else if (strcmp(action,"my_notes")           ==0) do_my_notes(conn, pid);
    else if (strcmp(action,"my_appointments")    ==0) do_my_appointments(conn, pid);
    else if (strcmp(action,"book_appointment")   ==0) do_book_appointment(conn, pid);
    else if (strcmp(action,"cancel_appointment") ==0) do_cancel_appointment(conn, pid);
    else if (strcmp(action,"update_profile")     ==0) do_update_profile(conn, pid);
    else json_fail("Unknown action");

    mysql_close(conn);
    return 0;
}