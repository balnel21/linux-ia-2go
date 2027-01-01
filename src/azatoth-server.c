/* azatoth-server.c — Tiny multi-threaded C HTTP server for Azatoth 0.1.5 mini
 * Zero external dependencies (glibc + pthread + libm). No Python needed.
 * Includes: discussions persistence, AI context memory, fast BM25 retrieval + code library,
 * and llama-server slot KV cache save/restore proxy.
 */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define LISTEN_PORT     8765
#define LLAMA_PORT      8080
#define MAX_BODY        (4 * 1024 * 1024)
#define MAX_MEM_BYTES   1200   /* ~300 tokens hard cap */
#define MAX_RET_BYTES   1050   /* ~280-300 tokens hard cap for retrieval + code library */

static char g_web_dir[512]   = "/usr/share/azatoth/web";
static char g_home_dir[512]  = "/home/ia";
static char g_proj_dir[512]  = "/home/ia/Projets";
static char g_docs_dir[512]  = "/home/ia/Projets/Documents";
static char g_trash_dir[512] = "/home/ia/Projets/Corbeille";
static char g_disc_dir[512]  = "/home/ia/Projets/.discussions";
static char g_cache_dir[512] = "/home/ia/Projets/.cache-ia";
static char g_mem_file[512]  = "/home/ia/Projets/.memoire.txt";
static char g_bureau_dir[512]= "/home/ia/Bureau";

static void ensure_dir(const char *p) {
    mkdir(p, 0755);
}

static void url_decode(const char *src, char *dst, size_t max) {
    size_t i = 0;
    while (*src && i + 1 < max) {
        if (*src == '%' && src[1] && src[2]) {
            char hex[3] = { src[1], src[2], 0 };
            dst[i++] = (char)strtol(hex, NULL, 16);
            src += 3;
        } else if (*src == '+') {
            dst[i++] = ' ';
            src++;
        } else {
            dst[i++] = *src++;
        }
    }
    dst[i] = 0;
}

static void sanitize_name(const char *in, char *out, size_t max) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < max; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '/' || c == '\\' || c == '\0' || c < 32 || c == '"' || c == '\'' || c == '`' || c == '$') continue;
        if (j == 0 && c == '.') continue;
        out[j++] = (char)c;
    }
    while (j > 0 && out[j - 1] == ' ') j--;
    out[j] = 0;
    if (j == 0) strncpy(out, "Application", max - 1);
}

static void sanitize_id(const char *in, char *out, size_t max) {
    size_t j = 0;
    for (size_t i = 0; in[i] && j + 1 < max; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalnum(c) || c == '-' || c == '_') out[j++] = (char)c;
    }
    out[j] = 0;
}

static void json_escape(const char *src, char *dst, size_t max) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 6 < max; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '"' || c == '\\') { dst[j++] = '\\'; dst[j++] = (char)c; }
        else if (c == '\n') { dst[j++] = '\\'; dst[j++] = 'n'; }
        else if (c == '\r') { dst[j++] = '\\'; dst[j++] = 'r'; }
        else if (c == '\t') { dst[j++] = '\\'; dst[j++] = 't'; }
        else if (c >= 32) { dst[j++] = (char)c; }
    }
    dst[j] = 0;
}

static ssize_t write_all(int fd, const void *buf, size_t len) {
    const char *p = (const char *)buf;
    size_t left = len;
    while (left > 0) {
        ssize_t n = write(fd, p, left);
        if (n <= 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        p += n;
        left -= (size_t)n;
    }
    return (ssize_t)len;
}

static void send_response(int fd, int code, const char *status, const char *ctype, const void *body, size_t blen) {
    char hdr[512];
    int hlen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n\r\n",
        code, status, ctype, blen);
    write_all(fd, hdr, (size_t)hlen);
    if (body && blen > 0) write_all(fd, body, blen);
}

static void send_json(int fd, int code, const char *json) {
    send_response(fd, code, code == 200 ? "OK" : "Error", "application/json; charset=utf-8", json, strlen(json));
}

static char *read_file_all(const char *path, size_t *out_len) {
    int f = open(path, O_RDONLY);
    if (f < 0) return NULL;
    struct stat st;
    if (fstat(f, &st) < 0 || !S_ISREG(st.st_mode) || st.st_size > MAX_BODY) {
        close(f);
        return NULL;
    }
    char *buf = malloc((size_t)st.st_size + 1);
    if (!buf) { close(f); return NULL; }
    ssize_t n = read(f, buf, (size_t)st.st_size);
    close(f);
    if (n < 0) { free(buf); return NULL; }
    buf[n] = 0;
    if (out_len) *out_len = (size_t)n;
    return buf;
}

static const char *mime_type(const char *path) {
    const char *ext = strrchr(path, '.');
    if (!ext) return "application/octet-stream";
    if (strcmp(ext, ".html") == 0 || strcmp(ext, ".htm") == 0) return "text/html; charset=utf-8";
    if (strcmp(ext, ".css") == 0) return "text/css; charset=utf-8";
    if (strcmp(ext, ".js") == 0) return "application/javascript; charset=utf-8";
    if (strcmp(ext, ".json") == 0) return "application/json; charset=utf-8";
    if (strcmp(ext, ".png") == 0) return "image/png";
    return "text/plain; charset=utf-8";
}

static void serve_file(int fd, const char *path) {
    size_t len = 0;
    char *buf = read_file_all(path, &len);
    if (!buf) {
        send_response(fd, 404, "Not Found", "text/plain", "Not Found", 9);
        return;
    }
    send_response(fd, 200, "OK", mime_type(path), buf, len);
    free(buf);
}

static int connect_llama(int timeout_sec) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(LLAMA_PORT);
    inet_pton(AF_INET, "127.0.0.1", &sa.sin_addr);
    if (timeout_sec > 0) {
        struct timeval tv = { .tv_sec = timeout_sec, .tv_usec = 0 };
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }
    if (connect(s, (struct sockaddr *)&sa, sizeof(sa)) < 0) {
        close(s);
        return -1;
    }
    return s;
}

static int check_llama_ready(void) {
    int s = connect_llama(2);
    if (s < 0) return 0;
    const char *req = "GET /health HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
    write_all(s, req, strlen(req));
    char buf[512];
    ssize_t n = read(s, buf, sizeof(buf) - 1);
    close(s);
    if (n <= 0) return 0;
    buf[n] = 0;
    return strstr(buf, "200 OK") != NULL;
}

