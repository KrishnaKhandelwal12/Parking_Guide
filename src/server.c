/*
 * Smart Campus Parking System
 * server.c - HTTP server and API routing implementation using Mongoose
 */

#include "server.h"
#include "mongoose.h"
#include "parking.h"
#include "utils.h"
#include "persistence.h"
#include "queue.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <signal.h>
#include <stdint.h>

static volatile bool s_running = true;
static ParkingLot *s_lot = NULL;
static WaitingQueue *s_queue = NULL;
static const char *s_web_root = "web";
static time_t s_start_time = 0;
static char s_operator_token[96] = {0};

static bool operator_authorized(struct mg_http_message *hm) {
    struct mg_str *h = mg_http_get_header(hm, "X-Operator-Token");
    if (h == NULL || s_operator_token[0] == '\0') return false;
    size_t n = strlen(s_operator_token);
    return h->len == n && memcmp(h->buf, s_operator_token, n) == 0;
}

static bool require_operator(struct mg_connection *c, struct mg_http_message *hm) {
    if (operator_authorized(hm)) return true;
    mg_http_reply(c, 401, "Content-Type: application/json\r\nCache-Control: no-store\r\n",
        "{\"success\":false,\"error\":\"OPERATOR_AUTH_REQUIRED\",\"message\":\"Operator login required\"}");
    return false;
}


static bool ci_str_eq(const char *s1, const char *s2) {
    if (s1 == NULL || s2 == NULL) return false;
    while (*s1 && *s2) {
        if (tolower((unsigned char)*s1) != tolower((unsigned char)*s2)) return false;
        s1++;
        s2++;
    }
    return (*s1 == '\0' && *s2 == '\0');
}

static void reset_user_inputs_csv(void) {
    const char *files[] = {"user_inputs.csv", "database/user_inputs.csv"};
    for (int f = 0; f < 2; f++) {
        FILE *fp = fopen(files[f], "wb");
        if (fp != NULL) {
            fputc(0xEF, fp);
            fputc(0xBB, fp);
            fputc(0xBF, fp);
            fprintf(fp, "\"Timestamp\",\"Action\",\"Number Plate\",\"Vehicle Type\",\"Preferred Zone\",\"Status\",\"Details\"\r\n");
            fflush(fp);
            fclose(fp);
        }
    }
}

static void log_user_input_csv(const char *action, const char *plate, const char *vtype, const char *zone, const char *status, const char *details) {
    const char *files[] = {"user_inputs.csv", "database/user_inputs.csv"};
    for (int f = 0; f < 2; f++) {
        const char *filepath = files[f];
        bool is_new = false;
        FILE *check_fp = fopen(filepath, "rb");
        if (check_fp == NULL) {
            is_new = true;
        } else {
            fseek(check_fp, 0, SEEK_END);
            if (ftell(check_fp) <= 3) is_new = true;
            fclose(check_fp);
        }

        FILE *fp = fopen(filepath, is_new ? "wb" : "ab");
        if (fp == NULL) continue;

        if (is_new) {
            fputc(0xEF, fp);
            fputc(0xBB, fp);
            fputc(0xBF, fp);
            fprintf(fp, "\"Timestamp\",\"Action\",\"Number Plate\",\"Vehicle Type\",\"Preferred Zone\",\"Status\",\"Details\"\r\n");
        }

        time_t now = time(NULL);
        struct tm *tm_info = localtime(&now);
        char timestr[64] = {0};
        if (tm_info != NULL) {
            strftime(timestr, sizeof(timestr), "%Y-%m-%d %H:%M:%S", tm_info);
        }

        fprintf(fp, "\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\"\r\n",
                timestr,
                action ? action : "",
                plate ? plate : "",
                vtype ? vtype : "",
                zone ? zone : "",
                status ? status : "",
                details ? details : "");
        fflush(fp);
        fclose(fp);
    }
}

static void signal_handler(int sig) {
    (void)sig;
    s_running = false;
}

