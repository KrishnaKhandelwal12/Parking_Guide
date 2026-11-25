/*
 * Smart Campus Parking System
 * server.h - HTTP server and API routing declarations
 */

#ifndef SERVER_H
#define SERVER_H

#include "parking.h"
#include "queue.h"

/*
 * Initialize and run the C HTTP server.
 *
 * Parameters:
 *   port     - Port string to listen on (e.g. "8080" or "http://0.0.0.0:8080")
 *   web_root - Directory containing static web assets (e.g. "web")
 *   lot      - Pointer to the shared ParkingLot instance
 *
 * This function runs the event loop until interrupted (SIGINT / SIGTERM).
 */
int server_run(const char *port, const char *web_root, ParkingLot *lot, WaitingQueue *queue);

/*
 * Signal the server event loop to stop.
 */
void server_stop(void);

#endif /* SERVER_H */
