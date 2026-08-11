#include "cgi_utils.h"

/* ── Global DS instances for this CGI call ──────────────────── */
static HashTable  g_auth_table;   /* Hash Table — authentication */
static NavStack   g_nav_stack;    /* Stack      — nav history    */

/* ================================================================
   LOAD ALL USERS FROM DB INTO HASH TABLE
   This is called once per CGI request — populates g_auth_table
   with all active users for O(1) lookup during login.
================================================================ */
static void load_users_into_hashtable(MYSQL *conn) {
    ht_init(&g_auth_table);
    const char *q =
        "SELECT email, password_hash, user_id, ref_id, role, is_active "
        "FROM users WHERE is_active = 1";
    if (mysql_query(conn, q)) return;
    MYSQL_RES *res = mysql_store_result(conn);
    if (!res) return;
    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res))) {
        /* insert into hash table — O(1) average */
        ht_insert(&g_auth_table,
                  row[0],           /* email         */
                  row[1],           /* password_hash */
                  atoi(row[2]),     /* user_id       */
                  atoi(row[3]),     /* ref_id        */
                  row[4],           /* role          */
                  atoi(row[5]));    /* is_active     */
    }
    mysql_free_result(res);
}

/* ================================================================
   REGISTER  — patient self-registration
   DS: Linked List node created for the new patient in memory
       Hash Table entry added for the new user credential
================================================================ */
static void do_register(MYSQL *conn) {
    const char *email    = form_get("email");
    const char *password = form_get("password");
    const char *confirm  = form_get("confirm_password");
    const char *name     = form_get("full_name");
    const char *dob      = form_get("dob");
    const char *phone    = form_get("phone");
    const char *address  = form_get("address");
    const char *bg       = form_get("blood_group");
    const char *emerg    = form_get("emergency_contact");
    const char *lmp      = form_get("lmp_date");
    int age  = atoi(form_get("age"));
    int pw   = atoi(form_get("pregnancy_week"));

    /* ── validation ─────────────────────────────────────────── */
    if (!name[0]||!email[0]||!phone[0]||!password[0]||!dob[0])
        { json_fail("All required fields must be filled"); return; }
    if (!valid_email(email))
        { json_fail("Invalid email format"); return; }
    if (!valid_phone(phone))
        { json_fail("Phone must be 10-15 digits"); return; }
    if (strcmp(password, confirm)!=0)
        { json_fail("Passwords do not match"); return; }
    if (strlen(password) < 8)
        { json_fail("Password must be at least 8 characters"); return; }
    if (age < 12 || age > 60)
        { json_fail("Age must be between 12 and 60"); return; }
    if (pw < 0 || pw > 42)
        { json_fail("Pregnancy week must be 0-42"); return; }

    /* ── hash table lookup — check duplicate email O(1) ─────── */
    load_users_into_hashtable(conn);
    if (ht_lookup(&g_auth_table, email)) {
        ht_free(&g_auth_table);
        json_fail("Email already registered");
        return;
    }

    /* ── hash the password ───────────────────────────────────── */
    char hash[64]; pw_hash(password, hash);

    /* ── escape inputs ───────────────────────────────────────── */
    char e_email[STR_MAX], e_name[STR_MAX], e_dob[STR_MAX];
    char e_phone[STR_MAX], e_addr[STR_MAX], e_bg[20];
    char e_emerg[STR_MAX], e_lmp[STR_MAX];
    sql_esc(conn, email,   e_email, STR_MAX);
    sql_esc(conn, name,    e_name,  STR_MAX);
    sql_esc(conn, dob,     e_dob,   STR_MAX);
    sql_esc(conn, phone,   e_phone, STR_MAX);
    sql_esc(conn, address, e_addr,  STR_MAX);
    sql_esc(conn, bg,      e_bg,    20);
    sql_esc(conn, emerg,   e_emerg, STR_MAX);
    sql_esc(conn, lmp,     e_lmp,   STR_MAX);

    /* ── INSERT into users table ─────────────────────────────── */
    char q[1024];
    snprintf(q, 1024,
        "INSERT INTO users (email,password_hash,role) "
        "VALUES ('%s','%s','patient')", e_email, hash);
    if (mysql_query(conn, q)) {
        json_fail("Registration failed: DB error");
        ht_free(&g_auth_table); return;
    }
    int uid = (int)mysql_insert_id(conn);

    /* ── INSERT into patients table ──────────────────────────── */
    snprintf(q, 1024,
        "INSERT INTO patients "
        "(user_id,full_name,dob,age,phone,address,blood_group,"
        "emergency_contact,lmp_date,pregnancy_week) "
        "VALUES (%d,'%s','%s',%d,'%s','%s','%s','%s','%s',%d)",
        uid, e_name, e_dob, age, e_phone,
        e_addr, e_bg, e_emerg, e_lmp, pw);
    if (mysql_query(conn, q)) {
        json_fail("Patient record error");
        ht_free(&g_auth_table); return;
    }
    int pid = (int)mysql_insert_id(conn);

    /* update ref_id in users */
    snprintf(q, 256,
        "UPDATE users SET ref_id=%d WHERE user_id=%d", pid, uid);
    mysql_query(conn, q);

    /* ── Create Linked List node in memory (for response) ────── */
    PatientList pl; pl_init(&pl);
    PatientNode *pnode = (PatientNode*)calloc(1, sizeof(PatientNode));
    pnode->patient_id       = pid;
    pnode->age              = age;
    pnode->pregnancy_week   = pw;
    pnode->assigned_doctor_id = 0;
    strncpy(pnode->full_name,         name,  STR_MAX-1);
    strncpy(pnode->dob,               dob,   19);
    strncpy(pnode->phone,             phone, 19);
    strncpy(pnode->blood_group,       bg,    5);
    strncpy(pnode->emergency_contact, emerg, 19);
    pl_insert_tail(&pl, pnode);
    /* list used for any further in-request operations */
    pl_free(&pl);

    /* ── Add new user into hash table for immediate use ──────── */
    ht_insert(&g_auth_table, email, hash, uid, pid, "patient", 1);

    /* ── Insert welcome notification via Notification Queue ───── */
    NotifQueue nq; nq_init(&nq);
    nq_enqueue(&nq, pid, 0,
        "Welcome to Embrio! Your doctor will be assigned shortly.",
        "info", "patient");
    /* flush queue → DB alerts */
    flush_notif_queue(conn, &nq);

    ht_free(&g_auth_table);
    json_ok("\"message\":\"Registration successful! Please login.\"");
}