static void get_keyboard(char *out, size_t max) {
    char p[600];
    snprintf(p, sizeof(p), "%s/.keyboard", g_proj_dir);
    FILE *f = fopen(p, "r");
    if (f) {
        if (fgets(out, (int)max, f)) {
            out[strcspn(out, "\r\n ")] = 0;
            fclose(f);
            if (strcmp(out, "fr") == 0 || strcmp(out, "us") == 0 || strcmp(out, "es") == 0) return;
        } else {
            fclose(f);
        }
    }
    strncpy(out, "fr", max - 1);
}

static void apply_keyboard(const char *layout) {
    const char *arg = "fr,us,es";
    if (strcmp(layout, "us") == 0) arg = "us,fr,es";
    else if (strcmp(layout, "es") == 0) arg = "es,fr,us";
    else layout = "fr";

    char p[600];
    snprintf(p, sizeof(p), "%s/.keyboard", g_proj_dir);
    FILE *f = fopen(p, "w");
    if (f) { fprintf(f, "%s\n", layout); fclose(f); }

    pid_t pid = fork();
    if (pid == 0) {
        execlp("setxkbmap", "setxkbmap", "-layout", arg, "-option", "grp:alt_shift_toggle", (char *)NULL);
        _exit(1);
    }
}

static void spawn_app_window(const char *title, const char *url) {
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        execl("/usr/local/bin/azatoth-open-app", "azatoth-open-app", "--url", url, "--title", title, (char *)NULL);
        _exit(1);
    }
}

static void handle_power(int fd, const char *method, const char *query) {
    int is_live = (access("/run/initramfs/live", F_OK) == 0 || access("/run/live/medium", F_OK) == 0);
    int has_swap = (access("/swapfile", F_OK) == 0);
    int can_hibernate = (!is_live && has_swap);
    if (strcmp(method, "GET") == 0) {
        char out[128];
        snprintf(out, sizeof(out), "{\"live\":%s,\"can_hibernate\":%s}",
                 is_live ? "true" : "false", can_hibernate ? "true" : "false");
        send_json(fd, 200, out);
        return;
    }
    if (strcmp(method, "POST") == 0) {
        if (strstr(query, "action=poweroff")) {
            send_json(fd, 200, "{\"ok\":true}");
            if (fork() == 0) { execlp("sudo", "sudo", "-n", "/usr/bin/poweroff", (char *)NULL); _exit(1); }
            return;
        } else if (strstr(query, "action=reboot")) {
            send_json(fd, 200, "{\"ok\":true}");
            if (fork() == 0) { execlp("sudo", "sudo", "-n", "/usr/bin/reboot", (char *)NULL); _exit(1); }
            return;
        } else if (strstr(query, "action=hibernate")) {
            if (!can_hibernate) {
                send_json(fd, 400, "{\"erreur\":\"Mise en veille prolongée disponible uniquement après installation sur le disque.\"}");
                return;
            }
            send_json(fd, 200, "{\"ok\":true}");
            if (fork() == 0) { execlp("sudo", "sudo", "-n", "/usr/bin/zzz", "-Z", (char *)NULL); _exit(1); }
            return;
        }
    }
    send_json(fd, 400, "{\"erreur\":\"Action inconnue\"}");
}

static void handle_get_clipboard(int fd) {
    FILE *fp = popen("xclip -selection clipboard -o 2>/dev/null || xclip -selection primary -o 2>/dev/null", "r");
    if (!fp) { send_response(fd, 200, "OK", "text/plain; charset=utf-8", "", 0); return; }
    size_t cap = 65536, len = 0;
    char *buf = malloc(cap);
    if (!buf) { pclose(fp); send_response(fd, 500, "Error", "text/plain", "", 0); return; }
    size_t n;
    while ((n = fread(buf + len, 1, cap - len, fp)) > 0) {
        len += n;
        if (len == cap && cap < 1024 * 1024) {
            cap *= 2;
            char *nb = realloc(buf, cap);
            if (!nb) break;
            buf = nb;
        } else if (len == cap) break;
    }
    pclose(fp);
    send_response(fd, 200, "OK", "text/plain; charset=utf-8", buf, len);
    free(buf);
}

static void set_clipboard(const char *data, size_t len) {
    const char *sels[2] = { "clipboard", "primary" };
    for (int i = 0; i < 2; i++) {
        int pfd[2];
        if (pipe(pfd) < 0) continue;
        pid_t pid = fork();
        if (pid == 0) {
            close(pfd[1]);
            dup2(pfd[0], STDIN_FILENO);
            close(pfd[0]);
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) { dup2(dn, STDOUT_FILENO); dup2(dn, STDERR_FILENO); close(dn); }
            execlp("xclip", "xclip", "-selection", sels[i], "-i", (char *)NULL);
            _exit(1);
        }
        close(pfd[0]);
        write_all(pfd[1], data, len);
        close(pfd[1]);
        waitpid(pid, NULL, 0);
    }
}

static void proxy_chat(int client_fd, const char *body, size_t body_len) {
    int s = connect_llama(0);
    if (s < 0) {
        send_json(client_fd, 503, "{\"erreur\":\"Moteur IA non prêt\"}");
        return;
    }
    char hdr[512];
    int hlen = snprintf(hdr, sizeof(hdr),
        "POST /v1/chat/completions HTTP/1.1\r\n"
        "Host: 127.0.0.1:8080\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n\r\n", body_len);
    write_all(s, hdr, (size_t)hlen);
    write_all(s, body, body_len);

    char buf[8192];
    ssize_t n;
    while ((n = read(s, buf, sizeof(buf))) > 0) {
        if (write_all(client_fd, buf, (size_t)n) < 0) break;
    }
    close(s);
}

static void proxy_slot_action(int client_fd, const char *action) {
    char cache_path[700];
    snprintf(cache_path, sizeof(cache_path), "%s/prefix.bin", g_cache_dir);
    if (strcmp(action, "restore") == 0 && access(cache_path, R_OK) != 0) {
        send_json(client_fd, 200, "{\"ok\":false,\"missing\":true}");
        return;
    }
    ensure_dir(g_cache_dir);
    int s = connect_llama(5);
    if (s < 0) {
        send_json(client_fd, 503, "{\"ok\":false}");
        return;
    }
    const char *jbody = "{\"filename\":\"prefix.bin\"}";
    char req[512];
    int rlen = snprintf(req, sizeof(req),
        "POST /slots/0?action=%s HTTP/1.1\r\n"
        "Host: 127.0.0.1:8080\r\n"
        "Content-Type: application/json\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n\r\n%s",
        action, strlen(jbody), jbody);
    write_all(s, req, (size_t)rlen);
    char resp[2048];
    ssize_t n = read(s, resp, sizeof(resp) - 1);
    close(s);
    if (n > 0) {
        resp[n] = 0;
        char *body = strstr(resp, "\r\n\r\n");
        if (strstr(resp, "200 OK") && body) {
            send_json(client_fd, 200, body + 4);
            return;
        }
    }
    send_json(client_fd, 200, "{\"ok\":false}");
}

