# StayDine — C Backend Project

This package keeps the supplied StayDine page and adds a C HTTP backend with SQLite persistence.

## Technology
- Frontend: the supplied `public/index.html` (HTML, CSS and JavaScript)
- Backend: C using POSIX TCP sockets
- Database: SQLite (`staydine.db` is created automatically)
- Password hashing: OpenSSL SHA-256 with a per-user salt
- API payloads: JSON

## Requirements
On Ubuntu / Debian / WSL:

```bash
sudo apt update
sudo apt install build-essential libsqlite3-dev libssl-dev
```

## Run
Open a terminal in the `StayDine_C_Project` folder:

```bash
make
./staydine_server
```

Open `http://localhost:8080` in your browser. Do not open `public/index.html` directly: the page must be served by the C server so its `/api/...` requests reach the backend.

Stop the server with `Ctrl+C`.

## Available API endpoints

| Method | Endpoint | Purpose |
|---|---|---|
| GET | `/api/health` | Server health check |
| POST | `/api/register` | Register a user (`name`, `email`, `password`) |
| POST | `/api/login` | Verify credentials (`email`, `password`) |
| POST | `/api/bookings` | Save a booking and return a reference |
| GET | `/api/bookings` | Return the latest 100 booking summaries |
| POST | `/api/tables` | Save a table reservation (`zone`, `tableLabel`, `slot`) |

### Example requests

Register:

```json
{"name":"Asha","email":"asha@example.com","password":"sample123"}
```

Login:

```json
{"email":"asha@example.com","password":"sample123"}
```

Create booking:

```json
{"userEmail":"asha@example.com","items":[{"name":"Mangalorean Ghee Roast","price":380,"qty":1}],"subtotal":380,"discount":0,"gst":46,"grandTotal":426,"coupon":null}
```

## Frontend integration included
- The Login/Account button uses `/api/register` and `/api/login`.
- Checkout sends the cart, coupon and calculated totals to `/api/bookings`.
- Table reservation sends the selected zone, table label and time slot to `/api/tables`.
- The booking confirmation displays the reference returned by the C backend.

## Database
SQLite creates these tables on first launch:
- `users`
- `bookings`
- `table_reservations`

The database file is `staydine.db` in the project root. Back it up before deleting or moving it.

## Important limitations / production notes
This is a runnable educational backend, not a production payment or hotel inventory system. The hotel and dish catalogue is still the sample catalogue embedded in the supplied frontend. Booking persistence records the cart but does not yet allocate real room inventory or process payments. Login is a simple demo flow and does not issue secure server-side sessions; the frontend stores the email in browser local storage. The HTTP server is intended for local development only: it has no HTTPS, robust concurrent worker pool, rate limiting, CSRF protection or production-grade authentication. Do not expose it directly to the public internet or use real passwords/payment data.

## Windows
The provided server uses POSIX sockets. The simplest Windows route is WSL (Ubuntu): install the packages above, extract the project inside WSL, and run `make`. Native Windows support would require replacing the socket layer with Winsock and adjusting the build command.
