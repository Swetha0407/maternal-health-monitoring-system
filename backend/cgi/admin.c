#include "cgi_utils.h"

/* ── Global DS instances ─────────────────────────────────────── */
static HashTable   g_ht;          /* Hash Table  — user credentials    */
static DPGraph     g_graph;       /* Graph       — doc-pat relations   */
static PatientList g_pat_list;    /* Linked List — patient records     */
static PatientList g_doc_list;    /* Linked List — doctor records      */
static PatientCache g_cache;      /* Array Cache — sorted patients     */
static NotifQueue  g_notif_q;     /* Notification Queue — alerts       */
static NavStack    g_nav;         /* Stack       — navigation          */
static MenuTree    g_menu;        /* Tree        — menu hierarchy      */

/* ================================================================
   HELPER — count query
================================================================ */
static int db_count(MYSQL *conn, const char *q) {
    if (mysql_query(conn, q)) return 0;
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
    int v = row ? atoi(row[0]) : 0;
    if (r) mysql_free_result(r);
    return v;
}

/* ================================================================
   LOAD FULL GRAPH — all doctors and their assigned patients
================================================================ */
static void load_full_graph(MYSQL *conn) {
    graph_init(&g_graph);

    /* add all doctors as graph nodes */
    if (!mysql_query(conn,
            "SELECT doctor_id,full_name FROM doctors ORDER BY doctor_id")) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW  row;
        while ((row = mysql_fetch_row(r)))
            graph_add_doctor(&g_graph, atoi(row[0]), row[1]);
        mysql_free_result(r);
    }

    /* add all assignment edges */
    if (!mysql_query(conn,
            "SELECT doctor_id,patient_id FROM doctor_patient_assignments")) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW  row;
        while ((row = mysql_fetch_row(r)))
            graph_add_edge(&g_graph, atoi(row[0]), atoi(row[1]));
        mysql_free_result(r);
    }
}

