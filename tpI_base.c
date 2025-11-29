#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <curl/curl.h>

struct memory {
    char *response;
    size_t size;
};

static size_t cb(char *data, size_t size, size_t nmemb, void *clientp) {
    size_t realsize = size * nmemb;
    struct memory *mem = (struct memory *)clientp;
    char *ptr = realloc(mem->response, mem->size + realsize + 1);
    if (!ptr) return 0;
    mem->response = ptr;
    memcpy(&(mem->response[mem->size]), data, realsize);
    mem->size += realsize;
    mem->response[mem->size] = 0;
    return realsize;
}

int main(int argc, char *argv[]) {

    if (argc != 2) {
        printf("Uso: %s <archivo_token>\n", argv[0]);
        return 1;
    }

    FILE *f = fopen(argv[1], "r");
    if (!f) {
        printf("No se pudo abrir el archivo del token.\n");
        return 1;
    }

    char token[256];
    fgets(token, sizeof(token), f);
    fclose(f);
    token[strcspn(token, "\r\n")] = 0;

    curl_global_init(CURL_GLOBAL_ALL);
    CURL *curl = curl_easy_init();
    if (!curl) {
        printf("Error inicializando curl.\n");
        curl_global_cleanup();
        return 1;
    }

    long last_update_id = 0;

    while (1) {

        struct memory chunk = {0};
        char url[512];

        if (last_update_id == 0) {
            snprintf(url, sizeof(url),
                "https://api.telegram.org/bot%s/getUpdates", token);
        } else {
            snprintf(url, sizeof(url),
                "https://api.telegram.org/bot%s/getUpdates?offset=%ld",
                token, last_update_id + 1);
        }

        curl_easy_setopt(curl, CURLOPT_URL, url);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&chunk);

        CURLcode res = curl_easy_perform(curl);
        if (res != CURLE_OK) {
            printf("Error curl.\n");
            free(chunk.response);
            sleep(2);
            continue;
        }

        char *p = strstr(chunk.response, "\"update_id\":");
        if (p) {
            long update_id;
            sscanf(p, "\"update_id\":%ld", &update_id);
            last_update_id = update_id;

            p = strstr(chunk.response, "\"chat\":{\"id\":");
            long chat_id;
            sscanf(p, "\"chat\":{\"id\":%ld", &chat_id);

            p = strstr(chunk.response, "\"text\":\"");
            char text[256] = "";
            if (p) {
                p += strlen("\"text\":\"");
                char *q = strchr(p, '\"');
                if (q) {
                    size_t len = q - p;
                    if (len > 255) len = 255;
                    strncpy(text, p, len);
                    text[len] = 0;
                }
            }

            p = strstr(chunk.response, "\"first_name\":\"");
            char first_name[64] = "";
            if (p) {
                p += strlen("\"first_name\":\"");
                char *q = strchr(p, '\"');
                if (q) {
                    size_t len = q - p;
                    if (len > 63) len = 63;
                    strncpy(first_name, p, len);
                    first_name[len] = 0;
                }
            }

            FILE *log = fopen("registro.txt", "a");
            if (log) {
                fprintf(log, "Recibido: %s - %s\n", first_name, text);
                fclose(log);
            }

            char reply[256] = "";

            if (strstr(text, "hola") || strstr(text, "Hola")) {
                snprintf(reply, sizeof(reply), "Hola, %s!", first_name);
            } else if (strstr(text, "chau") || strstr(text, "Chau")) {
                snprintf(reply, sizeof(reply),
                    "Chau, %s! Que tengas un buen dia.", first_name);
            }

            if (reply[0] != 0) {
                char *escaped = curl_easy_escape(curl, reply, 0);
                char send_url[512];

                snprintf(send_url, sizeof(send_url),
                    "https://api.telegram.org/bot%s/sendMessage?chat_id=%ld&text=%s",
                    token, chat_id, escaped);

                curl_easy_setopt(curl, CURLOPT_URL, send_url);
                curl_easy_perform(curl);

                FILE *log2 = fopen("registro.txt", "a");
                if (log2) {
                    fprintf(log2, "Enviado: Bot - %s\n", reply);
                    fclose(log2);
                }

                curl_free(escaped);
            }
        }

        free(chunk.response);
        sleep(2);
    }

    curl_easy_cleanup(curl);
    curl_global_cleanup();
    return 0;
}
