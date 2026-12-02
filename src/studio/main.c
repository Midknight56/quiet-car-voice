#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <openssl/evp.h>
#include <openssl/sha.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "model.h"

enum { client_limit = 16, header_limit = 8192, frame_limit = 512 };
static pthread_mutex_t model_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t clients_lock = PTHREAD_MUTEX_INITIALIZER;
static unsigned clients;
static const char *approved_path;

struct request {
    char head[header_limit];
    char *method, *path, *host, *origin, *upgrade, *connection, *key, *version;
    uint32_t length;
};

static bool send_all(int fd, const void *buffer, size_t size)
{
    const unsigned char *p = buffer;
    while (size) {
        ssize_t sent = send(fd, p, size, 0);
        if (sent < 0 && errno == EINTR) continue;
        if (sent <= 0) return false;
        p += sent;
        size -= sent;
    }
    return true;
}

static bool receive_all(int fd, void *buffer, size_t size)
{
    unsigned char *p = buffer;
    while (size) {
        ssize_t count = recv(fd, p, size, 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        p += count;
        size -= count;
    }
    return true;
}

static bool http_send(int fd, const char *status, const char *type, const char *extra,
                      const char *body, size_t size)
{
    char head[768];
    int length = snprintf(head, sizeof head,
        "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Cache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\n"
        "Connection: close\r\n%s\r\n", status, type, size, extra);
    return length > 0 && (size_t)length < sizeof head &&
           send_all(fd, head, (size_t)length) && send_all(fd, body, size);
}

static void http_text(int fd, const char *status, const char *body)
{
    (void)http_send(fd, status, "text/plain; charset=utf-8", "", body, strlen(body));
}

static bool set_header(char **field, char *value)
{
    if (*field || !*value) return false;
    *field = value;
    return true;
}

static bool read_request(int fd, struct request *req)
{
    size_t used;
    for (used = 0; used < sizeof req->head - 1; ++used) {
        if (!receive_all(fd, req->head + used, 1) || req->head[used] == '\0') return false;
        if (used >= 3 && !memcmp(req->head + used - 3, "\r\n\r\n", 4)) break;
    }
    if (used >= sizeof req->head - 1) return false;
    req->head[used + 1] = '\0';
    char *rest;
    char *line = strtok_r(req->head, "\r\n", &rest);
    char *tokens;
    if (!line) return false;
    req->method = strtok_r(line, " ", &tokens);
    req->path = strtok_r(NULL, " ", &tokens);
    char *version = strtok_r(NULL, " ", &tokens);
    if (!req->method || !req->path || !version || strcmp(version, "HTTP/1.1") ||
        strtok_r(NULL, " ", &tokens)) return false;

    bool have_length = false;
    while ((line = strtok_r(NULL, "\r\n", &rest))) {
        char *value = strchr(line, ':');
        if (!value) return false;
        *value++ = '\0';
        while (*value == ' ' || *value == '\t') ++value;
        char *end = value + strlen(value);
        while (end > value && (end[-1] == ' ' || end[-1] == '\t')) *--end = '\0';

        char **field = NULL;
        if (!strcasecmp(line, "Host")) field = &req->host;
        else if (!strcasecmp(line, "Origin")) field = &req->origin;
        else if (!strcasecmp(line, "Upgrade")) field = &req->upgrade;
        else if (!strcasecmp(line, "Connection")) field = &req->connection;
        else if (!strcasecmp(line, "Sec-WebSocket-Key")) field = &req->key;
        else if (!strcasecmp(line, "Sec-WebSocket-Version")) field = &req->version;
        else if (!strcasecmp(line, "Content-Length")) {
            const char *digits = value;
            if (have_length || !studio_number(&digits, STUDIO_DESIGN_LIMIT, &req->length) || *digits)
                return false;
            have_length = true;
        } else if (!strcasecmp(line, "Transfer-Encoding")) return false;
        if (field && !set_header(field, value)) return false;
    }
    return req->host != NULL;
}

static bool same_origin(const struct request *req)
{
    return req->origin && !strncmp(req->origin, "http://", 7) &&
           !strcasecmp(req->origin + 7, req->host);
}

static bool private_host(const char *host)
{
    size_t name = strcspn(host, ":");
    if (!((name == 9 && !strncasecmp(host, "localhost", name)) ||
          (name == 9 && !strncmp(host, "127.0.0.1", name))))
        return false;
    if (!host[name]) return true;
    const char *port = host + name + 1;
    uint32_t number;
    return studio_number(&port, 65535, &number) && number && !*port;
}

static bool token_present(const char *header, const char *token)
{
    if (!header) return false;
    size_t wanted = strlen(token);
    const char *p = header;
    while (*p) {
        p += strspn(p, " \t,");
        size_t length = strcspn(p, " \t,");
        if (length == wanted && !strncasecmp(p, token, wanted)) return true;
        p += length;
    }
    return false;
}

static bool websocket_start(int fd, const struct request *req)
{
    if (!same_origin(req) || req->length || !req->version || strcmp(req->version, "13") ||
        !req->upgrade || strcasecmp(req->upgrade, "websocket") ||
        !token_present(req->connection, "Upgrade") || !req->key || strlen(req->key) != 24 ||
        strspn(req->key, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/") != 22 ||
        strcmp(req->key + 22, "=="))
        return false;

    char seed[64], accept[32], response[192];
    unsigned char digest[SHA_DIGEST_LENGTH];
    int length = snprintf(seed, sizeof seed, "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", req->key);
    SHA1((const unsigned char *)seed, (size_t)length, digest);
    EVP_EncodeBlock((unsigned char *)accept, digest, sizeof digest);
    length = snprintf(response, sizeof response, "HTTP/1.1 101 Switching Protocols\r\n"
                      "Upgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n",
                      accept);
    return send_all(fd, response, (size_t)length);
}

static bool frame_send(int fd, unsigned opcode, const char *body, size_t length)
{
    unsigned char head[4] = { 0x80 | opcode, length < 126 ? length : 126, length >> 8, length };
    return send_all(fd, head, length < 126 ? 2 : 4) && send_all(fd, body, length);
}

static bool frame_read(int fd, unsigned *opcode, char body[frame_limit + 1], size_t *size)
{
    unsigned char head[2], mask[4];
    if (!receive_all(fd, head, sizeof head) || !(head[1] & 0x80) || (head[0] & 0xf0) != 0x80)
        return false;
    *opcode = head[0] & 0x0f;
    size_t length = head[1] & 0x7f;
    if (length == 127 || (*opcode >= 8 && length >= 126)) return false;
    if (length == 126) {
        if (!receive_all(fd, head, sizeof head)) return false;
        length = 256u * head[0] + head[1];
        if (length < 126) return false;
    }
    if (length > frame_limit || !receive_all(fd, mask, sizeof mask) ||
        !receive_all(fd, body, length)) return false;
    for (size_t i = 0; i < length; ++i) body[i] = (char)((unsigned char)body[i] ^ mask[i % 4]);
    body[length] = '\0';
    *size = length;
    return true;
}

static void websocket(int fd)
{
    unsigned opcode;
    char body[frame_limit + 1];
    size_t length;
    while (frame_read(fd, &opcode, body, &length)) {
        if (opcode == 8) {
            (void)frame_send(fd, 8, body, length);
            return;
        }
        if (opcode == 9) {
            if (!frame_send(fd, 10, body, length)) return;
            continue;
        }
        if (opcode == 10) continue;
        if (opcode != 1 || memchr(body, 0, length)) break;
        if (!strcmp(body, "ping")) continue;
        if (!strncmp(body, "hold ", 5)) {
            const char *id = body + 5;
            uint32_t value;
            if (!studio_number(&id, UINT32_MAX, &value) || !value || *id) return;
            pthread_mutex_lock(&model_lock);
            bool held = studio_hold(value);
            pthread_mutex_unlock(&model_lock);
            if (!held && !frame_send(fd, 1, "released", 8)) return;
            continue;
        }

        studio_drive drive;
        char why[192];
        if (!studio_parse_drive(body, &drive)) {
            const char *error = "error Invalid vehicle controls";
            if (!frame_send(fd, 1, error, strlen(error))) return;
            continue;
        }
        pthread_mutex_lock(&model_lock);
        bool ok = studio_drive_update(&drive, why, sizeof why);
        pthread_mutex_unlock(&model_lock);
        int written = ok ? snprintf(body, sizeof body, "ok %u", drive.id) :
                           snprintf(body, sizeof body, "error %s", why);
        if (!frame_send(fd, 1, body, (size_t)written)) return;
    }
}

static void serve_asset(int fd, const char *path, const char *type)
{
    FILE *file = fopen(path, "rb");
    if (!file) {
        http_text(fd, "404 Not Found", "Page file unavailable");
        return;
    }
    char body[16384];
    size_t size = fread(body, 1, sizeof body, file);
    bool valid = feof(file) && !ferror(file);
    fclose(file);
    if (!valid) http_text(fd, "500 Internal Server Error", "Could not read the page file");
    else (void)http_send(fd, "200 OK", type, "", body, size);
}

static void serve_generated(int fd, bool sheet)
{
    studio_output out = {0};
    pthread_mutex_lock(&model_lock);
    if (sheet) studio_sheet(&out);
    else studio_status(&out);
    pthread_mutex_unlock(&model_lock);
    if (out.overflow) {
        http_text(fd, "500 Internal Server Error", "Could not complete the response");
        return;
    }
    const char *extra = sheet ? "Content-Disposition: attachment; filename=quiet-car-voice.csv\r\n" : "";
    const char *type = sheet ? "text/csv; charset=utf-8" : "application/json; charset=utf-8";
    (void)http_send(fd, "200 OK", type, extra, out.data, out.used);
}

static void serve_approval(int fd, const struct request *req)
{
    if (!same_origin(req)) {
        http_text(fd, "403 Forbidden", "Use the designer page to submit a design");
        return;
    }
    char body[STUDIO_DESIGN_LIMIT], why[256];
    if (!receive_all(fd, body, req->length)) return;
    pthread_mutex_lock(&model_lock);
    bool ok = studio_approve(body, req->length, why, sizeof why);
    pthread_mutex_unlock(&model_lock);
    http_text(fd, ok ? "200 OK" : "422 Unprocessable Content", ok ? "Design saved for the engine" : why);
}

static void route(int fd)
{
    struct request req = {0};
    if (!read_request(fd, &req)) {
        http_text(fd, "400 Bad Request", "Invalid request");
        return;
    }
    if (!private_host(req.host)) {
        http_text(fd, "403 Forbidden", "Use the local port forward");
        return;
    }
    if (!strcmp(req.method, "POST") && !strcmp(req.path, "/design")) {
        serve_approval(fd, &req);
        return;
    }
    if (strcmp(req.method, "GET") || req.length) {
        http_text(fd, "405 Method Not Allowed", "Request method unavailable");
        return;
    }
    if (!strcmp(req.path, "/ws")) {
        if (websocket_start(fd, &req)) websocket(fd);
        else http_text(fd, "400 Bad Request", "Invalid WebSocket request");
    } else if (!strcmp(req.path, "/status") || !strcmp(req.path, "/sheet.csv")) {
        serve_generated(fd, !strcmp(req.path, "/sheet.csv"));
    } else {
        static const struct { const char *url, *file, *type; } assets[] = {
            { "/", "index.html", "text/html; charset=utf-8" },
            { "/studio.css", "studio.css", "text/css; charset=utf-8" },
            { "/studio.js", "studio.js", "text/javascript; charset=utf-8" },
            { "/preset/glass", "glass.design", "text/plain; charset=utf-8" },
            { "/preset/city", "city.design", "text/plain; charset=utf-8" },
            { "/approved", NULL, "text/plain; charset=utf-8" }
        };
        for (size_t i = 0; i < sizeof assets / sizeof assets[0]; ++i) {
            if (strcmp(req.path, assets[i].url)) continue;
            serve_asset(fd, assets[i].file ? assets[i].file : approved_path, assets[i].type);
            return;
        }
        http_text(fd, "404 Not Found", "Page unavailable");
    }
}


static void *serve(void *data)
{
    int fd = (int)(intptr_t)data;
    const struct timeval timeout = { .tv_sec = 5 };
    if (!setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout) &&
        !setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout))
        route(fd);
    close(fd);
    pthread_mutex_lock(&clients_lock);
    --clients;
    pthread_mutex_unlock(&clients_lock);
    return NULL;
}