/* ---------- Lightweight JSON helpers for discussions & retrieval ---------- */

/* Extract string value of first occurrence of "key": "..." into dst (unescaped). */
static int json_get_string(const char *json, const char *key, char *dst, size_t max) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) { if (max) dst[0] = 0; return 0; }
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != ':') { if (max) dst[0] = 0; return 0; }
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '"') { if (max) dst[0] = 0; return 0; }
    p++;
    size_t j = 0;
    while (*p && *p != '"' && j + 1 < max) {
        if (*p == '\\' && p[1]) {
            p++;
            if (*p == 'n') dst[j++] = '\n';
            else if (*p == 'r') dst[j++] = '\r';
            else if (*p == 't') dst[j++] = '\t';
            else if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
                char hex[5] = { p[1], p[2], p[3], p[4], 0 };
                unsigned int cp = (unsigned int)strtoul(hex, NULL, 16);
                if (cp < 0x80) dst[j++] = (char)cp;
                else if (cp < 0x800 && j + 2 < max) {
                    dst[j++] = (char)(0xC0 | (cp >> 6));
                    dst[j++] = (char)(0x80 | (cp & 0x3F));
                } else if (j + 3 < max) {
                    dst[j++] = (char)(0xE0 | (cp >> 12));
                    dst[j++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                    dst[j++] = (char)(0x80 | (cp & 0x3F));
                }
                p += 4;
            } else dst[j++] = *p;
            p++;
        } else {
            dst[j++] = *p++;
        }
    }
    dst[j] = 0;
    return 1;
}

static int json_get_bool(const char *json, const char *key) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':') p++;
    return strncmp(p, "true", 4) == 0;
}

static int json_count_messages(const char *json) {
    int count = 0;
    const char *p = json;
    while ((p = strstr(p, "\"role\"")) != NULL) {
        count++;
        p += 6;
    }
    return count;
}

/* ---------- Discussions endpoints ---------- */

typedef struct {
    char id[96];
    char title[192];
    char createdAt[48];
    char updatedAt[48];
    char summary[512];
    int archived;
    int msgCount;
} DiscMeta;

static int cmp_disc_meta(const void *a, const void *b) {
    const DiscMeta *da = (const DiscMeta *)a;
    const DiscMeta *db = (const DiscMeta *)b;
    return strcmp(db->updatedAt, da->updatedAt); /* newest first */
}

static void handle_list_discussions(int fd) {
    ensure_dir(g_disc_dir);
    DIR *d = opendir(g_disc_dir);
    DiscMeta *arr = calloc(256, sizeof(DiscMeta));
    int n = 0;
    if (d && arr) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && n < 256) {
            size_t l = strlen(de->d_name);
            if (l <= 5 || strcmp(de->d_name + l - 5, ".json") != 0 || de->d_name[0] == '.') continue;
            char p[700];
            snprintf(p, sizeof(p), "%s/%s", g_disc_dir, de->d_name);
            char *txt = read_file_all(p, NULL);
            if (!txt) continue;
            DiscMeta *m = &arr[n];
            if (!json_get_string(txt, "id", m->id, sizeof(m->id)) || !m->id[0]) {
                strncpy(m->id, de->d_name, l - 5 < sizeof(m->id) - 1 ? l - 5 : sizeof(m->id) - 1);
            }
            json_get_string(txt, "title", m->title, sizeof(m->title));
            if (!m->title[0]) strncpy(m->title, "Discussion", sizeof(m->title) - 1);
            json_get_string(txt, "createdAt", m->createdAt, sizeof(m->createdAt));
            json_get_string(txt, "updatedAt", m->updatedAt, sizeof(m->updatedAt));
            if (!m->updatedAt[0]) strncpy(m->updatedAt, m->createdAt, sizeof(m->updatedAt) - 1);
            json_get_string(txt, "summary", m->summary, sizeof(m->summary));
            m->archived = json_get_bool(txt, "archived");
            m->msgCount = json_count_messages(txt);
            free(txt);
            n++;
        }
        closedir(d);
    }
    if (n > 1) qsort(arr, (size_t)n, sizeof(DiscMeta), cmp_disc_meta);

    size_t cap = (size_t)(n + 1) * 1200 + 64;
    char *out = malloc(cap);
    size_t pos = 0;
    pos += (size_t)snprintf(out + pos, cap - pos, "[");
    for (int i = 0; i < n; i++) {
        char eid[192], etitle[400], ecre[96], eupd[96], esum[1050];
        json_escape(arr[i].id, eid, sizeof(eid));
        json_escape(arr[i].title, etitle, sizeof(etitle));
        json_escape(arr[i].createdAt, ecre, sizeof(ecre));
        json_escape(arr[i].updatedAt, eupd, sizeof(eupd));
        json_escape(arr[i].summary, esum, sizeof(esum));
        pos += (size_t)snprintf(out + pos, cap - pos,
            "%s{\"id\":\"%s\",\"title\":\"%s\",\"createdAt\":\"%s\",\"updatedAt\":\"%s\",\"archived\":%s,\"summary\":\"%s\",\"msgCount\":%d}",
            i ? "," : "", eid, etitle, ecre, eupd, arr[i].archived ? "true" : "false", esum, arr[i].msgCount);
    }
    pos += (size_t)snprintf(out + pos, cap - pos, "]");
    send_json(fd, 200, out);
    free(out);
    free(arr);
}

/* ---------- Fast BM25 Retrieval + Code Library ---------- */

static const char *FR_STOPWORDS[] = {
    "les","des","une","pour","dans","avec","sur","pas","plus","mais","tout","tous","toute","toutes",
    "est","sont","etre","avoir","fait","fais","faire","cree","creer","crees","moi","mon","ton","son",
    "nos","vos","leur","leurs","cette","ces","cet","celui","celle","qui","que","quoi","dont","quel",
    "quelle","quels","quelles","comment","pourquoi","quand","nous","vous","ils","elles","elle","lui",
    "comme","fois","derniere","dernier","appli","application","applications","page","code","html",
    "css","script","fichier","simple","petit","petite","nouveau","nouvelle","veux","voudrais","peux",
    "peut","aussi","tres","bien","merci","bonjour","salut","refais","reprends","modifie","pareil",
    "meme","similaire","dis","donne","parle","parlait","etait","avons","avez","notre","votre", NULL
};

