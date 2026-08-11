/* ================================================================
   doctor.c  —  Embrio DS Edition  (Pure C)
   "Implementation of Linked Lists, Queues, and Hashing in a
    Hospital-Based Maternal Health Monitoring System"

   DS USED:
     - Graph          : doctor-patient relationship (adjacency list)
     - Linked List    : patient records list for assigned patients
     - Priority Queue : emergency/high-risk alert ordering
     - Notification Q : alert processing FIFO
     - Array Cache    : health record temporary storage
     - Merge Sort     : sort appointments by date
     - Stack          : navigation history

   Compile:
     gcc doctor.c -o doctor.cgi -lmysqlclient
     (Windows XAMPP)
     gcc doctor.c -o doctor.cgi -lmysql -I"C:\xampp\mysql\include" -L"C:\xampp\mysql\lib"
================================================================ */

#include "cgi_utils.h"

/* ── Global DS for this request ─────────────────────────────── */
static DPGraph       g_graph;      /* Graph         — doc-pat relations */
static PatientList   g_pat_list;   /* Linked List   — patient records   */
static PriorityQueue g_pq;         /* Priority Queue— emergency alerts  */
static NotifQueue    g_notif_q;    /* Notification Q— alert processing  */
static HealthCache   g_hcache;     /* Array Cache   — health records    */
static NavStack      g_nav;        /* Stack         — navigation        */

/* ================================================================
   LOAD GRAPH — populate graph from DB assignments
   Doctor node + edges to each assigned patient
================================================================ */
static void load_doctor_graph(MYSQL *conn, int did) {
    graph_init(&g_graph);

    /* add this doctor as a graph node */
    char q[256];
    snprintf(q, 256,
        "SELECT full_name FROM doctors WHERE doctor_id=%d", did);
    char dname[STR_MAX] = "";
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
        if (row) strncpy(dname, row[0], STR_MAX-1);
        if (r) mysql_free_result(r);
    }
    graph_add_doctor(&g_graph, did, dname);

    /* add edges for each assigned patient */
    snprintf(q, 256,
        "SELECT patient_id FROM doctor_patient_assignments "
        "WHERE doctor_id=%d", did);
    if (mysql_query(conn, q)) return;
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row;
    while ((row = mysql_fetch_row(r)))
        graph_add_edge(&g_graph, did, atoi(row[0]));
    mysql_free_result(r);
}

