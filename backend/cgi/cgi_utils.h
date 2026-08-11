#ifndef CGI_UTILS_H
#define CGI_UTILS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <mysql.h>

#include "ds_core.h"

// DB config
#define DB_HOST "localhost"
#define DB_USER "root"
#define DB_PASS ""       
#define DB_NAME "embrio_db"
#define DB_PORT 3307

/* ── Session struct ─────────────────────────────────────────── */
typedef struct {
    int  user_id;
    int  ref_id;
    char role[16];
    int  valid;
} Session;

/* ================================================================
   URL DECODE
================================================================ */
void url_decode(const char *src, char *dst, int dst_len) {
    int di = 0;
    while (*src && di < dst_len-1) {
        if (*src == '+') { dst[di++] = ' '; src++; }
        else if (*src == '%' && src[1] && src[2]) {
            char h[3] = {src[1], src[2], 0};
            dst[di++] = (char)strtol(h, NULL, 16);
            src += 3;
        } else { dst[di++] = *src++; }
    }
    dst[di] = '\0';
}

/* ================================================================
   FORM DATA — parsed into a flat key-value array
================================================================ */
#define FORM_MAX 32

typedef struct { char key[64]; char val[STR_MAX]; } FormField;
typedef struct { FormField fields[FORM_MAX]; int count; } FormData;

static FormData g_form;

void form_parse(void) {
    char raw[4096] = {0};
    const char *method = getenv("REQUEST_METHOD");
    if (method && strcmp(method,"POST")==0) {
        const char *ls = getenv("CONTENT_LENGTH");
        if (ls) { int n=atoi(ls); if(n>4095)n=4095; fread(raw,1,n,stdin); raw[n]='\0'; }
    } else {
        const char *qs = getenv("QUERY_STRING");
        if (qs) strncpy(raw, qs, 4095);
    }
    g_form.count = 0;
    char *tok, *buf = raw, *saveptr;
    for (tok=strtok_r(buf,"&",&saveptr); tok && g_form.count<FORM_MAX; tok=strtok_r(NULL,"&",&saveptr)) {
        char *eq = strchr(tok, '=');
        if (!eq) continue;
        *eq = '\0';
        url_decode(tok,    g_form.fields[g_form.count].key, 64);
        url_decode(eq+1,   g_form.fields[g_form.count].val, STR_MAX);
        g_form.count++;
    }
}

const char *form_get(const char *key) {
    int i;
    for (i=0;i<g_form.count;i++)
        if (strcmp(g_form.fields[i].key, key)==0) return g_form.fields[i].val;
    return "";
}

/* ================================================================
   HTML / SQL ESCAPING
================================================================ */
void html_esc(const char *src, char *dst, int len) {
    int di=0;
    while (*src && di<len-7) {
        if      (*src=='&')  { strcpy(dst+di,"&amp;");  di+=5; }
        else if (*src=='<')  { strcpy(dst+di,"&lt;");   di+=4; }
        else if (*src=='>')  { strcpy(dst+di,"&gt;");   di+=4; }
        else if (*src=='"')  { strcpy(dst+di,"&quot;"); di+=6; }
        else if (*src=='\'') { strcpy(dst+di,"&#39;");  di+=5; }
        else dst[di++]=*src;
        src++;
    }
    dst[di]='\0';
}

void sql_esc(MYSQL *conn, const char *src, char *dst, int len) {
    char tmp[STR_MAX*2+1];
    mysql_real_escape_string(conn, tmp, src, (unsigned long)strlen(src));
    strncpy(dst, tmp, len-1); dst[len-1]='\0';
}

/* ================================================================
   PASSWORD HASH  — djb2 (matches ds_core.h hash_password)
================================================================ */
void pw_hash(const char *pw, char *out) {
    unsigned long h = 5381;
    while (*pw) h = ((h<<5)+h)^(unsigned char)*pw++;
    snprintf(out, 64, "%016lx", h);
}

/* ================================================================
   SESSION ID GENERATOR
================================================================ */
void gen_sid(char *out) {
    srand((unsigned)time(NULL)^(unsigned)(size_t)out);
    int i;
    for (i=0;i<8;i++) snprintf(out+i*8, 9, "%08x", (unsigned)rand());
    out[64]='\0';
}

/* ================================================================
   COOKIE READER
================================================================ */
void get_cookie(const char *name, char *out, int len) {
    out[0]='\0';
    const char *cookies = getenv("HTTP_COOKIE");
    if (!cookies) return;
    char buf[2048]; strncpy(buf, cookies, 2047); buf[2047]='\0';
    char search[80]; snprintf(search, 80, "%s=", name);
    char *pos = strstr(buf, search);
    if (!pos) return;
    pos += strlen(search);
    char *end = strchr(pos, ';');
    int n = end ? (int)(end-pos) : (int)strlen(pos);
    if (n >= len) n = len-1;
    strncpy(out, pos, n); out[n]='\0';
}