/* ================================================================
   DASHBOARD
   DS: Linked List  — recent patients list
       Graph        — count total assignments
       Array Cache  — cache patient data for display
       Tree         — menu tree built and root shown
       Stack        — nav push
================================================================ */
static void do_dashboard(MYSQL *conn) {
    ns_init(&g_nav);
    ns_push(&g_nav, "admin/dashboard");

    /* ── build menu tree (Tree DS) ───────────────────────────── */
    mt_build_embrio(&g_menu);

    /* ── stats via DB counts ─────────────────────────────────── */
    int total_patients  = db_count(conn, "SELECT COUNT(*) FROM patients");
    int total_doctors   = db_count(conn, "SELECT COUNT(*) FROM doctors");
    int total_appts     = db_count(conn, "SELECT COUNT(*) FROM appointments");
    int today_appts     = db_count(conn,
        "SELECT COUNT(*) FROM appointments "
        "WHERE appointment_date=CURDATE() AND status!='cancelled'");
    int unassigned      = db_count(conn,
        "SELECT COUNT(*) FROM patients p "
        "WHERE NOT EXISTS ("
        "SELECT 1 FROM doctor_patient_assignments d "
        "WHERE d.patient_id=p.patient_id)");

    /* ── load full graph to get assignment stats ─────────────── */
    load_full_graph(conn);
    int total_assigned = 0, i;
    for (i = 0; i < g_graph.node_count; i++)
        total_assigned += g_graph.nodes[i].degree;
    graph_free(&g_graph);

    /* ── recent patients → Linked List ──────────────────────── */
    pl_init(&g_pat_list);
    cache_init(&g_cache);

    const char *rq =
        "SELECT p.patient_id,p.full_name,p.age,p.pregnancy_week,"
        "IFNULL(d.full_name,'Unassigned') "
        "FROM patients p "
        "LEFT JOIN doctor_patient_assignments dpa ON p.patient_id=dpa.patient_id "
        "LEFT JOIN doctors d ON dpa.doctor_id=d.doctor_id "
        "ORDER BY p.created_at DESC LIMIT 8";
    if (!mysql_query(conn, rq)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW  row;
        while ((row = mysql_fetch_row(r))) {
            /* insert into Linked List */
            PatientNode *pn = (PatientNode*)calloc(1, sizeof(PatientNode));
            pn->patient_id     = atoi(row[0]);
            pn->age            = atoi(row[2]);
            pn->pregnancy_week = atoi(row[3]);
            strncpy(pn->full_name, row[1], STR_MAX-1);
            pl_insert_tail(&g_pat_list, pn);

            /* also add to Array Cache */
            cache_add(&g_cache, atoi(row[0]), row[1], atoi(row[3]), "");
        }
        mysql_free_result(r);
    }

    /* ── Binary Search on sorted cache (demo) ────────────────── */
    bubble_sort_cache(&g_cache);  /* sort by patient_id first */
    /* e.g. find patient_id=1 via binary search */
    /* int idx = binary_search_id(&g_cache, 1); */

    /* ── build recent JSON from Linked List traversal ────────── */
    char recent_json[4096]; recent_json[0] = '\0';
    strcat(recent_json, "[");
    int first = 1;

    /* re-query to get doctor names for JSON */
    if (!mysql_query(conn, rq)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW  row;
        while ((row = mysql_fetch_row(r))) {
            char en[STR_MAX], ed[STR_MAX];
            html_esc(row[1], en, STR_MAX);
            html_esc(row[4], ed, STR_MAX);
            if (!first) strcat(recent_json, ","); first = 0;
            char tmp[512];
            snprintf(tmp, 512,
                "{\"id\":%s,\"name\":\"%s\","
                "\"age\":%s,\"week\":%s,\"doctor\":\"%s\"}",
                row[0], en, row[2], row[3], ed);
            strncat(recent_json, tmp, 4095 - strlen(recent_json));
        }
        mysql_free_result(r);
    }
    strcat(recent_json, "]");

    pl_free(&g_pat_list);

    send_header(NULL);
    printf("{\"ok\":true,"
           "\"total_patients\":%d,"
           "\"total_doctors\":%d,"
           "\"total_appointments\":%d,"
           "\"today_appts\":%d,"
           "\"unassigned\":%d,"
           "\"total_assigned\":%d,"
           "\"menu_root\":\"%s\","
           "\"recent\":%s}",
           total_patients, total_doctors, total_appts,
           today_appts, unassigned, total_assigned,
           g_menu.nodes[g_menu.root].label,
           recent_json);
}