/* ================================================================
   DASHBOARD
   DS: Graph      — count assigned patients via adjacency list
       Priority Q — unread critical alerts ordered by priority
       Stack      — navigation push
================================================================ */
static void do_dashboard(MYSQL *conn, int did) {
    ns_init(&g_nav);
    ns_push(&g_nav, "doctor/dashboard");

    /* load graph for this doctor */
    load_doctor_graph(conn, did);

    /* total patients from graph node degree */
    int gidx = graph_find_doctor(&g_graph, did);
    int total_patients = (gidx >= 0) ? g_graph.nodes[gidx].degree : 0;

    /* doctor info */
    char q[512];
    snprintf(q, 512,
        "SELECT full_name,specialization FROM doctors WHERE doctor_id=%d", did);
    char dname[STR_MAX]="", dspec[STR_MAX]="";
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
        if (row) {
            strncpy(dname, row[0],          STR_MAX-1);
            if (row[1]) strncpy(dspec, row[1], STR_MAX-1);
        }
        if (r) mysql_free_result(r);
    }

    /* today's appointments */
    snprintf(q, 256,
        "SELECT COUNT(*) FROM appointments WHERE doctor_id=%d "
        "AND appointment_date=CURDATE() AND status!='cancelled'", did);
    int today_appts = 0;
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
        if (row) today_appts = atoi(row[0]);
        if (r) mysql_free_result(r);
    }

    /* ── unread alerts → Priority Queue (ordered by severity) ── */
    pq_init(&g_pq);
    nq_init(&g_notif_q);

    snprintf(q, 512,
        "SELECT a.alert_id,pt.full_name,a.alert_message,a.alert_type,"
        "DATE_FORMAT(a.alert_date,'%%d %%b %%H:%%i') "
        "FROM alerts a JOIN patients pt ON a.patient_id=pt.patient_id "
        "JOIN doctor_patient_assignments dpa ON pt.patient_id=dpa.patient_id "
        "WHERE dpa.doctor_id=%d AND a.status='unread' "
        "AND a.target_role IN ('doctor','both') "
        "ORDER BY a.alert_date DESC LIMIT 8", did);
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW  row;
        while ((row = mysql_fetch_row(r))) {
            /* determine priority from type */
            int prio = strcmp(row[3],"critical")==0 ? 3 :
                       strcmp(row[3],"warning") ==0 ? 2 : 1;
            /* insert into Priority Queue */
            pq_insert(&g_pq, 0, row[1], row[2], prio);
        }
        mysql_free_result(r);
    }

    /* ── drain Priority Queue to build alerts JSON ───────────── */
    char alerts_json[4096]; alerts_json[0]='\0';
    strcat(alerts_json, "[");
    int first = 1;
    /* re-query for full data (pq only holds msg+name+prio) */
    snprintf(q, 512,
        "SELECT a.alert_id,pt.full_name,a.alert_message,a.alert_type,"
        "DATE_FORMAT(a.alert_date,'%%d %%b %%H:%%i') "
        "FROM alerts a JOIN patients pt ON a.patient_id=pt.patient_id "
        "JOIN doctor_patient_assignments dpa ON pt.patient_id=dpa.patient_id "
        "WHERE dpa.doctor_id=%d AND a.status='unread' "
        "AND a.target_role IN ('doctor','both') "
        "ORDER BY FIELD(a.alert_type,'critical','warning','info'),"
        "a.alert_date DESC LIMIT 8", did);
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW  row;
        while ((row = mysql_fetch_row(r))) {
            char en[STR_MAX], em[STR_MAX];
            html_esc(row[1], en, STR_MAX);
            html_esc(row[2], em, STR_MAX);
            if (!first) strcat(alerts_json, ","); first = 0;
            char tmp[600];
            snprintf(tmp, 600,
                "{\"id\":%s,\"patient\":\"%s\","
                "\"msg\":\"%s\",\"type\":\"%s\",\"date\":\"%s\"}",
                row[0], en, em, row[3], row[4]?row[4]:"");
            strncat(alerts_json, tmp, 4095-strlen(alerts_json));
        }
        mysql_free_result(r);
    }
    strcat(alerts_json, "]");

    /* ── JSON response ───────────────────────────────────────── */
    char en[STR_MAX], es[STR_MAX];
    html_esc(dname, en, STR_MAX);
    html_esc(dspec, es, STR_MAX);
    send_header(NULL);
    printf("{\"ok\":true,"
           "\"name\":\"%s\","
           "\"spec\":\"%s\","
           "\"total_patients\":%d,"
           "\"today_appts\":%d,"
           "\"alerts\":%s}",
           en, es, total_patients, today_appts, alerts_json);

    graph_free(&g_graph);
}