int main(int argc, char **argv)
{
    uint32_t port;
    const char *text = argc > 1 ? argv[1] : "";
    if (argc != 6 || !studio_number(&text, 65535, &port) || *text || !port) {
        fputs("Usage: avas-studio PORT ASSETS APPROVED ENGINE_CAPTURE GUARD_CAPTURE\n", stderr);
        return 2;
    }
    if (chdir(argv[2])) { perror("Studio asset folder"); return 1; }
    approved_path = argv[3];
    const char *problem = studio_init(approved_path, argv[4], argv[5]);
    if (problem) { fprintf(stderr, "Studio design: %s\n", problem); return 1; }
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) { perror("Studio signal setup"); return 1; }

    int listener = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in address = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port),
                                   .sin_addr.s_addr = htonl(INADDR_ANY) };
    const int yes = 1;
    if (listener < 0 || setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes) ||
        bind(listener, (struct sockaddr *)&address, sizeof address) || listen(listener, client_limit)) {
        perror("Studio listen");
        return 1;
    }
    printf("Studio listening on %u\n", port);
    fflush(stdout);
    for (;;) {
        int fd = accept(listener, NULL, NULL);
        if (fd < 0 && errno == EINTR) continue;
        if (fd < 0) { perror("Studio accept"); break; }
        pthread_mutex_lock(&clients_lock);
        if (clients < client_limit) {
            pthread_t thread;
            if (!pthread_create(&thread, NULL, serve, (void *)(intptr_t)fd)) {
                ++clients;
                pthread_detach(thread);
                fd = -1;
            }
        }
        pthread_mutex_unlock(&clients_lock);
        if (fd >= 0) close(fd);
    }
    close(listener);
    return 1;
}