static void http_handler(struct mg_connection *c, int ev, void *ev_data) {
    if (ev == MG_EV_HTTP_MSG) {
        struct mg_http_message *hm = (struct mg_http_message *)ev_data;

        /* Reservation expiry is authoritative on the C backend. */
        if (s_lot != NULL) {
            int expired = release_expired_reservations(s_lot, time(NULL));
            if (expired > 0) {
                if (s_queue != NULL) queue_process(s_queue, s_lot, time(NULL), 600);
                persistence_save(s_lot, PARKING_STATE_FILE);
                if (s_queue != NULL) queue_save(s_queue, QUEUE_STATE_FILE);
            }
        }

        /* Route: POST /api/operator/login */
        if (mg_match(hm->uri, mg_str("/api/operator/login"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            char username[64] = {0}, password[64] = {0};
            mg_json_unescape(hm->body, "$.username", username, sizeof(username));
            mg_json_unescape(hm->body, "$.password", password, sizeof(password));
            const char *expected_user = getenv("PARKING_OPERATOR_USER");
            const char *expected_pass = getenv("PARKING_OPERATOR_PASSWORD");
            if (!expected_user || !*expected_user) expected_user = "operator";
            if (!expected_pass || !*expected_pass) expected_pass = "campus123";
            if (strcmp(username, expected_user) != 0 || strcmp(password, expected_pass) != 0) {
                mg_http_reply(c, 401, "Content-Type: application/json\r\nCache-Control: no-store\r\n",
                    "{\"success\":false,\"error\":\"INVALID_CREDENTIALS\",\"message\":\"Invalid operator username or password\"}");
                return;
            }
            snprintf(s_operator_token, sizeof(s_operator_token), "op-%lld-%lu", (long long)time(NULL), (unsigned long)(uintptr_t)c);
            char out[256]; int n = snprintf(out, sizeof(out), "{\"success\":true,\"token\":\"%s\",\"role\":\"OPERATOR\"}", s_operator_token);
            mg_http_reply(c, 200, "Content-Type: application/json\r\nCache-Control: no-store\r\n", "%.*s", n, out);
            return;
        }

        /* Route: POST /api/operator/logout */
        if (mg_match(hm->uri, mg_str("/api/operator/logout"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            if (!require_operator(c, hm)) return;
            s_operator_token[0] = '\0';
            mg_http_reply(c, 200, "Content-Type: application/json\r\n", "{\"success\":true}");
            return;
        }

        /* Route: GET /api/operator/dashboard */
        if (mg_match(hm->uri, mg_str("/api/operator/dashboard"), NULL) && mg_strcmp(hm->method, mg_str("GET")) == 0) {
            if (!require_operator(c, hm)) return;
            char *buf = (char *)malloc(65536);
            if (!buf) { mg_http_reply(c,500,"Content-Type: application/json\r\n","{\"error\":\"OUT_OF_MEMORY\"}"); return; }
            int off = snprintf(buf,65536,"{\"summary\":{\"total\":%d,\"available\":%d,\"occupied\":%d,\"reserved\":%d,\"waiting\":%d},\"active\":[",s_lot?s_lot->total_slots:0,s_lot?s_lot->count_available:0,s_lot?s_lot->count_occupied:0,s_lot?s_lot->count_reserved:0,s_queue?s_queue->count:0);
            bool first=true;
            if(s_lot) for(int i=0;i<s_lot->total_slots;i++){const ParkingSlot *sl=&s_lot->slots[i]; if(sl->state!=SLOT_OCCUPIED&&sl->state!=SLOT_RESERVED) continue; const char *plate=sl->state==SLOT_OCCUPIED?sl->occupied_plate:sl->reserved_plate; off+=snprintf(buf+off,65536-(size_t)off,"%s{\"slot_id\":%d,\"plate\":\"%s\",\"state\":\"%s\",\"zone\":\"%s\",\"category\":\"%s\",\"reservation_expiry\":%lld}",first?"":",",sl->id,plate,slot_state_str(sl->state),zone_str(sl->zone),vehicle_category_str(sl->vehicle_type),(long long)sl->reservation_expiry); first=false;}
            off+=snprintf(buf+off,65536-(size_t)off,"],\"queue\":[");
            if(s_queue) for(int i=0;i<s_queue->count;i++){const QueueEntry *e=queue_entry_at(s_queue,i);off+=snprintf(buf+off,65536-(size_t)off,"%s{\"position\":%d,\"plate\":\"%s\",\"category\":\"%s\",\"zone\":\"%s\"}",i?",":"",i+1,e->plate,vehicle_category_str(e->vehicle_type),zone_str(e->preferred_zone));}
            off+=snprintf(buf+off,65536-(size_t)off,"]}"); mg_http_reply(c,200,"Content-Type: application/json\r\nCache-Control: no-cache\r\n","%.*s",off,buf); free(buf); return;
        }

        /* Route: GET /api/status */
        if (mg_match(hm->uri, mg_str("/api/status"), NULL)) {
            time_t now = time(NULL);
            long uptime = (long)(now - s_start_time);

            int emergency_designated = 0;
            if (s_lot != NULL) {
                for (int i = 0; i < s_lot->total_slots; i++) {
                    if (s_lot->slots[i].is_emergency) emergency_designated++;
                }
            }

            char body[1024];
            int len = snprintf(body, sizeof(body),
                "{\n"
                "  \"status\": \"connected\",\n"
                "  \"backend\": \"C (Mongoose HTTP Server)\",\n"
                "  \"version\": \"1.0.0\",\n"
                "  \"uptime_seconds\": %ld,\n"
                "  \"parking_summary\": {\n"
                "    \"total_slots\": %d,\n"
                "    \"available_slots\": %d,\n"
                "    \"occupied_slots\": %d,\n"
                "    \"reserved_slots\": %d,\n"
                "    \"emergency_slots\": %d,\n"
                "    \"emergency_designated\": %d,\n"
                "    \"out_of_service_slots\": %d,\n"
                "    \"waiting_queue\": %d\n"
                "  }\n"
                "}",
                uptime,
                s_lot ? s_lot->total_slots : 0,
                s_lot ? s_lot->count_available : 0,
                s_lot ? s_lot->count_occupied : 0,
                s_lot ? s_lot->count_reserved : 0,
                s_lot ? s_lot->count_emergency : 0,
                emergency_designated,
                s_lot ? s_lot->count_out_of_service : 0,
                s_queue ? s_queue->count : 0
            );

            mg_http_reply(c, 200,
                "Content-Type: application/json\r\n"
                "Access-Control-Allow-Origin: *\r\n"
                "Cache-Control: no-cache\r\n",
                "%.*s", len, body);
            return;
        }

        /* Route: GET /api/health */
        if (mg_match(hm->uri, mg_str("/api/health"), NULL) && mg_strcmp(hm->method, mg_str("GET")) == 0) {
            if (s_lot == NULL) {
                mg_http_reply(c, 503, "Content-Type: application/json\r\nCache-Control: no-cache\r\n",
                    "{\"status\":\"DEGRADED\",\"parking_initialized\":false}");
                return;
            }
            mg_http_reply(c, 200, "Content-Type: application/json\r\nCache-Control: no-cache\r\n",
                "{\"status\":\"OK\",\"parking_initialized\":true,\"total_slots\":%d,\"available\":%d,\"occupied\":%d,\"reserved\":%d,\"out_of_service\":%d,\"queue_size\":%d}",
                s_lot->total_slots, s_lot->count_available, s_lot->count_occupied,
                s_lot->count_reserved, s_lot->count_out_of_service, s_queue ? s_queue->count : 0);
            return;
        }

        /* Route: POST /api/operator/slot-service */
        if (mg_match(hm->uri, mg_str("/api/operator/slot-service"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            if (!require_operator(c, hm)) return;
            if (s_lot == NULL) {
                mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"success\":false,\"error\":\"INTERNAL_ERROR\"}");
                return;
            }
            long slot_id = mg_json_get_long(hm->body, "$.slot_id", -1);
            bool enabled = true;
            if (!mg_json_get_bool(hm->body, "$.enabled", &enabled)) enabled = true;
            ParkingSlot *slot = get_slot(s_lot, (int)slot_id);
            if (slot == NULL) {
                mg_http_reply(c, 404, "Content-Type: application/json\r\n", "{\"success\":false,\"error\":\"SLOT_NOT_FOUND\"}");
                return;
            }
            SlotState target = enabled ? SLOT_AVAILABLE : SLOT_OUT_OF_SERVICE;
            if ((enabled && slot->state != SLOT_OUT_OF_SERVICE) || (!enabled && slot->state != SLOT_AVAILABLE)) {
                mg_http_reply(c, 409, "Content-Type: application/json\r\n",
                    "{\"success\":false,\"error\":\"INVALID_SLOT_STATE\",\"message\":\"Only AVAILABLE slots can be disabled and only OUT_OF_SERVICE slots can be enabled\"}");
                return;
            }
            if (!slot_transition(s_lot, slot->id, target)) {
                mg_http_reply(c, 409, "Content-Type: application/json\r\n", "{\"success\":false,\"error\":\"INVALID_TRANSITION\"}");
                return;
            }
            persistence_save(s_lot, PARKING_STATE_FILE);
            mg_http_reply(c, 200, "Content-Type: application/json\r\n",
                "{\"success\":true,\"slot_id\":%d,\"state\":\"%s\"}", slot->id, slot_state_str(slot->state));
            return;
        }

        /* Route: GET /api/slots */
        if (mg_match(hm->uri, mg_str("/api/slots"), NULL) && mg_strcmp(hm->method, mg_str("GET")) == 0) {
            if (s_lot == NULL) {
                mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"Lot not initialized\"}");
                return;
            }

            size_t buf_size = 65536;
            char *buf = (char *)malloc(buf_size);
            if (buf == NULL) {
                mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"Out of memory\"}");
                return;
            }

            int offset = snprintf(buf, buf_size,
                "{\n"
                "  \"total\": %d,\n"
                "  \"available\": %d,\n"
                "  \"occupied\": %d,\n"
                "  \"reserved\": %d,\n"
                "  \"emergency\": %d,\n"
                "  \"out_of_service\": %d,\n"
                "  \"slots\": [\n",
                s_lot->total_slots,
                s_lot->count_available,
                s_lot->count_occupied,
                s_lot->count_reserved,
                s_lot->count_emergency,
                s_lot->count_out_of_service
            );

            bool operator_view = operator_authorized(hm);
            for (int i = 0; i < s_lot->total_slots; i++) {
                const ParkingSlot *s = &s_lot->slots[i];
                int n = snprintf(buf + offset, buf_size - (size_t)offset,
                    "    {\"id\":%d,\"zone\":\"%s\",\"category\":\"%s\",\"type\":\"%s\",\"state\":\"%s\","
                    "\"distance\":%d,\"is_emergency\":%s,\"occupied_plate\":\"%s\",\"reserved_plate\":\"%s\",\"reservation_expiry\":%lld}%s\n",
                    s->id,
                    zone_str(s->zone),
                    vehicle_category_str(s->vehicle_type),
                    vehicle_type_str(s->vehicle_type),
                    slot_state_str(s->state),
                    slot_distance_meters(s),
                    s->is_emergency ? "true" : "false",
                    operator_view ? s->occupied_plate : "",
                    operator_view ? s->reserved_plate : "",
                    (long long)s->reservation_expiry,
                    (i < s_lot->total_slots - 1) ? "," : ""
                );
                if (n > 0 && (size_t)(offset + n) < buf_size - 10) {
                    offset += n;
                }
            }

            offset += snprintf(buf + offset, buf_size - (size_t)offset, "  ]\n}");

            mg_http_reply(c, 200,
                "Content-Type: application/json\r\n"
                "Access-Control-Allow-Origin: *\r\n"
                "Cache-Control: no-cache\r\n",
                "%.*s", offset, buf);
            free(buf);
            return;
        }

        /* Route: GET /api/queue - current waiting queue */
        if (mg_match(hm->uri, mg_str("/api/queue"), NULL) && mg_strcmp(hm->method, mg_str("GET")) == 0) {
            if (!require_operator(c, hm)) return;
            char buf[16384]; int off=snprintf(buf,sizeof(buf),"{\"count\":%d,\"entries\":[",s_queue?s_queue->count:0);
            if (s_queue) for(int i=0;i<s_queue->count;i++){const QueueEntry *e=queue_entry_at(s_queue,i); off+=snprintf(buf+off,sizeof(buf)-(size_t)off,"{\"position\":%d,\"plate\":\"%s\",\"category\":\"%s\",\"zone\":\"%s\",\"joined_at\":%lld}%s",i+1,e->plate,vehicle_category_str(e->vehicle_type),zone_str(e->preferred_zone),(long long)e->joined_at,i<s_queue->count-1?",":"");}
            off+=snprintf(buf+off,sizeof(buf)-(size_t)off,"]}"); mg_http_reply(c,200,"Content-Type: application/json\r\nCache-Control: no-cache\r\n","%.*s",off,buf); return;
        }

        /* Route: GET /api/user-inputs/export - export user inputs as Excel-compatible CSV */
        if (mg_match(hm->uri, mg_str("/api/user-inputs/export"), NULL) && mg_strcmp(hm->method, mg_str("GET")) == 0) {
            const char *path = "user_inputs.csv";
            FILE *fp = fopen(path, "rb");
            if (fp == NULL) {
                fp = fopen("database/user_inputs.csv", "rb");
            }
            if (fp == NULL) {
                reset_user_inputs_csv();
                fp = fopen(path, "rb");
            }
            if (fp == NULL) {
                mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"FILE_ERROR\"}");
                return;
            }
            fseek(fp, 0, SEEK_END);
            long fsize = ftell(fp);
            fseek(fp, 0, SEEK_SET);
            char *content = (char *)malloc(fsize + 1);
            if (!content) {
                fclose(fp);
                mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"OUT_OF_MEMORY\"}");
                return;
            }
            size_t read_bytes = fread(content, 1, fsize, fp);
            fclose(fp);
            content[read_bytes] = '\0';
            mg_http_reply(c, 200,
                "Content-Type: text/csv; charset=utf-8\r\n"
                "Content-Disposition: attachment; filename=\"user_inputs.csv\"\r\n"
                "Cache-Control: no-cache, no-store, must-revalidate\r\n"
                "Pragma: no-cache\r\n"
                "Expires: 0\r\n",
                "%.*s", (int)read_bytes, content);
            free(content);
            return;
        }

        /* Route: POST /api/user-inputs/clear - clear all previous user inputs and start fresh */
        if (mg_match(hm->uri, mg_str("/api/user-inputs/clear"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            reset_user_inputs_csv();
            mg_http_reply(c, 200, "Content-Type: application/json\r\nCache-Control: no-cache\r\n",
                "{\"success\":true,\"message\":\"All previous user inputs cleared. Fresh logging active.\"}");
            return;
        }

        /* Route: GET /api/user-inputs - fetch recent user inputs as JSON */
        if (mg_match(hm->uri, mg_str("/api/user-inputs"), NULL) && mg_strcmp(hm->method, mg_str("GET")) == 0) {
            FILE *fp = fopen("user_inputs.csv", "r");
            if (fp == NULL) fp = fopen("database/user_inputs.csv", "r");
            if (fp == NULL) {
                mg_http_reply(c, 200, "Content-Type: application/json\r\nCache-Control: no-cache\r\n", "{\"count\":0,\"entries\":[]}");
                return;
            }
            char line[512];
            char *buf = (char *)malloc(65536);
            if (!buf) { fclose(fp); mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"error\":\"OUT_OF_MEMORY\"}"); return; }
            int off = snprintf(buf, 65536, "{\"entries\":[");
            int count = 0;
            bool first = true;
            if (fgets(line, sizeof(line), fp) != NULL) {
                while (fgets(line, sizeof(line), fp) != NULL) {
                    size_t ln = strlen(line);
                    while (ln > 0 && (line[ln - 1] == '\r' || line[ln - 1] == '\n')) { line[--ln] = '\0'; }
                    if (ln == 0) continue;
                    char f[7][128];
                    for (int i = 0; i < 7; i++) f[i][0] = '\0';
                    int fi = 0;
                    bool in_q = false;
                    size_t fpos = 0;
                    for (size_t i = 0; i < ln && fi < 7; i++) {
                        char ch = line[i];
                        if (ch == '"') { in_q = !in_q; }
                        else if (ch == ',' && !in_q) {
                            f[fi][fpos] = '\0';
                            fi++;
                            fpos = 0;
                        } else {
                            if (fpos + 1 < sizeof(f[0])) f[fi][fpos++] = ch;
                        }
                    }
                    if (fi < 7) f[fi][fpos] = '\0';
                    if (fi >= 6) {
                        int written = snprintf(buf + off, 65536 - (size_t)off,
                            "%s{\"timestamp\":\"%s\",\"action\":\"%s\",\"plate\":\"%s\",\"type\":\"%s\",\"zone\":\"%s\",\"status\":\"%s\",\"details\":\"%s\"}",
                            first ? "" : ",", f[0], f[1], f[2], f[3], f[4], f[5], f[6]);
                        if (written > 0 && (size_t)(off + written) < 65536 - 50) {
                            off += written;
                            first = false;
                            count++;
                        }
                    }
                }
            }
            fclose(fp);
            off += snprintf(buf + off, 65536 - (size_t)off, "],\"count\":%d}", count);
            mg_http_reply(c, 200, "Content-Type: application/json\r\nCache-Control: no-cache\r\n", "%.*s", off, buf);
            free(buf);
            return;
        }

        /* Route: POST /api/queue/join - join only when no compatible slot is currently free */
        if (mg_match(hm->uri, mg_str("/api/queue/join"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            char plate[64]={0},type_str[64]={0},zone_in[64]={0}; mg_json_unescape(hm->body,"$.plate",plate,sizeof(plate)); mg_json_unescape(hm->body,"$.vehicle_type",type_str,sizeof(type_str)); mg_json_unescape(hm->body,"$.zone",zone_in,sizeof(zone_in));
            VehicleType vt; ParkingZone z; bool ok=true;
            if(ci_str_eq(type_str,"2W")||ci_str_eq(type_str,"MOTORCYCLE"))vt=VEHICLE_MOTORCYCLE; else if(ci_str_eq(type_str,"4W")||ci_str_eq(type_str,"CAR")||type_str[0]=='\0')vt=VEHICLE_CAR; else ok=false;
            if(ci_str_eq(zone_in,"ZONE_A")||ci_str_eq(zone_in,"A")||zone_in[0]=='\0')z=ZONE_A; else if(ci_str_eq(zone_in,"ZONE_B")||ci_str_eq(zone_in,"B"))z=ZONE_B; else if(ci_str_eq(zone_in,"ZONE_C")||ci_str_eq(zone_in,"C"))z=ZONE_C; else if(ci_str_eq(zone_in,"ZONE_D")||ci_str_eq(zone_in,"D"))z=ZONE_D; else ok=false;
            if(!ok||validate_plate(plate)!=PARK_OK){
                log_user_input_csv("QUEUE_JOIN", plate, type_str, zone_in, "FAILED", "Invalid plate, vehicle type or zone");
                mg_http_reply(c,400,"Content-Type: application/json\r\n","{\"success\":false,\"error\":\"INVALID_INPUT\",\"message\":\"Enter a valid plate, vehicle type and zone\"}");
                return;
            }
            int pos=-1; ParkResult pr=queue_join(s_queue,s_lot,plate,vt,z,&pos);
            if(pr==PARK_OK){
                queue_save(s_queue,QUEUE_STATE_FILE);
                char details[128]; snprintf(details, sizeof(details), "Joined queue at position #%d", pos);
                log_user_input_csv("QUEUE_JOIN", plate, vehicle_category_str(vt), zone_str(z), "SUCCESS", details);
                char out[256]; int n=snprintf(out,sizeof(out),"{\"success\":true,\"position\":%d,\"message\":\"Added to waiting queue at position #%d\"}",pos,pos);
                mg_http_reply(c,200,"Content-Type: application/json\r\n","%.*s",n,out);
            }
            else {
                int code=(pr==PARK_ERR_ALREADY_IN_QUEUE||pr==PARK_ERR_DUPLICATE_VEHICLE)?409:400;
                const char *msg=pr==PARK_ERR_SLOT_UNAVAILABLE?"A compatible slot is available now; reserve it instead":pr==PARK_ERR_ALREADY_IN_QUEUE?"Vehicle is already in the waiting queue":pr==PARK_ERR_DUPLICATE_VEHICLE?"Vehicle already has a reservation or parking slot":"Unable to join waiting queue";
                log_user_input_csv("QUEUE_JOIN", plate, vehicle_category_str(vt), zone_str(z), "FAILED", park_result_str(pr));
                char out[320];int n=snprintf(out,sizeof(out),"{\"success\":false,\"error\":\"%s\",\"message\":\"%s\"}",park_result_str(pr),msg);
                mg_http_reply(c,code,"Content-Type: application/json\r\n","%.*s",n,out);
            } return;
        }

        /* Route: POST /api/queue/leave */
        if (mg_match(hm->uri, mg_str("/api/queue/leave"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            char plate[64]={0};mg_json_unescape(hm->body,"$.plate",plate,sizeof(plate));ParkResult pr=queue_leave(s_queue,plate);
            if(pr==PARK_OK){
                queue_save(s_queue,QUEUE_STATE_FILE);
                log_user_input_csv("QUEUE_LEAVE", plate, "-", "-", "SUCCESS", "Removed from waiting queue");
                mg_http_reply(c,200,"Content-Type: application/json\r\n","{\"success\":true,\"message\":\"Removed from waiting queue\"}");
            } else {
                log_user_input_csv("QUEUE_LEAVE", plate, "-", "-", "FAILED", "Vehicle not in waiting queue");
                mg_http_reply(c,404,"Content-Type: application/json\r\n","{\"success\":false,\"error\":\"NOT_IN_QUEUE\",\"message\":\"Vehicle is not in the waiting queue\"}");
            } return;
        }

        /* Route: POST /api/queue/status */
        if (mg_match(hm->uri, mg_str("/api/queue/status"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            char plate[64]={0};mg_json_unescape(hm->body,"$.plate",plate,sizeof(plate));int pos=queue_position(s_queue,plate);
            if(pos>0){
                char details[128]; snprintf(details, sizeof(details), "In queue at position #%d", pos);
                log_user_input_csv("QUEUE_STATUS_CHECK", plate, "-", "-", "IN_QUEUE", details);
                char out[192];int n=snprintf(out,sizeof(out),"{\"success\":true,\"in_queue\":true,\"position\":%d}",pos);
                mg_http_reply(c,200,"Content-Type: application/json\r\n","%.*s",n,out);return;
            }
            char normalized[MAX_PLATE_LEN]={0};normalize_plate(plate,normalized,sizeof(normalized));
            for(int i=0;s_lot&&i<s_lot->total_slots;i++){
                const ParkingSlot *sl=&s_lot->slots[i];
                if(sl->state==SLOT_RESERVED&&strcmp(sl->reserved_plate,normalized)==0){
                    char details[128]; snprintf(details, sizeof(details), "Promoted to Slot #%d", sl->id);
                    log_user_input_csv("QUEUE_STATUS_CHECK", plate, vehicle_category_str(sl->vehicle_type), zone_str(sl->zone), "PROMOTED", details);
                    char out[256];int n=snprintf(out,sizeof(out),"{\"success\":true,\"in_queue\":false,\"promoted\":true,\"slot_id\":%d,\"expires_at\":%lld}",sl->id,(long long)sl->reservation_expiry);
                    mg_http_reply(c,200,"Content-Type: application/json\r\n","%.*s",n,out);return;
                }
            }
            log_user_input_csv("QUEUE_STATUS_CHECK", plate, "-", "-", "NOT_FOUND", "Vehicle not queued");
            mg_http_reply(c,404,"Content-Type: application/json\r\n","{\"success\":false,\"in_queue\":false,\"message\":\"Vehicle is not queued and has no active reservation\"}");return;
        }

        /* Route: POST /api/reserve - reserve nearest compatible slot for 10 minutes */
        if (mg_match(hm->uri, mg_str("/api/reserve"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            char plate[64] = {0}, type_str[64] = {0}, zone_in[64] = {0};
            mg_json_unescape(hm->body, "$.plate", plate, sizeof(plate));
            mg_json_unescape(hm->body, "$.vehicle_type", type_str, sizeof(type_str));
            mg_json_unescape(hm->body, "$.zone", zone_in, sizeof(zone_in));
            if (validate_plate(plate) != PARK_OK) {
                log_user_input_csv("RESERVE_SLOT", plate, type_str, zone_in, "FAILED", "Invalid number plate");
                mg_http_reply(c, 400, "Content-Type: application/json\r\n", "{\"success\":false,\"error\":\"INVALID_PLATE\",\"message\":\"Enter a valid number plate\"}"); return;
            }
            VehicleType vt; bool valid_type = true;
            if (ci_str_eq(type_str,"2W") || ci_str_eq(type_str,"MOTORCYCLE")) vt=VEHICLE_MOTORCYCLE;
            else if (ci_str_eq(type_str,"4W") || ci_str_eq(type_str,"CAR") || type_str[0]=='\0') vt=VEHICLE_CAR;
            else if (ci_str_eq(type_str,"SUV")) vt=VEHICLE_SUV;
            else if (ci_str_eq(type_str,"ELECTRIC")) vt=VEHICLE_ELECTRIC;
            else valid_type=false;
            if (!valid_type) {
                log_user_input_csv("RESERVE_SLOT", plate, type_str, zone_in, "FAILED", "Invalid vehicle type");
                mg_http_reply(c,400,"Content-Type: application/json\r\n","{\"success\":false,\"error\":\"INVALID_VEHICLE_TYPE\",\"message\":\"Reservation supports 2W/4W campus vehicles\"}"); return;
            }
            ParkingZone z; bool valid_zone=true;
            if (ci_str_eq(zone_in,"ZONE_A") || ci_str_eq(zone_in,"A") || zone_in[0]=='\0') z=ZONE_A;
            else if (ci_str_eq(zone_in,"ZONE_B") || ci_str_eq(zone_in,"B")) z=ZONE_B;
            else if (ci_str_eq(zone_in,"ZONE_C") || ci_str_eq(zone_in,"C")) z=ZONE_C;
            else if (ci_str_eq(zone_in,"ZONE_D") || ci_str_eq(zone_in,"D")) z=ZONE_D;
            else valid_zone=false;
            if (!valid_zone) {
                log_user_input_csv("RESERVE_SLOT", plate, type_str, zone_in, "FAILED", "Choose Zone A, B, C or D");
                mg_http_reply(c,400,"Content-Type: application/json\r\n","{\"success\":false,\"error\":\"INVALID_ZONE\",\"message\":\"Choose Zone A, B, C or D\"}"); return;
            }
            int sid=-1; time_t expiry=time(NULL)+600;
            ParkResult pr=slot_reserve(s_lot,plate,vt,z,expiry,&sid);
            if (pr==PARK_OK) {
                persistence_save(s_lot, PARKING_STATE_FILE);
                const ParkingSlot *slot=get_slot_const(s_lot,sid);
                char details[128]; snprintf(details, sizeof(details), "Reserved Slot #%d (%s, %dm)", sid, zone_str(slot->zone), slot_distance_meters(slot));
                log_user_input_csv("RESERVE_SLOT", slot->reserved_plate, vehicle_category_str(slot->vehicle_type), zone_str(slot->zone), "SUCCESS", details);
                char res[512];
                int len=snprintf(res,sizeof(res),"{\"success\":true,\"slot_id\":%d,\"zone\":\"%s\",\"distance\":%d,\"plate\":\"%s\",\"expires_at\":%lld,\"expires_in\":600,\"message\":\"Slot reserved for 10 minutes\"}",sid,zone_str(slot->zone),slot_distance_meters(slot),slot->reserved_plate,(long long)expiry);
                mg_http_reply(c,200,"Content-Type: application/json\r\n","%.*s",len,res);
            } else {
                int code=(pr==PARK_ERR_PARKING_FULL || pr==PARK_ERR_DUPLICATE_VEHICLE)?409:400;
                log_user_input_csv("RESERVE_SLOT", plate, vehicle_category_str(vt), zone_str(z), "FAILED", park_result_str(pr));
                char res[384];
                int len=snprintf(res,sizeof(res),"{\"success\":false,\"error\":\"%s\",\"message\":\"%s\"}",park_result_str(pr),pr==PARK_ERR_DUPLICATE_VEHICLE?"This vehicle already has an active reservation or parking slot":"No compatible slot is available");
                mg_http_reply(c,code,"Content-Type: application/json\r\n","%.*s",len,res);
            } return;
        }

        /* Route: POST /api/checkin - RESERVED -> OCCUPIED */
        if (mg_match(hm->uri, mg_str("/api/checkin"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            if (!require_operator(c, hm)) return;
            char plate[64]={0}; mg_json_unescape(hm->body,"$.plate",plate,sizeof(plate)); int sid=-1;
            ParkResult pr=slot_check_in_reserved(s_lot,plate,&sid);
            if (pr==PARK_OK) { persistence_save(s_lot, PARKING_STATE_FILE); char res[256]; int len=snprintf(res,sizeof(res),"{\"success\":true,\"slot_id\":%d,\"message\":\"Reservation checked in; slot is now OCCUPIED\"}",sid); mg_http_reply(c,200,"Content-Type: application/json\r\n","%.*s",len,res); }
            else { int code=(pr==PARK_ERR_VEHICLE_NOT_FOUND)?404:409; char res[320]; int len=snprintf(res,sizeof(res),"{\"success\":false,\"error\":\"%s\",\"message\":\"%s\"}",park_result_str(pr),pr==PARK_ERR_RESERVATION_EXPIRED?"Reservation expired; please reserve another slot":"Active reservation not found"); mg_http_reply(c,code,"Content-Type: application/json\r\n","%.*s",len,res); } return;
        }

        /* Route: POST /api/reservation/cancel - RESERVED -> AVAILABLE */
        if (mg_match(hm->uri, mg_str("/api/reservation/cancel"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            char plate[64]={0}; mg_json_unescape(hm->body,"$.plate",plate,sizeof(plate)); int sid=-1;
            ParkResult pr=slot_cancel_reservation(s_lot,plate,&sid);
            if (pr==PARK_OK) {
                if(s_queue) queue_process(s_queue,s_lot,time(NULL),600);
                persistence_save(s_lot, PARKING_STATE_FILE);
                if(s_queue) queue_save(s_queue,QUEUE_STATE_FILE);
                char details[128]; snprintf(details, sizeof(details), "Slot #%d released", sid);
                log_user_input_csv("CANCEL_RESERVATION", plate, "-", "-", "SUCCESS", details);
                char res[256]; int len=snprintf(res,sizeof(res),"{\"success\":true,\"slot_id\":%d,\"message\":\"Reservation cancelled; slot released\"}",sid);
                mg_http_reply(c,200,"Content-Type: application/json\r\n","%.*s",len,res);
            } else {
                log_user_input_csv("CANCEL_RESERVATION", plate, "-", "-", "FAILED", "Active reservation not found");
                mg_http_reply(c,404,"Content-Type: application/json\r\n","{\"success\":false,\"error\":\"RESERVATION_NOT_FOUND\",\"message\":\"Active reservation not found\"}");
            } return;
        }

        /* Route: POST /api/park */
        if (mg_match(hm->uri, mg_str("/api/park"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            if (!require_operator(c, hm)) return;
            if (s_lot == NULL) {
                mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"success\":false,\"error\":\"INTERNAL_ERROR\"}");
                return;
            }

            /* Inspect original token length BEFORE copying/truncating */
            struct mg_str ptok = mg_json_get_tok(hm->body, "$.plate");
            if (ptok.len == 0) {
                mg_http_reply(c, 400, "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n",
                    "{\"success\":false,\"error\":\"INVALID_PLATE\",\"message\":\"Missing number plate\"}");
                return;
            }

            size_t raw_len = 0;
            if (ptok.len >= 2 && ptok.buf[0] == '"' && ptok.buf[ptok.len - 1] == '"') {
                raw_len = ptok.len - 2;
            } else {
                raw_len = ptok.len;
            }

            if (raw_len == 0 || raw_len > 20) {
                mg_http_reply(c, 400, "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n",
                    "{\"success\":false,\"error\":\"INVALID_PLATE\",\"message\":\"License plate must be between 1 and 20 characters\"}");
                return;
            }

            char plate[64] = {0};
            char type_str[64] = {0};
            char zone_str_in[64] = {0};

            mg_json_unescape(hm->body, "$.plate", plate, sizeof(plate));
            mg_json_unescape(hm->body, "$.vehicle_type", type_str, sizeof(type_str));
            mg_json_unescape(hm->body, "$.zone", zone_str_in, sizeof(zone_str_in));

            ParkResult pr_plate = validate_plate(plate);
            if (pr_plate != PARK_OK) {
                mg_http_reply(c, 400, "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n",
                    "{\"success\":false,\"error\":\"INVALID_PLATE\",\"message\":\"Invalid license plate. Must be 1-20 alphanumeric characters (not whitespace-only).\"}");
                return;
            }

            VehicleType vtype = VEHICLE_CAR;
            bool valid_type = false;
            if (ci_str_eq(type_str, "MOTORCYCLE") || ci_str_eq(type_str, "2W")) {
                vtype = VEHICLE_MOTORCYCLE;
                valid_type = true;
            } else if (ci_str_eq(type_str, "SUV")) {
                vtype = VEHICLE_SUV;
                valid_type = true;
            } else if (ci_str_eq(type_str, "ELECTRIC")) {
                vtype = VEHICLE_ELECTRIC;
                valid_type = true;
            } else if (ci_str_eq(type_str, "EMERGENCY")) {
                vtype = VEHICLE_EMERGENCY;
                valid_type = true;
            } else if (ci_str_eq(type_str, "CAR") || ci_str_eq(type_str, "4W") || type_str[0] == '\0') {
                vtype = VEHICLE_CAR;
                valid_type = true;
            }

            if (!valid_type) {
                char res[512];
                int len = snprintf(res, sizeof(res),
                    "{\"success\":false,\"error\":\"INVALID_VEHICLE_TYPE\",\"message\":\"Invalid vehicle type '%s'. Supported types: 2W, 4W, CAR, MOTORCYCLE, SUV, ELECTRIC, EMERGENCY.\"}",
                    type_str);
                mg_http_reply(c, 400, "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n", "%.*s", len, res);
                return;
            }

            ParkingZone pzone = ZONE_A;
            bool valid_zone = false;
            if (ci_str_eq(zone_str_in, "ZONE_A") || ci_str_eq(zone_str_in, "A") || zone_str_in[0] == '\0') { pzone = ZONE_A; valid_zone = true; }
            else if (ci_str_eq(zone_str_in, "ZONE_B") || ci_str_eq(zone_str_in, "B")) { pzone = ZONE_B; valid_zone = true; }
            else if (ci_str_eq(zone_str_in, "ZONE_C") || ci_str_eq(zone_str_in, "C")) { pzone = ZONE_C; valid_zone = true; }
            else if (ci_str_eq(zone_str_in, "ZONE_D") || ci_str_eq(zone_str_in, "D")) { pzone = ZONE_D; valid_zone = true; }
            if (!valid_zone) {
                mg_http_reply(c, 400, "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n",
                    "{\"success\":false,\"error\":\"INVALID_ZONE\",\"message\":\"Zone must be A, B, C, D or ZONE_A..ZONE_D\"}");
                return;
            }

            int allocated_slot_id = -1;
            ParkResult pr = slot_park(s_lot, plate, vtype, pzone, &allocated_slot_id);
            if (pr == PARK_OK) {
                if (s_queue != NULL) queue_process(s_queue, s_lot, time(NULL), 600);
                persistence_save(s_lot, PARKING_STATE_FILE);
                if (s_queue != NULL) queue_save(s_queue, QUEUE_STATE_FILE);
                const ParkingSlot *s = get_slot_const(s_lot, allocated_slot_id);
                char res[512];
                int len = snprintf(res, sizeof(res),
                    "{\"success\":true,\"slot_id\":%d,\"zone\":\"%s\",\"category\":\"%s\",\"type\":\"%s\",\"distance\":%d,\"plate\":\"%s\",\"message\":\"Vehicle parked in Slot %d\"}",
                    allocated_slot_id, zone_str(s->zone), vehicle_category_str(s->vehicle_type), vehicle_type_str(s->vehicle_type), slot_distance_meters(s), s->occupied_plate, allocated_slot_id);
                mg_http_reply(c, 200, "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n", "%.*s", len, res);
            } else {
                int status_code = 400;
                if (pr == PARK_ERR_PARKING_FULL || pr == PARK_ERR_EMERGENCY_FULL || pr == PARK_ERR_DUPLICATE_VEHICLE) {
                    status_code = 409;
                }
                char res[512];
                int len = snprintf(res, sizeof(res),
                    "{\"success\":false,\"error\":\"%s\",\"message\":\"%s\"}",
                    park_result_str(pr),
                    pr == PARK_ERR_PARKING_FULL ? "Parking lot is full for this vehicle type" :
                    pr == PARK_ERR_EMERGENCY_FULL ? "Emergency parking capacity is full" :
                    pr == PARK_ERR_DUPLICATE_VEHICLE ? "Vehicle with this license plate is already parked" :
                    pr == PARK_ERR_INVALID_PLATE ? "Invalid license plate (1-20 alphanumeric characters)" :
                    "Parking allocation failed");
                mg_http_reply(c, status_code, "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n", "%.*s", len, res);
            }
            return;
        }

        /* Route: POST /api/exit */
        if (mg_match(hm->uri, mg_str("/api/exit"), NULL) && mg_strcmp(hm->method, mg_str("POST")) == 0) {
            if (!require_operator(c, hm)) return;
            if (s_lot == NULL) {
                mg_http_reply(c, 500, "Content-Type: application/json\r\n", "{\"success\":false,\"error\":\"INTERNAL_ERROR\"}");
                return;
            }

            struct mg_str exit_ptok = mg_json_get_tok(hm->body, "$.plate");
            if (exit_ptok.len > 0) {
                size_t raw_exit_len = (exit_ptok.len >= 2 && exit_ptok.buf[0] == '"') ? exit_ptok.len - 2 : exit_ptok.len;
                if (raw_exit_len == 0 || raw_exit_len > 20) {
                    mg_http_reply(c, 400, "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n",
                        "{\"success\":false,\"error\":\"INVALID_PLATE\",\"message\":\"License plate must be between 1 and 20 characters\"}");
                    return;
                }
            }

            long slot_id = mg_json_get_long(hm->body, "$.slot_id", -1);
            char plate[64] = {0};
            mg_json_unescape(hm->body, "$.plate", plate, sizeof(plate));

            ParkResult pr;
            int freed_id = (int)slot_id;
            if (plate[0] != '\0') {
                pr = slot_exit_by_plate(s_lot, plate, &freed_id);
            } else if (slot_id > 0) {
                pr = slot_exit_by_id(s_lot, (int)slot_id);
            } else {
                pr = PARK_ERR_INVALID_INPUT;
            }

            if (pr == PARK_OK) {
                persistence_save(s_lot, PARKING_STATE_FILE);
                char res[512];
                int len = snprintf(res, sizeof(res),
                    "{\"success\":true,\"slot_id\":%d,\"message\":\"Vehicle exited; Slot %d is now AVAILABLE\"}",
                    freed_id, freed_id);
                mg_http_reply(c, 200, "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n", "%.*s", len, res);
            } else {
                int status_code = 400;
                if (pr == PARK_ERR_VEHICLE_NOT_FOUND) status_code = 404;
                char res[512];
                int len = snprintf(res, sizeof(res),
                    "{\"success\":false,\"error\":\"%s\",\"message\":\"%s\"}",
                    park_result_str(pr),
                    pr == PARK_ERR_VEHICLE_NOT_FOUND ? "Vehicle not found or slot not occupied" :
                    pr == PARK_ERR_INVALID_SLOT_ID ? "Invalid slot ID" : "Exit request failed");
                mg_http_reply(c, status_code, "Content-Type: application/json\r\nAccess-Control-Allow-Origin: *\r\n", "%.*s", len, res);
            }
            return;
        }

        /* Route: Root / -> serve index.html */
        if (mg_match(hm->uri, mg_str("/"), NULL)) {
            char path[256];
            snprintf(path, sizeof(path), "%s/index.html", s_web_root);
            struct mg_http_serve_opts opts;
            memset(&opts, 0, sizeof(opts));
            mg_http_serve_file(c, hm, path, &opts);
            return;
        }

        /* Route: Fallback to static web assets */
        struct mg_http_serve_opts opts;
        memset(&opts, 0, sizeof(opts));
        opts.root_dir = s_web_root;
        mg_http_serve_dir(c, hm, &opts);
    }
}

int server_run(const char *port, const char *web_root, ParkingLot *lot, WaitingQueue *queue) {
    s_lot = lot;
    s_queue = queue;
    if (web_root != NULL && web_root[0] != '\0') {
        s_web_root = web_root;
    }
    s_start_time = time(NULL);
    s_running = true;

    signal(SIGINT, signal_handler);
    signal(SIGTERM, signal_handler);

    struct mg_mgr mgr;
    mg_mgr_init(&mgr);

    char url[128];
    snprintf(url, sizeof(url), "http://0.0.0.0:%s", port);

    struct mg_connection *c = mg_http_listen(&mgr, url, http_handler, NULL);
    if (c == NULL) {
        printf("[ERROR] Failed to bind to %s\n", url);
        mg_mgr_free(&mgr);
        return 1;
    }

    printf("[INFO] C Web Backend running on http://127.0.0.1:%s\n", port);
    printf("[INFO] Serving static files from directory '%s'\n", s_web_root);
    printf("[INFO] API status endpoint: http://127.0.0.1:%s/api/status\n", port);
    printf("[INFO] Press Ctrl+C to terminate server.\n");

    while (s_running) {
        mg_mgr_poll(&mgr, 100);
    }

    printf("\n[INFO] Shutting down C Web Backend...\n");
    if (s_lot != NULL) persistence_save(s_lot, PARKING_STATE_FILE);
    if (s_queue != NULL) queue_save(s_queue, QUEUE_STATE_FILE);
    mg_mgr_free(&mgr);
    printf("[INFO] Server stopped gracefully.\n");
    return 0;
}

void server_stop(void) {
    s_running = false;
}