static int is_stopword(const char *w) {
    for (int i = 0; FR_STOPWORDS[i]; i++) {
        if (strcmp(w, FR_STOPWORDS[i]) == 0) return 1;
    }
    return 0;
}

/* Fold UTF-8 French accented chars to lowercase ASCII and emit tokens into dst array. */
#define MAX_TOKS 512
typedef struct { char w[32]; int tf; } TokFreq;

static int tokenize_text(const char *src, TokFreq *out, int max_toks) {
    int n = 0;
    char cur[32];
    int clen = 0;
    const unsigned char *p = (const unsigned char *)src;
    while (*p) {
        char ch = 0;
        if (*p < 0x80) {
            if (isalnum(*p)) ch = (char)tolower(*p);
            p++;
        } else if (*p == 0xC3 && p[1]) {
            unsigned char b = p[1];
            if ((b >= 0x80 && b <= 0x85) || (b >= 0xA0 && b <= 0xA5)) ch = 'a';
            else if ((b >= 0x88 && b <= 0x8B) || (b >= 0xA8 && b <= 0xAB)) ch = 'e';
            else if ((b >= 0x8C && b <= 0x8F) || (b >= 0xAC && b <= 0xAF)) ch = 'i';
            else if ((b >= 0x92 && b <= 0x96) || (b >= 0xB2 && b <= 0xB6)) ch = 'o';
            else if ((b >= 0x99 && b <= 0x9C) || (b >= 0xB9 && b <= 0xBC)) ch = 'u';
            else if (b == 0x87 || b == 0xA7) ch = 'c';
            else if (b == 0x91 || b == 0xB1) ch = 'n';
            p += 2;
        } else {
            p++;
        }

        if (ch) {
            if (clen < 30) cur[clen++] = ch;
        } else if (clen > 0) {
            cur[clen] = 0;
            if (clen >= 3 && !is_stopword(cur)) {
                int found = 0;
                for (int i = 0; i < n; i++) {
                    if (strcmp(out[i].w, cur) == 0) { out[i].tf++; found = 1; break; }
                }
                if (!found && n < max_toks) {
                    strcpy(out[n].w, cur);
                    out[n].tf = 1;
                    n++;
                }
            }
            clen = 0;
        }
    }
    if (clen >= 3) {
        cur[clen] = 0;
        if (!is_stopword(cur)) {
            int found = 0;
            for (int i = 0; i < n; i++) {
                if (strcmp(out[i].w, cur) == 0) { out[i].tf++; found = 1; break; }
            }
            if (!found && n < max_toks) {
                strcpy(out[n].w, cur);
                out[n].tf = 1;
                n++;
            }
        }
    }
    return n;
}

static int query_wants_code_library(const char *q) {
    char low[512];
    size_t j = 0;
    for (size_t i = 0; q[i] && j + 1 < sizeof(low); i++) {
        unsigned char c = (unsigned char)q[i];
        low[j++] = (c < 0x80) ? (char)tolower(c) : (char)c;
    }
    low[j] = 0;
    return (strstr(low, "comme ") != NULL || strstr(low, "refais") != NULL ||
            strstr(low, "reprend") != NULL || strstr(low, "pareil") != NULL ||
            strstr(low, "similaire") != NULL || strstr(low, "modifi") != NULL ||
            strstr(low, "derni") != NULL || strstr(low, "appli") != NULL);
}

/* Strip <style>...</style> and HTML tags for readable text extraction. */
static void strip_html_readable(const char *html, char *out, size_t max) {
    size_t j = 0;
    int in_tag = 0, in_style = 0, prev_sp = 1;
    for (size_t i = 0; html[i] && j + 1 < max; i++) {
        if (!in_style && strncasecmp(html + i, "<style", 6) == 0) { in_style = 1; continue; }
        if (in_style) {
            if (strncasecmp(html + i, "</style>", 8) == 0) { in_style = 0; i += 7; }
            continue;
        }
        if (html[i] == '<') { in_tag = 1; continue; }
        if (html[i] == '>') {
            in_tag = 0;
            if (!prev_sp && j + 1 < max) { out[j++] = ' '; prev_sp = 1; }
            continue;
        }
        if (!in_tag) {
            unsigned char c = (unsigned char)html[i];
            if (c <= ' ') {
                if (!prev_sp && j + 1 < max) { out[j++] = ' '; prev_sp = 1; }
            } else {
                out[j++] = (char)c;
                prev_sp = 0;
            }
        }
    }
    out[j] = 0;
}

/* Extract readable messages text from a discussion JSON for BM25 + snippet. */
static void extract_discussion_text(const char *json, char *out, size_t max) {
    size_t pos = 0;
    out[0] = 0;
    const char *p = json;
    while ((p = strstr(p, "\"content\"")) != NULL && pos + 64 < max) {
        p += 9;
        while (*p == ' ' || *p == '\t' || *p == ':') p++;
        if (*p != '"') continue;
        p++;
        char raw[2048];
        size_t rj = 0;
        while (*p && *p != '"' && rj + 1 < sizeof(raw)) {
            if (*p == '\\' && p[1]) {
                p++;
                if (*p == 'n') raw[rj++] = ' ';
                else if (*p == 'r' || *p == 't') raw[rj++] = ' ';
                else if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
                    char hex[5] = { p[1], p[2], p[3], p[4], 0 };
                    unsigned int cp = (unsigned int)strtoul(hex, NULL, 16);
                    if (cp < 0x80) raw[rj++] = (char)cp;
                    else if (cp < 0x800 && rj + 2 < sizeof(raw)) {
                        raw[rj++] = (char)(0xC0 | (cp >> 6));
                        raw[rj++] = (char)(0x80 | (cp & 0x3F));
                    }
                    p += 4;
                } else raw[rj++] = *p;
                p++;
            } else {
                raw[rj++] = *p++;
            }
        }
        raw[rj] = 0;
        if (strcasestr(raw, "<!doctype") || strcasestr(raw, "<html")) {
            char clean[512];
            strip_html_readable(raw, clean, sizeof(clean));
            pos += (size_t)snprintf(out + pos, max - pos, "%s ", clean);
        } else {
            pos += (size_t)snprintf(out + pos, max - pos, "%s\n", raw);
        }
    }
}

typedef struct {
    int is_app;             /* 0 = discussion, 1 = saved app */
    char title[192];
    char snippet[960];
    TokFreq *toks;
    int ntoks;
    int doclen;
    TokFreq title_toks[32];
    int ntitle_toks;
    double score;
} RetDoc;