/* ================================================================
   DB CONNECTION  — disable SSL for XAMPP MySQL 8
================================================================ */
MYSQL *db_connect(void) {
    MYSQL *conn = mysql_init(NULL);
    unsigned int ssl_mode = SSL_MODE_DISABLED;
    mysql_options(conn, MYSQL_OPT_SSL_MODE, &ssl_mode);
    unsigned int timeout = 10;
    mysql_options(conn, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);
    if (!mysql_real_connect(conn, DB_HOST, DB_USER, DB_PASS,
                            DB_NAME, DB_PORT, NULL, 0)) {
        printf("Content-Type: application/json\r\n\r\n"
               "{\"ok\":false,\"message\":\"DB Error: %s\"}", mysql_error(conn));
        mysql_close(conn); exit(1);
    }
    return conn;
}

/* ================================================================
   SESSION VERIFICATION
================================================================ */
Session get_session(MYSQL *conn) {
    Session s; s.user_id=0; s.ref_id=0; s.role[0]='\0'; s.valid=0;
    char sid[128]; get_cookie("esid", sid, 128);
    if (!sid[0]) return s;
    char esc_sid[256]; sql_esc(conn, sid, esc_sid, 256);
    char q[512];
    snprintf(q, 512,
        "SELECT user_id,role,ref_id FROM sessions "
        "WHERE session_id='%s' AND expires_at>NOW() LIMIT 1", esc_sid);
    if (mysql_query(conn, q)) return s;
    MYSQL_RES *r = mysql_store_result(conn);
    MYSQL_ROW row = r ? mysql_fetch_row(r) : NULL;
    if (row) {
        s.user_id = atoi(row[0]);
        strncpy(s.role, row[1], 15);
        s.ref_id  = atoi(row[2]);
        s.valid   = 1;
    }
    if (r) mysql_free_result(r);
    return s;
}

Session require_role(MYSQL *conn, const char *role) {
    Session s = get_session(conn);
    if (!s.valid || strcmp(s.role, role)!=0) {
        printf("Content-Type: application/json\r\n\r\n"
               "{\"ok\":false,\"auth\":false,\"message\":\"Unauthorized\"}");
        mysql_close(conn); exit(0);
    }
    return s;
}

/* ================================================================
   DOCTOR-PATIENT ASSIGNMENT CHECK
   Uses BOTH the DB (authoritative) AND the Graph DS (in-memory)
================================================================ */
int is_assigned_db(MYSQL *conn, int doc_id, int pat_id) {
    char q[256];
    snprintf(q, 256,
        "SELECT id FROM doctor_patient_assignments "
        "WHERE doctor_id=%d AND patient_id=%d LIMIT 1", doc_id, pat_id);
    if (mysql_query(conn, q)) return 0;
    MYSQL_RES *r = mysql_store_result(conn);
    int ok = r && mysql_num_rows(r) > 0;
    if (r) mysql_free_result(r);
    return ok;
}

/* ================================================================
   HTTP RESPONSE HELPERS
================================================================ */
void send_header(const char *cookie) {
    printf("Content-Type: application/json\r\n");
    if (cookie && cookie[0]) printf("%s\r\n", cookie);
    printf("\r\n");
}

void json_ok(const char *body) {
    send_header(NULL);
    if (body && body[0]) printf("{\"ok\":true,%s}", body);
    else printf("{\"ok\":true}");
}

void json_fail(const char *msg) {
    char esc[STR_MAX*2]; html_esc(msg, esc, sizeof(esc));
    send_header(NULL);
    printf("{\"ok\":false,\"message\":\"%s\"}", esc);
}

/* ================================================================
   VALIDATION
================================================================ */
int valid_email(const char *e) {
    const char *at = strchr(e, '@');
    if (!at) return 0;
    const char *dot = strchr(at, '.');
    return dot && dot > at+1 && *(dot+1) != '\0';
}

int valid_phone(const char *p) {
    int len=0;
    while (p[len]) { if (!isdigit((unsigned char)p[len])) return 0; len++; }
    return len>=10 && len<=15;
}