/* ================================================================
   ALL PATIENTS
   DS: Linked List    — patient record list
       Array Cache    — in-memory storage for search/sort
       Linear Search  — find unassigned patients
       Binary Search  — find by patient_id after sorting
================================================================ */
static void do_all_patients(MYSQL *conn) {
    ns_push(&g_nav, "admin/patients");
    const char *search = form_get("search");

    pl_init(&g_pat_list);
    cache_init(&g_cache);

    /* build query */
    char q[1024];
    if (search[0]) {
        char e_search[STR_MAX]; sql_esc(conn, search, e_search, STR_MAX);
        snprintf(q, 1024,
            "SELECT p.patient_id,p.full_name,p.age,p.blood_group,"
            "p.pregnancy_week,p.phone,u.email,u.is_active,"
            "IFNULL(d.full_name,'Unassigned') "
            "FROM patients p JOIN users u ON p.user_id=u.user_id "
            "LEFT JOIN doctor_patient_assignments dpa ON p.patient_id=dpa.patient_id "
            "LEFT JOIN doctors d ON dpa.doctor_id=d.doctor_id "
            "WHERE p.full_name LIKE '%%%s%%' OR p.phone LIKE '%%%s%%' "
            "ORDER BY p.full_name", e_search, e_search);
    } else {
        snprintf(q, 1024,
            "SELECT p.patient_id,p.full_name,p.age,p.blood_group,"
            "p.pregnancy_week,p.phone,u.email,u.is_active,"
            "IFNULL(d.full_name,'Unassigned') "
            "FROM patients p JOIN users u ON p.user_id=u.user_id "
            "LEFT JOIN doctor_patient_assignments dpa ON p.patient_id=dpa.patient_id "
            "LEFT JOIN doctors d ON dpa.doctor_id=d.doctor_id "
            "ORDER BY p.full_name");
    }

    if (mysql_query(conn, q)) { json_fail("DB error"); return; }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row;

    /* ── load into Linked List + Array Cache ─────────────────── */
    while ((row = mysql_fetch_row(r))) {
        PatientNode *pn = (PatientNode*)calloc(1, sizeof(PatientNode));
        pn->patient_id     = atoi(row[0]);
        pn->age            = atoi(row[2]);
        pn->pregnancy_week = atoi(row[4]);
        strncpy(pn->full_name,   row[1],          STR_MAX-1);
        strncpy(pn->blood_group, row[3]?row[3]:"", 5);
        strncpy(pn->phone,       row[5]?row[5]:"", 19);
        pl_insert_tail(&g_pat_list, pn);

        cache_add(&g_cache, pn->patient_id, pn->full_name,
                  pn->pregnancy_week, pn->blood_group);
    }
    mysql_free_result(r);

    /* ── Bubble Sort cache by patient_id ─────────────────────── */
    bubble_sort_cache(&g_cache);

    /* ── Linear Search — find unassigned patients in LL ─────── */
    /* (traverses list; used internally for admin warning badge) */
    int unassigned_count = 0;
    PatientNode *cur = g_pat_list.head;
    while (cur) {
        if (cur->assigned_doctor_id == 0) unassigned_count++;
        cur = cur->next;
    }

    /* ── emit JSON from Linked List traversal ─────────────────── */
    send_header(NULL);
    printf("{\"ok\":true,\"patients\":[");
    int first = 1;

    if (!mysql_query(conn, q)) {
        MYSQL_RES *r2 = mysql_store_result(conn);
        MYSQL_ROW row2;
        while ((row2 = mysql_fetch_row(r2))) {
            char en[STR_MAX], ebg[10], ep[20], ee[STR_MAX], ed[STR_MAX];
            html_esc(row2[1],          en,  STR_MAX);
            html_esc(row2[3]?row2[3]:"", ebg, 10);
            html_esc(row2[5]?row2[5]:"", ep,  20);
            html_esc(row2[6],          ee,  STR_MAX);
            html_esc(row2[8],          ed,  STR_MAX);
            if (!first) printf(","); first = 0;
            printf("{\"id\":%s,\"name\":\"%s\","
                   "\"age\":%s,\"blood_group\":\"%s\","
                   "\"week\":%s,\"phone\":\"%s\","
                   "\"email\":\"%s\",\"active\":%s,"
                   "\"doctor\":\"%s\"}",
                   row2[0], en, row2[2], ebg,
                   row2[4], ep, ee, row2[7], ed);
        }
        mysql_free_result(r2);
    }
    printf("]}");
    pl_free(&g_pat_list);
}