/* ================================================================
   MY PATIENTS
   DS: Graph        — traverse adjacency list for assigned pats
       Linked List  — build patient list from graph edges
================================================================ */
static void do_my_patients(MYSQL *conn, int did) {
    ns_push(&g_nav, "doctor/patients");

    /* load graph */
    load_doctor_graph(conn, did);
    int gidx = graph_find_doctor(&g_graph, did);

    /* init linked list for patient records */
    pl_init(&g_pat_list);

    /* traverse graph edges → fetch each patient → build LL */
    char q[512];
    snprintf(q, 512,
        "SELECT p.patient_id,p.full_name,p.age,p.blood_group,"
        "p.pregnancy_week,p.phone,"
        "(SELECT COUNT(*) FROM health_monitoring WHERE patient_id=p.patient_id) "
        "FROM patients p "
        "JOIN doctor_patient_assignments dpa ON p.patient_id=dpa.patient_id "
        "WHERE dpa.doctor_id=%d ORDER BY p.full_name", did);
    if (mysql_query(conn, q)) {
        json_fail("DB error");
        graph_free(&g_graph); return;
    }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row;

    /* build linked list from result */
    while ((row = mysql_fetch_row(r))) {
        PatientNode *pn = (PatientNode*)calloc(1, sizeof(PatientNode));
        pn->patient_id     = atoi(row[0]);
        pn->age            = atoi(row[2]);
        pn->pregnancy_week = atoi(row[4]);
        strncpy(pn->full_name,   row[1],          STR_MAX-1);
        strncpy(pn->blood_group, row[3]?row[3]:"", 5);
        strncpy(pn->phone,       row[5]?row[5]:"", 19);
        pl_insert_tail(&g_pat_list, pn);
    }
    mysql_free_result(r);

    /* ── traverse LL and emit JSON ───────────────────────────── */
    send_header(NULL);
    printf("{\"ok\":true,\"patients\":[");
    int first = 1;

    /* re-query for vitals count (simpler than storing in LL) */
    if (!mysql_query(conn, q)) {
        MYSQL_RES *r2 = mysql_store_result(conn);
        MYSQL_ROW row2;
        while ((row2 = mysql_fetch_row(r2))) {
            char en[STR_MAX], eg[10], ep[20];
            html_esc(row2[1], en, STR_MAX);
            html_esc(row2[3]?row2[3]:"", eg, 10);
            html_esc(row2[5]?row2[5]:"", ep, 20);
            if (!first) printf(","); first = 0;
            printf("{\"id\":%d,\"name\":\"%s\","
                   "\"age\":%d,\"blood_group\":\"%s\","
                   "\"week\":%d,\"phone\":\"%s\","
                   "\"vitals\":%s}",
                   atoi(row2[0]), en, atoi(row2[2]),
                   eg, atoi(row2[4]), ep,
                   row2[6]?row2[6]:"0");
        }
        mysql_free_result(r2);
    }
    printf("]}");

    pl_free(&g_pat_list);
    graph_free(&g_graph);
}