static int cmp_ret_doc(const void *a, const void *b) {
    const RetDoc *da = (const RetDoc *)a;
    const RetDoc *db = (const RetDoc *)b;
    if (db->score > da->score) return 1;
    if (db->score < da->score) return -1;
    return 0;
}

static void handle_retrieve(int fd, const char *body) {
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);

    char query[1024] = {0}, exclude_id[128] = {0};
    json_get_string(body, "query", query, sizeof(query));
    json_get_string(body, "excludeId", exclude_id, sizeof(exclude_id));

    TokFreq qtoks[64];
    int nq = tokenize_text(query, qtoks, 64);
    if (nq == 0) {
        send_json(fd, 200, "{\"context\":\"\",\"sources\":[],\"elapsedMs\":0}");
        return;
    }

    int wants_code = query_wants_code_library(query);
    RetDoc *docs = calloc(128, sizeof(RetDoc));
    int ndocs = 0;

    /* 1. Scan past discussions */
    DIR *d = opendir(g_disc_dir);
    if (d) {
        struct dirent *de;
        while ((de = readdir(d)) != NULL && ndocs < 96) {
            size_t l = strlen(de->d_name);
            if (l <= 5 || strcmp(de->d_name + l - 5, ".json") != 0 || de->d_name[0] == '.') continue;
            char id_from_file[128] = {0};
            strncpy(id_from_file, de->d_name, l - 5 < sizeof(id_from_file) - 1 ? l - 5 : sizeof(id_from_file) - 1);
            if (exclude_id[0] && strcmp(id_from_file, exclude_id) == 0) continue;

            char p[700];
            snprintf(p, sizeof(p), "%s/%s", g_disc_dir, de->d_name);
            char *txt = read_file_all(p, NULL);
            if (!txt) continue;

            RetDoc *rd = &docs[ndocs];
            rd->is_app = 0;
            json_get_string(txt, "title", rd->title, sizeof(rd->title));
            if (!rd->title[0]) strncpy(rd->title, id_from_file, sizeof(rd->title) - 1);

            char summary[512] = {0};
            json_get_string(txt, "summary", summary, sizeof(summary));

            char msgtxt[3072] = {0};
            extract_discussion_text(txt, msgtxt, sizeof(msgtxt));
            free(txt);

            /* Build searchable text (title + summary + messages) */
            char combined[4096];
            snprintf(combined, sizeof(combined), "%s %s %s", rd->title, summary, msgtxt);
            rd->toks = calloc(MAX_TOKS, sizeof(TokFreq));
            rd->ntoks = tokenize_text(combined, rd->toks, MAX_TOKS);
            rd->ntitle_toks = tokenize_text(rd->title, rd->title_toks, 32);
            for (int i = 0; i < rd->ntoks; i++) rd->doclen += rd->toks[i].tf;

            /* Build concise snippet: prefer summary + short message excerpt */
            if (summary[0]) {
                snprintf(rd->snippet, sizeof(rd->snippet), "Discussion \"%s\" (résumé) : %s", rd->title, summary);
            } else {
                char short_msg[420];
                strncpy(short_msg, msgtxt, sizeof(short_msg) - 1);
                short_msg[sizeof(short_msg) - 1] = 0;
                snprintf(rd->snippet, sizeof(rd->snippet), "Discussion \"%s\" : %s", rd->title, short_msg);
            }
            if (rd->ntoks > 0) ndocs++;
            else { free(rd->toks); rd->toks = NULL; }
        }
        closedir(d);
    }

    /* 2. Scan saved apps in /home/ia/Projets/*.html */
    DIR *ad = opendir(g_proj_dir);
    if (ad) {
        struct dirent *de;
        while ((de = readdir(ad)) != NULL && ndocs < 128) {
            size_t l = strlen(de->d_name);
            if (l <= 5 || strcmp(de->d_name + l - 5, ".html") != 0 || de->d_name[0] == '.') continue;
            char p[700];
            snprintf(p, sizeof(p), "%s/%s", g_proj_dir, de->d_name);
            size_t flen = 0;
            char *html = read_file_all(p, &flen);
            if (!html) continue;

            RetDoc *rd = &docs[ndocs];
            rd->is_app = 1;
            strncpy(rd->title, de->d_name, l - 5 < sizeof(rd->title) - 1 ? l - 5 : sizeof(rd->title) - 1);
            rd->title[l - 5 < sizeof(rd->title) - 1 ? l - 5 : sizeof(rd->title) - 1] = 0;

            char readable[1024];
            strip_html_readable(html, readable, sizeof(readable));
            char combined[1400];
            snprintf(combined, sizeof(combined), "%s %s %s", rd->title, rd->title, readable);
            rd->toks = calloc(MAX_TOKS, sizeof(TokFreq));
            rd->ntoks = tokenize_text(combined, rd->toks, MAX_TOKS);
            rd->ntitle_toks = tokenize_text(rd->title, rd->title_toks, 32);
            for (int i = 0; i < rd->ntoks; i++) rd->doclen += rd->toks[i].tf;

            /* Trimmed code example (fits inside shared retrieval cap) */
            char trimmed[820];
            size_t cp = flen < sizeof(trimmed) - 1 ? flen : sizeof(trimmed) - 1;
            memcpy(trimmed, html, cp);
            trimmed[cp] = 0;
            snprintf(rd->snippet, sizeof(rd->snippet), "Exemple d'appli enregistrée \"%s.html\" :\n%s%s",
                     rd->title, trimmed, flen >= sizeof(trimmed) - 1 ? "\n<!-- ... -->" : "");
            free(html);
            if (rd->ntoks > 0) ndocs++;
            else { free(rd->toks); rd->toks = NULL; }
        }
        closedir(ad);
    }

    /* 3. Compute BM25 scores */
    double avgdl = 1.0;
    if (ndocs > 0) {
        long tot = 0;
        for (int i = 0; i < ndocs; i++) tot += docs[i].doclen;
        avgdl = (double)tot / (double)ndocs;
        if (avgdl < 1.0) avgdl = 1.0;
    }

    const double k1 = 1.5, b = 0.75;
    for (int i = 0; i < ndocs; i++) {
        double sc = 0.0;
        int matched = 0;
        int title_hit = 0;
        for (int q = 0; q < nq; q++) {
            int df = 0;
            for (int j = 0; j < ndocs; j++) {
                for (int t = 0; t < docs[j].ntoks; t++) {
                    if (strcmp(docs[j].toks[t].w, qtoks[q].w) == 0) { df++; break; }
                }
            }
            if (df == 0) continue;
            int tf = 0;
            for (int t = 0; t < docs[i].ntoks; t++) {
                if (strcmp(docs[i].toks[t].w, qtoks[q].w) == 0) { tf = docs[i].toks[t].tf; break; }
            }
            if (tf == 0) continue;
            matched++;
            double idf = log(1.0 + ((double)ndocs - (double)df + 0.5) / ((double)df + 0.5)) + 0.5;
            sc += idf * ((double)tf * (k1 + 1.0)) / ((double)tf + k1 * (1.0 - b + b * ((double)docs[i].doclen / avgdl)));

            for (int t = 0; t < docs[i].ntitle_toks; t++) {
                if (strcmp(docs[i].title_toks[t].w, qtoks[q].w) == 0) { title_hit = 1; break; }
            }
        }
        if (title_hit) sc *= 1.8;
        if (docs[i].is_app && (wants_code || title_hit)) sc *= 1.5;
        docs[i].score = (matched > 0) ? sc : 0.0;
    }

    if (ndocs > 1) qsort(docs, (size_t)ndocs, sizeof(RetDoc), cmp_ret_doc);

    /* 4. Select top 1-2 snippets passing threshold within MAX_RET_BYTES total */
    char ctx[MAX_RET_BYTES + 64] = {0};
    size_t cpos = 0;
    char sources_json[1024] = "[";
    size_t spos = 1;
    int picked = 0;

    for (int i = 0; i < ndocs && picked < 2; i++) {
        if (docs[i].score < 0.85) break;
        size_t rem = (cpos < MAX_RET_BYTES) ? (MAX_RET_BYTES - cpos) : 0;
        if (rem < 80) break;
        size_t slen = strlen(docs[i].snippet);
        if (picked > 0 && cpos + 2 < MAX_RET_BYTES) {
            ctx[cpos++] = '\n'; ctx[cpos++] = '\n';
            rem = MAX_RET_BYTES - cpos;
        }
        size_t take = slen < rem ? slen : rem;
        /* Avoid splitting multi-byte UTF-8 */
        while (take > 0 && ((unsigned char)docs[i].snippet[take] & 0xC0) == 0x80) take--;
        memcpy(ctx + cpos, docs[i].snippet, take);
        cpos += take;
        ctx[cpos] = 0;

        char etitle[384];
        json_escape(docs[i].title, etitle, sizeof(etitle));
        spos += (size_t)snprintf(sources_json + spos, sizeof(sources_json) - spos,
            "%s{\"type\":\"%s\",\"title\":\"%s\",\"score\":%.2f}",
            picked ? "," : "", docs[i].is_app ? "app" : "discussion", etitle, docs[i].score);
        picked++;
    }
    snprintf(sources_json + spos, sizeof(sources_json) - spos, "]");

    for (int i = 0; i < ndocs; i++) free(docs[i].toks);
    free(docs);

    clock_gettime(CLOCK_MONOTONIC, &t1);
    double ms = (double)(t1.tv_sec - t0.tv_sec) * 1000.0 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;

    char ectx[MAX_RET_BYTES * 2 + 128];
    json_escape(ctx, ectx, sizeof(ectx));
    char *out = malloc(strlen(ectx) + strlen(sources_json) + 128);
    snprintf(out, strlen(ectx) + strlen(sources_json) + 128,
        "{\"context\":\"%s\",\"sources\":%s,\"elapsedMs\":%.2f}", ectx, sources_json, ms);
    send_json(fd, 200, out);
    free(out);
}