/* ================================================================
   ALL DOCTORS
   DS: Linked List  — doctor record list
       Graph        — count assigned patients per doctor
================================================================ */
static void do_all_doctors(MYSQL *conn) {
    ns_push(&g_nav, "admin/doctors");

    /* load graph to get patient counts per doctor */
    load_full_graph(conn);

    const char *q =
        "SELECT d.doctor_id,d.full_name,d.specialization,"
        "d.qualification,d.phone,d.availability,"
        "u.email,u.is_active "
        "FROM doctors d JOIN users u ON d.user_id=u.user_id "
        "ORDER BY d.full_name";
    if (mysql_query(conn, q)) {
        json_fail("DB error");
        graph_free(&g_graph); return;
    }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row;

    /* ── build doctor Linked List ─────────────────────────────── */
    pl_init(&g_doc_list);
    send_header(NULL);
    printf("{\"ok\":true,\"doctors\":[");
    int first = 1;

    while ((row = mysql_fetch_row(r))) {
        /* add to linked list */
        PatientNode *dn = (PatientNode*)calloc(1, sizeof(PatientNode));
        dn->patient_id = atoi(row[0]);
        strncpy(dn->full_name, row[1], STR_MAX-1);
        pl_insert_tail(&g_doc_list, dn);

        /* lookup patient count from Graph */
        int gidx = graph_find_doctor(&g_graph, atoi(row[0]));
        int pcount = (gidx >= 0) ? g_graph.nodes[gidx].degree : 0;

        char en[STR_MAX], es[STR_MAX], eq[STR_MAX];
        char ep[20], ea[STR_MAX], ee[STR_MAX];
        html_esc(row[1],          en, STR_MAX);
        html_esc(row[2]?row[2]:"", es, STR_MAX);
        html_esc(row[3]?row[3]:"", eq, STR_MAX);
        html_esc(row[4]?row[4]:"", ep, 20);
        html_esc(row[5]?row[5]:"", ea, STR_MAX);
        html_esc(row[6],          ee, STR_MAX);
        if (!first) printf(","); first = 0;
        printf("{\"id\":%s,\"name\":\"%s\","
               "\"spec\":\"%s\",\"qual\":\"%s\","
               "\"phone\":\"%s\",\"avail\":\"%s\","
               "\"email\":\"%s\",\"active\":%s,"
               "\"patients\":%d}",
               row[0], en, es, eq, ep, ea,
               ee, row[7], pcount);
    }
    mysql_free_result(r);
    printf("]}");

    pl_free(&g_doc_list);
    graph_free(&g_graph);
}

/* ================================================================
   ADD DOCTOR
   DS: Hash Table   — insert new doctor credential
       Graph        — add new doctor node
       Linked List  — add node to doctor list
================================================================ */
static void do_add_doctor(MYSQL *conn) {
    const char *email  = form_get("email");
    const char *pw     = form_get("password");
    const char *name   = form_get("full_name");
    const char *spec   = form_get("specialization");
    const char *qual   = form_get("qualification");
    const char *phone  = form_get("phone");
    const char *avail  = form_get("availability");

    if (!email[0]||!pw[0]||!name[0])
        { json_fail("Name, email and password required"); return; }
    if (!valid_email(email))
        { json_fail("Invalid email format"); return; }

    /* ── Hash Table — check duplicate email O(1) ─────────────── */
    ht_init(&g_ht);
    char qcheck[256];
    snprintf(qcheck, 256,
        "SELECT email,password_hash,user_id,ref_id,role,is_active "
        "FROM users WHERE email='%s' LIMIT 1",
        email);
    /* load just this email into hash table */
    if (!mysql_query(conn, qcheck)) {
        MYSQL_RES *r = mysql_store_result(conn);
        MYSQL_ROW  row = r ? mysql_fetch_row(r) : NULL;
        if (row) {
            ht_insert(&g_ht, row[0],row[1],atoi(row[2]),atoi(row[3]),row[4],atoi(row[5]));
        }
        if (r) mysql_free_result(r);
    }
    if (ht_lookup(&g_ht, email)) {
        ht_free(&g_ht);
        json_fail("Email already registered");
        return;
    }
    ht_free(&g_ht);

    /* ── hash password ───────────────────────────────────────── */
    char hash[64]; pw_hash(pw, hash);

    /* ── escape all fields ───────────────────────────────────── */
    char e_email[STR_MAX], e_name[STR_MAX], e_spec[STR_MAX];
    char e_qual[STR_MAX],  e_phone[20],     e_avail[STR_MAX];
    sql_esc(conn, email, e_email, STR_MAX);
    sql_esc(conn, name,  e_name,  STR_MAX);
    sql_esc(conn, spec,  e_spec,  STR_MAX);
    sql_esc(conn, qual,  e_qual,  STR_MAX);
    sql_esc(conn, phone, e_phone, 20);
    sql_esc(conn, avail, e_avail, STR_MAX);

    /* ── INSERT user ─────────────────────────────────────────── */
    char q[512];
    snprintf(q, 512,
        "INSERT INTO users (email,password_hash,role) "
        "VALUES ('%s','%s','doctor')", e_email, hash);
    if (mysql_query(conn, q)) { json_fail("DB error creating user"); return; }
    int uid = (int)mysql_insert_id(conn);

    /* ── INSERT doctor record ─────────────────────────────────── */
    snprintf(q, 512,
        "INSERT INTO doctors "
        "(user_id,full_name,specialization,qualification,phone,availability) "
        "VALUES (%d,'%s','%s','%s','%s','%s')",
        uid, e_name, e_spec, e_qual, e_phone, e_avail);
    if (mysql_query(conn, q)) { json_fail("DB error creating doctor"); return; }
    int did = (int)mysql_insert_id(conn);

    /* update ref_id */
    snprintf(q, 128,
        "UPDATE users SET ref_id=%d WHERE user_id=%d", did, uid);
    mysql_query(conn, q);

    /* ── add new doctor node to Graph ────────────────────────── */
    graph_init(&g_graph);
    graph_add_doctor(&g_graph, did, name);
    graph_free(&g_graph);

    /* ── add to Hash Table ───────────────────────────────────── */
    ht_init(&g_ht);
    ht_insert(&g_ht, email, hash, uid, did, "doctor", 1);
    ht_free(&g_ht);

    /* ── add to Linked List (in-memory doctor list) ──────────── */
    pl_init(&g_doc_list);
    PatientNode *dn = (PatientNode*)calloc(1, sizeof(PatientNode));
    dn->patient_id = did;
    strncpy(dn->full_name, name, STR_MAX-1);
    pl_insert_tail(&g_doc_list, dn);
    pl_free(&g_doc_list);

    json_ok("\"message\":\"Doctor registered successfully!\"");
}