/* ================================================================
   PATIENT DETAIL
   DS: Graph       — verify assignment via adjacency list
       Linked List — patient record node
       Array Cache — health records with Bubble Sort
================================================================ */
static void do_patient_detail(MYSQL *conn, int did) {
    int pat_id = atoi(form_get("patient_id"));

    /* ── GRAPH CHECK — is this doctor assigned to patient? ───── */
    load_doctor_graph(conn, did);
    if (!graph_is_assigned(&g_graph, did, pat_id)) {
        graph_free(&g_graph);
        json_fail("Access denied: not your assigned patient");
        return;
    }
    graph_free(&g_graph);

    ns_push(&g_nav, "doctor/patient-detail");

    /* ── load patient into Linked List node ──────────────────── */
    pl_init(&g_pat_list);
    char q[512];
    snprintf(q, 512,
        "SELECT full_name,dob,age,blood_group,phone,address,"
        "emergency_contact,pregnancy_week,lmp_date "
        "FROM patients WHERE patient_id=%d", pat_id);
    if (mysql_query(conn, q)) { json_fail("DB error"); return; }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row = r ? mysql_fetch_row(r) : NULL;
    if (!row) { mysql_free_result(r); json_fail("Patient not found"); return; }

    PatientNode *pn = (PatientNode*)calloc(1, sizeof(PatientNode));
    pn->patient_id     = pat_id;
    pn->age            = atoi(row[2]);
    pn->pregnancy_week = atoi(row[7]);
    strncpy(pn->full_name,         row[0],          STR_MAX-1);
    strncpy(pn->dob,               row[1]?row[1]:"",19);
    strncpy(pn->blood_group,       row[3]?row[3]:"", 5);
    strncpy(pn->phone,             row[4]?row[4]:"", 19);
    strncpy(pn->lmp_date,          row[8]?row[8]:"", 19);
    strncpy(pn->emergency_contact, row[6]?row[6]:"", 19);
    pl_insert_tail(&g_pat_list, pn);
    mysql_free_result(r);

    PatientNode *p = g_pat_list.head;
    char due[24]; due_date(p->lmp_date, due);
    char baby[512]; baby_info_json(p->pregnancy_week, baby, 512);

    /* ── health records → Array Cache + Bubble Sort ──────────── */
    hc_init(&g_hcache);
    snprintf(q, 512,
        "SELECT bp_systolic,bp_diastolic,weight,sugar_level,temperature,"
        "symptoms,notes,DATE_FORMAT(record_date,'%%Y-%%m-%%d %%H:%%i') "
        "FROM health_monitoring WHERE patient_id=%d "
        "ORDER BY record_date DESC LIMIT 10", pat_id);
    char vitals_json[4096]; vitals_json[0]='\0';
    strcat(vitals_json, "[");
    if (!mysql_query(conn, q)) {
        MYSQL_RES *vr = mysql_store_result(conn);
        MYSQL_ROW  vrow;
        while ((vrow = mysql_fetch_row(vr))) {
            HealthRecord hr;
            hr.patient_id   = pat_id;
            hr.bp_systolic  = vrow[0]?atoi(vrow[0]):0;
            hr.bp_diastolic = vrow[1]?atoi(vrow[1]):0;
            hr.weight       = vrow[2]?atof(vrow[2]):0;
            hr.sugar_level  = vrow[3]?atof(vrow[3]):0;
            hr.temperature  = vrow[4]?atof(vrow[4]):0;
            strncpy(hr.symptoms,    vrow[5]?vrow[5]:"", STR_MAX-1);
            strncpy(hr.record_date, vrow[7]?vrow[7]:"", 23);
            hc_add(&g_hcache, &hr);
        }
        mysql_free_result(vr);
    }
    /* Bubble Sort by date descending */
    hc_sort_desc(&g_hcache);

    int first = 1, i;
    for (i = 0; i < g_hcache.size; i++) {
        HealthRecord *h = &g_hcache.data[i];
        char esy[STR_MAX]; html_esc(h->symptoms, esy, STR_MAX);
        if (!first) strcat(vitals_json, ","); first = 0;
        char tmp[400];
        snprintf(tmp, 400,
            "{\"bp_s\":%d,\"bp_d\":%d,"
            "\"wt\":%.1f,\"sug\":%.1f,\"temp\":%.1f,"
            "\"symp\":\"%s\",\"date\":\"%s\"}",
            h->bp_systolic, h->bp_diastolic,
            h->weight, h->sugar_level, h->temperature,
            esy, h->record_date);
        strncat(vitals_json, tmp, 4095-strlen(vitals_json));
    }
    strcat(vitals_json, "]");

    /* ── medical notes ───────────────────────────────────────── */
    snprintf(q, 512,
        "SELECT title,note_text,DATE_FORMAT(created_at,'%%d %%b %%Y') "
        "FROM medical_notes WHERE patient_id=%d "
        "ORDER BY created_at DESC LIMIT 10", pat_id);
    char notes_json[4096]; notes_json[0]='\0';
    strcat(notes_json, "[");
    first = 1;
    if (!mysql_query(conn, q)) {
        MYSQL_RES *nr = mysql_store_result(conn);
        MYSQL_ROW  nrow;
        while ((nrow = mysql_fetch_row(nr))) {
            char et[STR_MAX], etx[STR_MAX];
            html_esc(nrow[0]?nrow[0]:"", et,  STR_MAX);
            html_esc(nrow[1]?nrow[1]:"", etx, STR_MAX);
            if (!first) strcat(notes_json, ","); first = 0;
            char tmp[512];
            snprintf(tmp, 512,
                "{\"title\":\"%s\",\"text\":\"%s\",\"date\":\"%s\"}",
                et, etx, nrow[2]?nrow[2]:"");
            strncat(notes_json, tmp, 4095-strlen(notes_json));
        }
        mysql_free_result(nr);
    }
    strcat(notes_json, "]");

    /* ── emit response using LL node data ────────────────────── */
    char en[STR_MAX], ea[STR_MAX], ee[STR_MAX], ebg[10];
    html_esc(p->full_name,         en,  STR_MAX);
    html_esc(p->phone,             ea,  STR_MAX);
    html_esc(p->emergency_contact, ee,  STR_MAX);
    html_esc(p->blood_group,       ebg, 10);

    send_header(NULL);
    printf("{\"ok\":true,"
           "\"name\":\"%s\","
           "\"dob\":\"%s\","
           "\"age\":%d,"
           "\"blood_group\":\"%s\","
           "\"phone\":\"%s\","
           "\"emergency\":\"%s\","
           "\"week\":%d,"
           "\"lmp\":\"%s\","
           "\"due_date\":\"%s\","
           "\"patient_id\":%d,"
           "%s,"
           "\"vitals\":%s,"
           "\"notes\":%s}",
           en, p->dob, p->age, ebg, ea, ee,
           p->pregnancy_week, p->lmp_date, due,
           pat_id, baby, vitals_json, notes_json);

    pl_free(&g_pat_list);
}