/* ---------- Client request router ---------- */

static void handle_client(int fd) {
    char *req = malloc(MAX_BODY + 8192);
    if (!req) { close(fd); return; }
    size_t total = 0, hdr_end = 0, content_len = 0;

    while (total < 8191) {
        ssize_t n = read(fd, req + total, 8191 - total);
        if (n <= 0) break;
        total += (size_t)n;
        req[total] = 0;
        char *p = strstr(req, "\r\n\r\n");
        if (p) {
            hdr_end = (size_t)(p - req) + 4;
            char *cl = strcasestr(req, "Content-Length:");
            if (cl && cl < p) content_len = (size_t)strtoul(cl + 15, NULL, 10);
            break;
        }
    }
    if (hdr_end == 0) { free(req); close(fd); return; }
    if (content_len > MAX_BODY) content_len = MAX_BODY;
    while (total < hdr_end + content_len) {
        ssize_t n = read(fd, req + total, (hdr_end + content_len) - total);
        if (n <= 0) break;
        total += (size_t)n;
    }
    req[total] = 0;

    char method[16] = {0}, raw_path[1024] = {0};
    sscanf(req, "%15s %1023s", method, raw_path);
    char *qmark = strchr(raw_path, '?');
    char query[512] = {0};
    if (qmark) { strncpy(query, qmark + 1, sizeof(query) - 1); *qmark = 0; }
    const char *body = req + hdr_end;
    size_t blen = total > hdr_end ? total - hdr_end : 0;

    if (strcmp(method, "GET") == 0 && strcmp(raw_path, "/api/status") == 0) {
        int ready = check_llama_ready();
        char kb[16] = "fr";
        get_keyboard(kb, sizeof(kb));
        char cp[700];
        snprintf(cp, sizeof(cp), "%s/prefix.bin", g_cache_dir);
        int has_cache = (access(cp, R_OK) == 0);
        char out[320];
        snprintf(out, sizeof(out),
            "{\"ready\":%s,\"version\":\"Azatoth 0.1.5 mini\",\"model\":\"LFM3 1.7B Frontend Coder\",\"keyboard\":\"%s\",\"cacheExists\":%s}",
            ready ? "true" : "false", kb, has_cache ? "true" : "false");
        send_json(fd, 200, out);
    } else if (strcmp(method, "POST") == 0 && strcmp(raw_path, "/api/chat") == 0) {
        proxy_chat(fd, body, blen);
    } else if (strcmp(method, "POST") == 0 && strcmp(raw_path, "/api/cache/save") == 0) {
        proxy_slot_action(fd, "save");
    } else if (strcmp(method, "POST") == 0 && strcmp(raw_path, "/api/cache/restore") == 0) {
        proxy_slot_action(fd, "restore");
    } else if (strcmp(method, "POST") == 0 && strcmp(raw_path, "/api/retrieve") == 0) {
        handle_retrieve(fd, body);
    } else if (strcmp(method, "GET") == 0 && strcmp(raw_path, "/api/memory") == 0) {
        size_t mlen = 0;
        char *m = read_file_all(g_mem_file, &mlen);
        if (m) {
            if (mlen > MAX_MEM_BYTES) mlen = MAX_MEM_BYTES;
            send_response(fd, 200, "OK", "text/plain; charset=utf-8", m, mlen);
            free(m);
        } else {
            send_response(fd, 200, "OK", "text/plain; charset=utf-8", "", 0);
        }
    } else if (strcmp(method, "POST") == 0 && strcmp(raw_path, "/api/memory") == 0) {
        ensure_dir(g_proj_dir);
        size_t wlen = blen > MAX_MEM_BYTES ? MAX_MEM_BYTES : blen;
        while (wlen > 0 && ((unsigned char)body[wlen] & 0xC0) == 0x80) wlen--;
        char tmp[600];
        snprintf(tmp, sizeof(tmp), "%s.tmp", g_mem_file);
        FILE *f = fopen(tmp, "wb");
        if (f) {
            if (wlen > 0) fwrite(body, 1, wlen, f);
            fclose(f);
            rename(tmp, g_mem_file);
            char out[64];
            snprintf(out, sizeof(out), "{\"ok\":true,\"bytes\":%zu}", wlen);
            send_json(fd, 200, out);
        } else {
            send_json(fd, 500, "{\"erreur\":\"Impossible d'enregistrer la mémoire\"}");
        }
    } else if (strcmp(method, "GET") == 0 && strcmp(raw_path, "/api/discussions") == 0) {
        handle_list_discussions(fd);
    } else if (strncmp(raw_path, "/api/discussions/", 17) == 0) {
        char dec[128], id[128], p[700];
        url_decode(raw_path + 17, dec, sizeof(dec));
        sanitize_id(dec, id, sizeof(id));
        if (!id[0]) { send_json(fd, 400, "{\"erreur\":\"Identifiant invalide\"}"); }
        else {
            ensure_dir(g_disc_dir);
            snprintf(p, sizeof(p), "%s/%s.json", g_disc_dir, id);
            if (strcmp(method, "GET") == 0) {
                serve_file(fd, p);
            } else if (strcmp(method, "POST") == 0) {
                char tmp[720];
                snprintf(tmp, sizeof(tmp), "%s.tmp", p);
                FILE *f = fopen(tmp, "wb");
                if (f) {
                    fwrite(body, 1, blen, f);
                    fclose(f);
                    rename(tmp, p);
                    send_json(fd, 200, "{\"ok\":true}");
                } else {
                    send_json(fd, 500, "{\"erreur\":\"Écriture impossible\"}");
                }
            } else if (strcmp(method, "DELETE") == 0) {
                ensure_dir(g_trash_dir);
                char tp[720];
                snprintf(tp, sizeof(tp), "%s/%ld-%s.json", g_trash_dir, (long)time(NULL), id);
                rename(p, tp);
                send_json(fd, 200, "{\"ok\":true}");
            } else {
                send_response(fd, 405, "Method Not Allowed", "text/plain", "Method Not Allowed", 18);
            }
        }
    } else if (strcmp(raw_path, "/api/power") == 0) {
        handle_power(fd, method, query);
    } else if (strcmp(method, "GET") == 0 && strcmp(raw_path, "/api/clipboard") == 0) {
        handle_get_clipboard(fd);
    } else if (strcmp(method, "POST") == 0 && strcmp(raw_path, "/api/clipboard") == 0) {
        set_clipboard(body, blen);
        send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(raw_path, "/api/keyboard") == 0) {
        char kb[16] = "fr";
        if (strstr(body, "\"us\"") || strcmp(body, "us") == 0) strcpy(kb, "us");
        else if (strstr(body, "\"es\"") || strcmp(body, "es") == 0) strcpy(kb, "es");
        apply_keyboard(kb);
        char out[64];
        snprintf(out, sizeof(out), "{\"ok\":true,\"keyboard\":\"%s\"}", kb);
        send_json(fd, 200, out);
    } else if (strcmp(method, "POST") == 0 && strcmp(raw_path, "/api/test") == 0) {
        char name_raw[128] = "Apercu", name[128] = "Apercu";
        char *np = strstr(query, "name=");
        if (np) { url_decode(np + 5, name_raw, sizeof(name_raw)); sanitize_name(name_raw, name, sizeof(name)); }
        FILE *f = fopen("/tmp/azatoth-test.html", "wb");
        if (f) { fwrite(body, 1, blen, f); fclose(f); }
        char title[160], url[128];
        snprintf(title, sizeof(title), "Test - %s", name);
        snprintf(url, sizeof(url), "http://127.0.0.1:%d/preview/test.html?t=%ld", LISTEN_PORT, (long)time(NULL));
        spawn_app_window(title, url);
        send_json(fd, 200, "{\"ok\":true}");
    } else if (strcmp(method, "POST") == 0 && strcmp(raw_path, "/api/save") == 0) {
        char name_raw[128] = "Application", name[128] = "Application";
        char *np = strstr(query, "name=");
        if (np) { url_decode(np + 5, name_raw, sizeof(name_raw)); sanitize_name(name_raw, name, sizeof(name)); }
        ensure_dir(g_proj_dir);
        ensure_dir(g_bureau_dir);
        char html_path[700], desk_path[700];
        snprintf(html_path, sizeof(html_path), "%s/%s.html", g_proj_dir, name);
        FILE *f = fopen(html_path, "wb");
        if (!f) { send_json(fd, 500, "{\"erreur\":\"Impossible d'écrire le fichier\"}"); }
        else {
            fwrite(body, 1, blen, f);
            fclose(f);
            snprintf(desk_path, sizeof(desk_path), "%s/%s.desktop", g_bureau_dir, name);
            FILE *df = fopen(desk_path, "w");
            if (df) {
                fprintf(df,
                    "[Desktop Entry]\n"
                    "Type=Application\n"
                    "Name=%s\n"
                    "Exec=/usr/local/bin/azatoth-open-app --file \"%s\" --title \"%s\"\n"
                    "Icon=applications-internet\n"
                    "Terminal=false\n",
                    name, html_path, name);
                fclose(df);
                chmod(desk_path, 0755);
            }
            char esc[256], out[384];
            json_escape(name, esc, sizeof(esc));
            snprintf(out, sizeof(out), "{\"ok\":true,\"name\":\"%s\"}", esc);
            send_json(fd, 200, out);
        }
    } else if (strcmp(method, "GET") == 0 && strcmp(raw_path, "/api/apps") == 0) {
        DIR *d = opendir(g_proj_dir);
        char *out = malloc(65536);
        size_t pos = 0;
        pos += (size_t)snprintf(out + pos, 65536 - pos, "[");
        int first = 1;
        if (d) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL) {
                size_t l = strlen(de->d_name);
                if (l > 5 && strcmp(de->d_name + l - 5, ".html") == 0 && de->d_name[0] != '.') {
                    char nm[256], esc[300];
                    strncpy(nm, de->d_name, l - 5); nm[l - 5] = 0;
                    json_escape(nm, esc, sizeof(esc));
                    pos += (size_t)snprintf(out + pos, 65536 - pos, "%s\"%s\"", first ? "" : ",", esc);
                    first = 0;
                }
            }
            closedir(d);
        }
        pos += (size_t)snprintf(out + pos, 65536 - pos, "]");
        send_json(fd, 200, out);
        free(out);
    } else if (strcmp(method, "GET") == 0 && strcmp(raw_path, "/api/documents") == 0) {
        ensure_dir(g_docs_dir);
        DIR *d = opendir(g_docs_dir);
        char *out = malloc(65536);
        size_t pos = 0;
        pos += (size_t)snprintf(out + pos, 65536 - pos, "[");
        int first = 1;
        if (d) {
            struct dirent *de;
            while ((de = readdir(d)) != NULL) {
                size_t l = strlen(de->d_name);
                if (l > 5 && strcmp(de->d_name + l - 5, ".html") == 0 && de->d_name[0] != '.') {
                    char nm[256], esc[300];
                    strncpy(nm, de->d_name, l - 5); nm[l - 5] = 0;
                    json_escape(nm, esc, sizeof(esc));
                    pos += (size_t)snprintf(out + pos, 65536 - pos, "%s\"%s\"", first ? "" : ",", esc);
                    first = 0;
                }
            }
            closedir(d);
        }
        pos += (size_t)snprintf(out + pos, 65536 - pos, "]");
        send_json(fd, 200, out);
        free(out);
    } else if (strncmp(raw_path, "/api/documents/", 15) == 0) {
        char dec[128], name[128], p[700];
        url_decode(raw_path + 15, dec, sizeof(dec));
        sanitize_name(dec, name, sizeof(name));
        ensure_dir(g_docs_dir);
        snprintf(p, sizeof(p), "%s/%s.html", g_docs_dir, name);
        if (strcmp(method, "GET") == 0) {
            serve_file(fd, p);
        } else if (strcmp(method, "POST") == 0) {
            FILE *f = fopen(p, "wb");
            if (f) { fwrite(body, 1, blen, f); fclose(f); send_json(fd, 200, "{\"ok\":true}"); }
            else send_json(fd, 500, "{\"erreur\":\"écriture impossible\"}");
        } else if (strcmp(method, "DELETE") == 0) {
            ensure_dir(g_trash_dir);
            char tp[700];
            snprintf(tp, sizeof(tp), "%s/%ld-%s.html", g_trash_dir, (long)time(NULL), name);
            rename(p, tp);
            send_json(fd, 200, "{\"ok\":true}");
        }
    } else if (strcmp(method, "GET") == 0 && strcmp(raw_path, "/preview/test.html") == 0) {
        serve_file(fd, "/tmp/azatoth-test.html");
    } else if (strcmp(method, "GET") == 0 && strncmp(raw_path, "/app/", 5) == 0) {
        char dec[256], name[256], p[700];
        url_decode(raw_path + 5, dec, sizeof(dec));
        sanitize_name(dec, name, sizeof(name));
        snprintf(p, sizeof(p), "%s/%s", g_proj_dir, name);
        serve_file(fd, p);
    } else if (strcmp(method, "GET") == 0) {
        char rel[512] = "index.html";
        if (strcmp(raw_path, "/") != 0) {
            if (strstr(raw_path, "..")) { send_response(fd, 403, "Forbidden", "text/plain", "Forbidden", 9); free(req); close(fd); return; }
            strncpy(rel, raw_path[0] == '/' ? raw_path + 1 : raw_path, sizeof(rel) - 1);
        }
        char p[1024];
        snprintf(p, sizeof(p), "%s/%s", g_web_dir, rel);
        serve_file(fd, p);
    } else {
        send_response(fd, 405, "Method Not Allowed", "text/plain", "Method Not Allowed", 18);
    }

    free(req);
    close(fd);
}