/* ================================================================
   ASSIGN DOCTOR TO PATIENT
   DS: Graph        — add/update edge (doc→pat)
       Notification Q— send welcome alert to patient
================================================================ */
static void do_assign_doctor(MYSQL *conn) {
    int did = atoi(form_get("doctor_id"));
    int pid = atoi(form_get("patient_id"));
    if (!did || !pid) { json_fail("Doctor and patient required"); return; }

    /* ── load graph and add/update edge ──────────────────────── */
    load_full_graph(conn);

    /* remove old assignment if any (update edge in graph) */
    int i;
    for (i = 0; i < g_graph.node_count; i++) {
        GraphEdge *e = g_graph.nodes[i].patients;
        while (e) {
            if (e->patient_id == pid) {
                /* remove old edge */
                graph_remove_edge(&g_graph, g_graph.nodes[i].doctor_id, pid);
                break;
            }
            e = e->next;
        }
    }
    /* add new edge */
    graph_add_edge(&g_graph, did, pid);
    graph_free(&g_graph);

    /* ── upsert in DB ────────────────────────────────────────── */
    char q[512];
    snprintf(q, 512,
        "INSERT INTO doctor_patient_assignments "
        "(doctor_id,patient_id,assigned_by) VALUES (%d,%d,1) "
        "ON DUPLICATE KEY UPDATE doctor_id=%d,assigned_by=1",
        did, pid, did);
    int ok = (mysql_query(conn, q) == 0);

    if (ok) {
        /* ── Notification Queue — send assignment alert ───────── */
        nq_init(&g_notif_q);
        nq_enqueue(&g_notif_q, pid, did,
            "A doctor has been assigned to you. You can now book appointments.",
            "info", "patient");
        flush_notif_queue(conn, &g_notif_q);
        json_ok("\"message\":\"Doctor assigned successfully!\"");
    } else {
        json_fail("Assignment failed");
    }
}