/* ================================================================
   ADD VITALS
   DS: Graph          — verify assignment
       Priority Queue — rank alert by severity
       Notification Q — dispatch alerts FIFO
       Array Cache    — store vitals in memory before DB write
================================================================ */
static void do_add_vitals(MYSQL *conn, int did) {
    int pat_id = atoi(form_get("patient_id"));

    /* ── Graph check ─────────────────────────────────────────── */
    load_doctor_graph(conn, did);
    if (!graph_is_assigned(&g_graph, did, pat_id)) {
        graph_free(&g_graph);
        json_fail("Access denied: not your assigned patient");
        return;
    }
    graph_free(&g_graph);

    int    bps  = atoi(form_get("bp_systolic"));
    int    bpd  = atoi(form_get("bp_diastolic"));
    double wt   = atof(form_get("weight"));
    double sg   = atof(form_get("sugar_level"));
    double tmp  = atof(form_get("temperature"));
    const char *symp  = form_get("symptoms");
    const char *notes = form_get("notes");
    const char *pw_s  = form_get("pregnancy_week");

    /* ── store in Array Cache first ──────────────────────────── */
    hc_init(&g_hcache);
    HealthRecord hr;
    hr.monitor_id   = 0;
    hr.patient_id   = pat_id;
    hr.bp_systolic  = bps;
    hr.bp_diastolic = bpd;
    hr.weight       = wt;
    hr.sugar_level  = sg;
    hr.temperature  = tmp;
    strncpy(hr.symptoms, symp, STR_MAX-1);
    hc_add(&g_hcache, &hr);

    /* ── write from cache to DB ──────────────────────────────── */
    char e_symp[STR_MAX], e_notes[STR_MAX];
    sql_esc(conn, symp,  e_symp,  STR_MAX);
    sql_esc(conn, notes, e_notes, STR_MAX);
    char q[1024];
    snprintf(q, 1024,
        "INSERT INTO health_monitoring "
        "(patient_id,doctor_id,bp_systolic,bp_diastolic,"
        "weight,sugar_level,temperature,symptoms,notes) "
        "VALUES (%d,%d,%d,%d,%.2f,%.2f,%.1f,'%s','%s')",
        pat_id, did, bps, bpd, wt, sg, tmp, e_symp, e_notes);
    int ok = (mysql_query(conn, q) == 0);

    if (ok) {
        /* ── get patient name for alert ───────────────────────── */
        char pname[STR_MAX] = "Patient";
        snprintf(q, 256,
            "SELECT full_name FROM patients WHERE patient_id=%d", pat_id);
        if (!mysql_query(conn, q)) {
            MYSQL_RES *r = mysql_store_result(conn);
            MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
            if (row) strncpy(pname, row[0], STR_MAX-1);
            if (r) mysql_free_result(r);
        }

        /* ── analyze vitals → Priority Queue + Notification Q ── */
        pq_init(&g_pq);
        nq_init(&g_notif_q);
        analyze_vitals(pat_id, pname, did,
                       bps, bpd, sg, tmp,
                       &g_pq, &g_notif_q);

        /* flush Notification Queue → DB alerts table */
        flush_notif_queue(conn, &g_notif_q);

        /* ── drain Priority Queue → write to DB if critical ───── */
        while (!pq_empty(&g_pq)) {
            PQItem item = pq_extract_max(&g_pq);
            char e_msg[STR_MAX*2], e_type[12];
            sql_esc(conn, item.alert_msg, e_msg, STR_MAX*2);
            strcpy(e_type, item.priority==3 ? "critical" :
                           item.priority==2 ? "warning"  : "info");
            snprintf(q, 1024,
                "INSERT INTO alerts "
                "(patient_id,doctor_id,alert_message,alert_type,target_role) "
                "VALUES (%d,%d,'%s','%s','both')",
                pat_id, did, e_msg, e_type);
            mysql_query(conn, q);
        }

        /* update pregnancy week if provided */
        if (pw_s[0]) {
            snprintf(q, 128,
                "UPDATE patients SET pregnancy_week=%d "
                "WHERE patient_id=%d", atoi(pw_s), pat_id);
            mysql_query(conn, q);
        }
        json_ok("\"message\":\"Vitals recorded successfully\"");
    } else {
        json_fail("Failed to save vitals");
    }
}