/* ================================================================
   VITALS ANALYSIS — fills Priority Queue + Notification Queue
================================================================ */
void analyze_vitals(int pid, const char *pname, int did,
                    int bps, int bpd, double sg, double tmp,
                    PriorityQueue *pq, NotifQueue *nq) {
    char msg[STR_MAX];
    int  prio = compute_priority(bps, bpd, sg, tmp);

    if (bps>160 || bpd>110) {
        snprintf(msg, STR_MAX, "Severe hypertension (%d/%d mmHg). Immediate attention.", bps, bpd);
        pq_insert(pq, pid, pname, msg, 3);
        nq_enqueue(nq, pid, did, msg, "critical", "both");
    } else if (bps>140 || bpd>90) {
        snprintf(msg, STR_MAX, "High BP (%d/%d mmHg). Monitor closely.", bps, bpd);
        pq_insert(pq, pid, pname, msg, 2);
        nq_enqueue(nq, pid, did, msg, "warning", "both");
    } else if (bps<90 || bpd<60) {
        snprintf(msg, STR_MAX, "Low BP (%d/%d mmHg). Ensure hydration.", bps, bpd);
        pq_insert(pq, pid, pname, msg, 2);
        nq_enqueue(nq, pid, did, msg, "warning", "both");
    }
    if (sg>200.0) {
        snprintf(msg, STR_MAX, "Critical blood sugar (%.0f mg/dL). Gestational diabetes risk.", sg);
        pq_insert(pq, pid, pname, msg, 3);
        nq_enqueue(nq, pid, did, msg, "critical", "both");
    } else if (sg>140.0) {
        snprintf(msg, STR_MAX, "Elevated blood sugar (%.0f mg/dL).", sg);
        pq_insert(pq, pid, pname, msg, 2);
        nq_enqueue(nq, pid, did, msg, "warning", "both");
    }
    if (tmp>38.5) {
        snprintf(msg, STR_MAX, "High fever (%.1f C). Seek immediate care.", tmp);
        pq_insert(pq, pid, pname, msg, 3);
        nq_enqueue(nq, pid, did, msg, "critical", "both");
    } else if (tmp>37.5) {
        snprintf(msg, STR_MAX, "Mild fever (%.1f C). Monitor patient.", tmp);
        pq_insert(pq, pid, pname, msg, 2);
        nq_enqueue(nq, pid, did, msg, "warning", "patient");
    }
    (void)prio;
}

/* ================================================================
   FLUSH NOTIFICATION QUEUE → INSERT INTO DB alerts table
================================================================ */
void flush_notif_queue(MYSQL *conn, NotifQueue *nq) {
    NotifNode *n;
    while ((n = nq_dequeue(nq)) != NULL) {
        char msg_e[STR_MAX*2], type_e[24], target_e[20];
        sql_esc(conn, n->message, msg_e, sizeof(msg_e));
        sql_esc(conn, n->type,    type_e, 24);
        sql_esc(conn, n->target,  target_e, 20);
        char q[1024];
        snprintf(q, 1024,
            "INSERT INTO alerts (patient_id,doctor_id,alert_message,alert_type,target_role) "
            "VALUES (%d,%d,'%s','%s','%s')",
            n->patient_id, n->doctor_id, msg_e, type_e, target_e);
        mysql_query(conn, q);
        free(n);
    }
}

/* ================================================================
   DUE DATE — Naegele's rule: LMP + 280 days
================================================================ */
void due_date(const char *lmp, char *out) {
    if (strlen(lmp) < 10) { strcpy(out, "Not set"); return; }
    struct tm t = {0};
    t.tm_year = atoi(lmp)      - 1900;
    t.tm_mon  = atoi(lmp+5)    - 1;
    t.tm_mday = atoi(lmp+8)    + 280;
    mktime(&t);
    strftime(out, 20, "%d %b %Y", &t);
}

/* ================================================================
   BABY INFO — returns JSON string for a given pregnancy week
================================================================ */
void baby_info_json(int week, char *out, int len) {
    const char *emoji, *size, *dev, *tip;
    if      (week<=4)  { emoji="🌱"; size="Poppy seed";      dev="Implantation begins. Cells dividing.";        tip="Start folic acid 400mcg daily."; }
    else if (week<=8)  { emoji="🫘"; size="Kidney bean";     dev="Heart beating. Limb buds forming.";           tip="Avoid alcohol and smoking."; }
    else if (week<=12) { emoji="🟢"; size="Lime (5.4cm)";    dev="All major organs formed. Baby moves.";        tip="First trimester screening."; }
    else if (week<=16) { emoji="🥑"; size="Avocado (11cm)";  dev="Baby hears sounds. Face developing.";        tip="Iron-rich diet important."; }
    else if (week<=20) { emoji="🍌"; size="Banana (16cm)";   dev="Movements felt. Taste developing.";           tip="Anatomy scan at week 20."; }
    else if (week<=24) { emoji="🌽"; size="Corn (30cm)";     dev="Lungs developing. Sleep cycles begin.";       tip="Glucose tolerance test."; }
    else if (week<=28) { emoji="🍆"; size="Eggplant (37cm)"; dev="Eyes open. Brain developing rapidly.";        tip="Count fetal movements daily."; }
    else if (week<=32) { emoji="🎃"; size="Squash (42cm)";   dev="Storing fat. Bones hardening.";               tip="Sleep on left side."; }
    else if (week<=36) { emoji="🍈"; size="Honeydew (47cm)"; dev="Nearly fully developed.";                     tip="Pack hospital bag."; }
    else               { emoji="🍉"; size="Watermelon (51cm)";dev="Fully developed and ready!";                 tip="Watch for labour signs."; }
    snprintf(out, len,
        "\"baby\":{\"emoji\":\"%s\",\"size\":\"%s\",\"dev\":\"%s\",\"tip\":\"%s\"}",
        emoji, size, dev, tip);
}

#endif /* CGI_UTILS_H */