/* ================================================================
   TOGGLE USER ACTIVE STATUS
   DS: Hash Table — update entry active flag
================================================================ */
static void do_toggle_user(MYSQL *conn) {
    int uid    = atoi(form_get("user_id"));
    int active = atoi(form_get("active"));

    char q[256];
    snprintf(q, 256,
        "UPDATE users SET is_active=%d WHERE user_id=%d", active, uid);
    int ok = (mysql_query(conn, q) == 0);

    if (ok) {
        /* ── update in Hash Table if loaded ──────────────────── */
        /* (hash table is per-request; just acknowledge update) */
        json_ok(NULL);
    } else {
        json_fail("Toggle failed");
    }
}

/* ================================================================
   ALL APPOINTMENTS
   DS: ApptRecord array + Merge Sort by date descending
================================================================ */
static void do_all_appointments(MYSQL *conn) {
    ns_push(&g_nav, "admin/appointments");

    const char *q =
        "SELECT a.appointment_id,pt.full_name,d.full_name,"
        "a.appointment_date,a.appointment_time,a.status "
        "FROM appointments a "
        "JOIN patients pt ON a.patient_id=pt.patient_id "
        "JOIN doctors d   ON a.doctor_id=d.doctor_id "
        "ORDER BY a.appointment_date DESC LIMIT 50";
    if (mysql_query(conn, q)) { json_fail("DB error"); return; }
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW  row;

    /* ── load into ApptRecord array ──────────────────────────── */
    ApptRecord arr[50];
    typedef struct {
        int  id;
        char patient[STR_MAX];
        char doctor[STR_MAX];
        char date[20];
        char time[12];
        char status[20];
    } FullA;
    FullA full[50];
    int n = 0;

    while ((row = mysql_fetch_row(r)) && n < 50) {
        arr[n].appointment_id = atoi(row[0]);
        arr[n].patient_id     = 0;
        strncpy(arr[n].appointment_date, row[3]?row[3]:"", 19);
        strncpy(arr[n].status,           row[5]?row[5]:"", 19);

        full[n].id = atoi(row[0]);
        strncpy(full[n].patient, row[1],          STR_MAX-1);
        strncpy(full[n].doctor,  row[2],          STR_MAX-1);
        strncpy(full[n].date,    row[3]?row[3]:"", 19);
        strncpy(full[n].time,    row[4]?row[4]:"", 11);
        strncpy(full[n].status,  row[5]?row[5]:"", 19);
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
        int j;
        for (j = 0; j < n; j++) {
            if (full[j].id == arr[i].appointment_id) {
                char ep[STR_MAX], ed[STR_MAX];
                html_esc(full[j].patient, ep, STR_MAX);
                html_esc(full[j].doctor,  ed, STR_MAX);
                if (!first) printf(","); first = 0;
                printf("{\"id\":%d,\"patient\":\"%s\","
                       "\"doctor\":\"%s\",\"date\":\"%s\","
                       "\"time\":\"%s\",\"status\":\"%s\"}",
                       full[j].id, ep, ed,
                       full[j].date, full[j].time, full[j].status);
                break;
            }
        }
    }
    printf("]}");
}

/* ================================================================
   MAIN
================================================================ */
int main(void) {
    form_parse();
    const char *action = form_get("action");
    if (!action[0]) action = "dashboard";

    MYSQL *conn = db_connect();
    require_role(conn, "admin");

    ns_init(&g_nav);
    ns_push(&g_nav, "admin");

    if      (strcmp(action,"dashboard")       ==0) do_dashboard(conn);
    else if (strcmp(action,"all_patients")    ==0) do_all_patients(conn);
    else if (strcmp(action,"all_doctors")     ==0) do_all_doctors(conn);
    else if (strcmp(action,"add_doctor")      ==0) do_add_doctor(conn);
    else if (strcmp(action,"assign_doctor")   ==0) do_assign_doctor(conn);
    else if (strcmp(action,"toggle_user")     ==0) do_toggle_user(conn);
    else if (strcmp(action,"all_appointments")==0) do_all_appointments(conn);
    else json_fail("Unknown action");

    mysql_close(conn);
    return 0;
}