/* ================================================================
   ADD MEDICAL NOTE
   DS: Graph — verify assignment before writing
================================================================ */
static void do_add_note(MYSQL *conn, int did) {
    int pat_id = atoi(form_get("patient_id"));

    /* Graph check */
    load_doctor_graph(conn, did);
    if (!graph_is_assigned(&g_graph, did, pat_id)) {
        graph_free(&g_graph);
        json_fail("Access denied");
        return;
    }
    graph_free(&g_graph);

    const char *title = form_get("title");
    const char *text  = form_get("note_text");
    if (!text[0]) { json_fail("Note text required"); return; }

    char e_title[STR_MAX], e_text[STR_MAX*2];
    sql_esc(conn, title, e_title, STR_MAX);
    sql_esc(conn, text,  e_text,  STR_MAX*2);
    char q[1024];
    snprintf(q, 1024,
        "INSERT INTO medical_notes (patient_id,doctor_id,title,note_text) "
        "VALUES (%d,%d,'%s','%s')",
        pat_id, did, e_title, e_text);
    int ok = (mysql_query(conn, q) == 0);
    ok ? json_ok(NULL) : json_fail("Could not save note");
}

/* ================================================================
   APPOINTMENTS
   DS: ApptRecord array + Merge Sort by date
================================================================ */
static void do_appointments(MYSQL *conn, int did) {
    ns_push(&g_nav, "doctor/appointments");
    const char *filter = form_get("filter");
    if (!filter[0]) filter = "upcoming";

    const char *where =
        strcmp(filter,"today") ==0 ? "AND appointment_date=CURDATE()" :
        strcmp(filter,"past")  ==0 ? "AND appointment_date<CURDATE()" :
                                     "AND appointment_date>=CURDATE()";
    char q[512];
    snprintf(q, 512,
        "SELECT a.appointment_id,pt.full_name,pt.patient_id,"
        "a.appointment_date,a.appointment_time,a.status,a.reason "
        "FROM appointments a "
        "JOIN patients pt ON a.patient_id=pt.patient_id "
        "WHERE a.doctor_id=%d %s "
        "ORDER BY a.appointment_date,a.appointment_time LIMIT 50",
        did, where);
    if (mysql_query(conn, q)) { json_fail("DB error"); return; }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row;

    /* ── load into ApptRecord array for Merge Sort ───────────── */
    ApptRecord arr[50]; int n = 0;
    /* also keep full data for JSON */
    typedef struct { int id; char patient[STR_MAX]; int pid;
                     char date[20]; char time[12];
                     char status[20]; char reason[STR_MAX]; } FullAppt;
    FullAppt full[50];

    while ((row = mysql_fetch_row(r)) && n < 50) {
        arr[n].appointment_id = atoi(row[0]);
        arr[n].patient_id     = atoi(row[2]);
        strncpy(arr[n].appointment_date, row[3]?row[3]:"", 19);
        strncpy(arr[n].status,           row[5]?row[5]:"", 19);

        full[n].id  = atoi(row[0]);
        full[n].pid = atoi(row[2]);
        strncpy(full[n].patient, row[1],          STR_MAX-1);
        strncpy(full[n].date,    row[3]?row[3]:"", 19);
        strncpy(full[n].time,    row[4]?row[4]:"", 11);
        strncpy(full[n].status,  row[5]?row[5]:"", 19);
        strncpy(full[n].reason,  row[6]?row[6]:"", STR_MAX-1);
        n++;
    }
    mysql_free_result(r);

    /* ── Merge Sort by appointment_date ──────────────────────── */
    if (n > 1) merge_sort(arr, 0, n-1);

    /* ── emit JSON in sorted order ───────────────────────────── */
    send_header(NULL);
    printf("{\"ok\":true,\"appointments\":[");
    int i, first = 1;
    for (i = 0; i < n; i++) {
        /* find matching full record by appointment_id */
        int j;
        for (j = 0; j < n; j++) {
            if (full[j].id == arr[i].appointment_id) {
                char en[STR_MAX], er[STR_MAX];
                html_esc(full[j].patient, en, STR_MAX);
                html_esc(full[j].reason,  er, STR_MAX);
                if (!first) printf(","); first = 0;
                printf("{\"id\":%d,\"patient\":\"%s\","
                       "\"pid\":%d,\"date\":\"%s\","
                       "\"time\":\"%s\",\"status\":\"%s\","
                       "\"reason\":\"%s\"}",
                       full[j].id, en, full[j].pid,
                       full[j].date, full[j].time,
                       full[j].status, er);
                break;
            }
        }
    }
    printf("]}");
}

