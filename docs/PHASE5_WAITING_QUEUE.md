# Phase 5 - Waiting Queue

The waiting queue is owned by the C backend and is persisted in `data/waiting_queue.dat`.

## Rules
- A vehicle can join only when no compatible normal slot is currently available.
- A plate can appear only once in the queue.
- A parked or reserved vehicle cannot also join the queue.
- Queue order is FIFO, while promotion also respects vehicle/slot compatibility.
- When a slot is released, a reservation is cancelled, or a reservation expires, the backend scans the queue and automatically creates a 10-minute reservation for the earliest compatible queued vehicle.
- Queue state survives a server restart.

## API
- `GET /api/queue` - list queue and positions.
- `POST /api/queue/join` - join with plate, vehicle_type and zone.
- `POST /api/queue/leave` - leave by plate.
- `POST /api/queue/status` - return queue position or an auto-promoted reservation.

Run `test_queue.bat` on Windows to validate the queue engine.