static void *client_thread(void *arg) {
    int fd = *(int *)arg;
    free(arg);
    handle_client(fd);
    return NULL;
}

int main(void) {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);
    const char *home = getenv("HOME");
    if (home && home[0]) strncpy(g_home_dir, home, sizeof(g_home_dir) - 1);
    const char *wd = getenv("AZATOTH_WEB");
    if (wd && wd[0]) strncpy(g_web_dir, wd, sizeof(g_web_dir) - 1);

    snprintf(g_proj_dir, sizeof(g_proj_dir), "%s/Projets", g_home_dir);
    snprintf(g_docs_dir, sizeof(g_docs_dir), "%s/Projets/Documents", g_home_dir);
    snprintf(g_trash_dir, sizeof(g_trash_dir), "%s/Projets/Corbeille", g_home_dir);
    snprintf(g_disc_dir, sizeof(g_disc_dir), "%s/Projets/.discussions", g_home_dir);
    snprintf(g_cache_dir, sizeof(g_cache_dir), "%s/Projets/.cache-ia", g_home_dir);
    snprintf(g_mem_file, sizeof(g_mem_file), "%s/Projets/.memoire.txt", g_home_dir);
    snprintf(g_bureau_dir, sizeof(g_bureau_dir), "%s/Bureau", g_home_dir);
    ensure_dir(g_proj_dir);
    ensure_dir(g_docs_dir);
    ensure_dir(g_trash_dir);
    ensure_dir(g_disc_dir);
    ensure_dir(g_cache_dir);
    ensure_dir(g_bureau_dir);

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in sa = {0};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(LISTEN_PORT);
    inet_pton(AF_INET, "127.0.0.1", &sa.sin_addr);
    if (bind(srv, (struct sockaddr *)&sa, sizeof(sa)) < 0 || listen(srv, 32) < 0) {
        perror("azatoth-server bind/listen");
        return 1;
    }

    for (;;) {
        int cfd = accept(srv, NULL, NULL);
        if (cfd < 0) continue;
        int *pfd = malloc(sizeof(int));
        *pfd = cfd;
        pthread_t th;
        if (pthread_create(&th, NULL, client_thread, pfd) == 0) pthread_detach(th);
        else { close(cfd); free(pfd); }
    }
}