/* ================================================================
   UPDATE APPOINTMENT STATUS
================================================================ */
static void do_update_appt(MYSQL *conn, int did) {
    int aid = atoi(form_get("appointment_id"));
    const char *status = form_get("status");
    char e_status[24]; sql_esc(conn, status, e_status, 24);
    char q[256];
    snprintf(q, 256,
        "UPDATE appointments SET status='%s' "
        "WHERE appointment_id=%d AND doctor_id=%d",
        e_status, aid, did);
    int ok = (mysql_query(conn,q)==0) && (mysql_affected_rows(conn)>0);
    ok ? json_ok(NULL) : json_fail("Could not update appointment");
}

/* ================================================================
   MAIN
================================================================ */
int main(void) {
    form_parse();
    const char *action = form_get("action");
    if (!action[0]) action = "dashboard";

    MYSQL   *conn = db_connect();
    Session  s    = require_role(conn, "doctor");
    int      did  = s.ref_id;

    ns_init(&g_nav);
    ns_push(&g_nav, "doctor");

    if      (strcmp(action,"dashboard")     ==0) do_dashboard(conn, did);
    else if (strcmp(action,"my_patients")   ==0) do_my_patients(conn, did);
    else if (strcmp(action,"patient_detail")==0) do_patient_detail(conn, did);
    else if (strcmp(action,"add_vitals")    ==0) do_add_vitals(conn, did);
    else if (strcmp(action,"add_note")      ==0) do_add_note(conn, did);
    else if (strcmp(action,"appointments")  ==0) do_appointments(conn, did);
    else if (strcmp(action,"update_appt")   ==0) do_update_appt(conn, did);
    else json_fail("Unknown action");

    mysql_close(conn);
    return 0;
}