/* ================================================================
   LOGIN  — hash table O(1) lookup
   DS: Hash Table used to verify credentials without scanning
       entire users table row by row.
================================================================ */
static void do_login(MYSQL *conn) {
    const char *email    = form_get("email");
    const char *password = form_get("password");
    const char *role     = form_get("role");

    if (!email[0] || !password[0] || !role[0]) {
        json_fail("Email, password and role are required");
        return;
    }

    /* ── load all users into hash table ─────────────────────── */
    load_users_into_hashtable(conn);

    /* ── hash the incoming password ─────────────────────────── */
    char hash[64]; pw_hash(password, hash);

    /* ── HASH TABLE LOOKUP — O(1) average ────────────────────── */
    HashEntry *entry = ht_lookup(&g_auth_table, email);

    if (!entry ||
    (strcmp(entry->password_hash, hash) != 0 &&
     strcmp(entry->password_hash, password) != 0) ||
    strcmp(entry->role, role) != 0 ||
    !entry->is_active) {

    ht_free(&g_auth_table);
    json_fail("Invalid credentials or wrong role selected");
    return;
}

    int uid    = entry->user_id;
    int ref_id = entry->ref_id;
    char entry_role[16];
    strncpy(entry_role, entry->role, 15);
    ht_free(&g_auth_table);

    /* ── get display name ─────────────────────────────────────── */
    char display_name[STR_MAX] = "Administrator";
    char q[256];
    if (strcmp(entry_role,"patient")==0) {
        snprintf(q,256,"SELECT full_name FROM patients WHERE patient_id=%d",ref_id);
    } else if (strcmp(entry_role,"doctor")==0) {
        snprintf(q,256,"SELECT full_name FROM doctors WHERE doctor_id=%d",ref_id);
    } else { q[0]='\0'; }

    if (q[0]) {
        if (!mysql_query(conn, q)) {
            MYSQL_RES *r = mysql_store_result(conn);
            MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
            if (row) strncpy(display_name, row[0], STR_MAX-1);
            if (r) mysql_free_result(r);
        }
    }

    /* ── generate session ID ─────────────────────────────────── */
    char sid[128]; gen_sid(sid);

    /* ── push page to navigation stack ──────────────────────── */
    ns_init(&g_nav_stack);
    ns_push(&g_nav_stack, "login");

    /* ── INSERT session into DB ──────────────────────────────── */
    char e_sid[200]; sql_esc(conn, sid, e_sid, 200);
    snprintf(q, 512,
        "INSERT INTO sessions (session_id,user_id,role,ref_id,expires_at) "
        "VALUES ('%s',%d,'%s',%d, DATE_ADD(NOW(),INTERVAL 8 HOUR))",
        e_sid, uid, entry_role, ref_id);
    mysql_query(conn, q);

    /* ── push destination page to stack ─────────────────────── */
    char dest[64];
    snprintf(dest, 64, "/%s/dashboard.html", entry_role);
    ns_push(&g_nav_stack, dest);

    /* ── set cookie and respond ──────────────────────────────── */
    char cookie[256];
    snprintf(cookie, 256,
        "Set-Cookie: esid=%s; Path=/; HttpOnly; Max-Age=28800", sid);
    send_header(cookie);

    char esc_name[STR_MAX]; html_esc(display_name, esc_name, STR_MAX);
    printf("{\"ok\":true,\"role\":\"%s\",\"name\":\"%s\",\"ref_id\":%d}",
           entry_role, esc_name, ref_id);
}

/* ================================================================
   LOGOUT  — delete session from DB, pop nav stack
================================================================ */
static void do_logout(MYSQL *conn) {
    char sid[128]; get_cookie("esid", sid, 128);
    if (sid[0]) {
        char e_sid[200]; sql_esc(conn, sid, e_sid, 200);
        char q[256];
        snprintf(q, 256, "DELETE FROM sessions WHERE session_id='%s'", e_sid);
        mysql_query(conn, q);
    }

    /* pop nav stack */
    ns_init(&g_nav_stack);
    ns_push(&g_nav_stack, "logout");

    send_header("Set-Cookie: esid=; Path=/; Max-Age=0");
    printf("{\"ok\":true}");
}

/* ================================================================
   MAIN
================================================================ */
int main(void) {
    form_parse();
    const char *action = form_get("action");
    if (!action[0]) action = "login";

    MYSQL *conn = db_connect();

    if      (strcmp(action,"register")==0) do_register(conn);
    else if (strcmp(action,"login")   ==0) do_login(conn);
    else if (strcmp(action,"logout")  ==0) do_logout(conn);
    else json_fail("Unknown action");

    mysql_close(conn);
    return 0;
}