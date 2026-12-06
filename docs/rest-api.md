# WaterPumpController REST API v1

Plain HTTP + JSON, on the same port as the WebSocket (80 by default). The version is in the path: `/api/v1/`.
It offers the same data and the same commands as the WebSocket protocol (`docs/protocol.md`), as ordinary
request/response calls. Nothing is pushed to the client; for live updates use the WebSocket.

## Endpoints

| Method | Path | Body | Purpose |
|---|---|---|---|
| `GET` | `/api/v1/state` | - | Pump state and water level |
| `GET` | `/api/v1/settings` | - | All settings |
| `POST` | `/api/v1/pump` | `{"on":true}` | Switch the pump on or off |
| `POST` | `/api/v1/pump/clear` | `{}` | Needs a login. Ends the latched fault `pumpDry` (the water did not rise after a start three times in a row); `200` also when there is nothing to clear |
| `PUT` | `/api/v1/settings` | `{"minLevelCm":90,...}` | Change one or more settings (atomic) |
| `POST` | `/api/v1/restart` | `{}` | Restarts the device about 1.5 s after the answer (the pump is switched off by the restart) |
| `GET` | `/api/v1/remote` | - | The sensor node this device takes sensor data from: address, whether it answers, last answer, last error |
| `PUT` | `/api/v1/hostname` | `{"hostname":"garden-pump"}` (letters, digits, hyphens; empty = the default) | Needs a login. Saves the name the device answers to as `garden-pump.local`; it is used after the next restart (`GET /info`: `device.hostnameNext`). `404 NOT_AVAILABLE` on a device with no network, `422 INVALID_VALUE` for a bad name |
| `PUT` | `/api/v1/remote` | `{"address":"192.168.100.50"}` (or a name: `"WaterTank.local"`) | Sets (or, empty, clears) the sensor node. `404 NOT_AVAILABLE` on a device that cannot have one |
| `GET` | `/api/v1/remote/settings` | - | The sensor node's sensor settings as this device holds them (`?refresh=1` reads them again from the node). `404 NOT_AVAILABLE` on a device that cannot have a node |
| `GET` | `/api/v1/wifi` | - | The WiFi connection (network, address, signal; never the password) |
| `PUT` | `/api/v1/wifi` | `{"ssid":"..","password":".."}` | Tries another network; kept if it connects in 30 s, otherwise reverted |
| `GET` | `/api/v1/info` | - | Firmware version, slot, update state, uptime, memory |
| `GET` | `/api/v1/log?after=N` | - | Recent log lines (up to 100 newer than line N) |
| `POST` | `/api/v1/firmware` | raw firmware file (`application/octet-stream`) | Installs it: pump off for 5 min, restart, test, rollback on failure |
| `GET` | `/api/v1/openapi.json` | - | The OpenAPI description of this API (see below) |
| `POST` | `/api/v1/login` | `{"user":"admin","password":"admin"}` | Starts a session: `{"ok":true,"token":"..","user":"admin","isDefault":true}` |
| `POST` | `/api/v1/logout` | `{}` | Ends the session of the token sent |
| `GET` | `/api/v1/session` | - | `{"authenticated":true,"user":"admin","isDefault":true}`: is the token sent a live session? |
| `POST` | `/api/v1/password` | `{"current":"..","password":"..","user":".."}` | Changes the password (and, optionally, the user). Needs a login and the current password |

Write requests (`POST`, `PUT`) must send `Content-Type: application/json` and a body of at most 1024 bytes.

### GET /api/v1/state
```
$ curl http://<ip>/api/v1/state
{"pump":{"mode":"idle","on":false,"cooldown":false,"fault":"none","onAt":0,"offAt":0,"cooldownAt":0},"level":{"cm":45.2},"sensor":{"minDistanceCm":3,"maxDistanceCm":450},"weather":{"temperatureC":23.4,"humidity":61.0,"heatIndexC":24.0}}
```
`level.cm` is `null` while the level is unknown. The fields are the same as in the WebSocket `pump.state`
and `tank.level` events (see `docs/protocol.md`).

The `sensor` block says what the distance sensor can measure, so a client can scale its display or validate
input: `minDistanceCm` (the closest it can measure, 3 for the A02YYUW) and `maxDistanceCm` (the farthest, 450). It
describes the **distance** from the sensor to the water. The level is `heightCm - distance`, so it can range from
`max(0, heightCm - maxDistanceCm)` up to `heightCm - minDistanceCm` (137 for the default height of 140). The block is
only present when the device knows the sensor's range, and it is not repeated in the pushed events.

The `battery` block (`connected`, `volts` with 0.01 resolution, `percent`, `status`: unknown, none, ok, low or critical) is only present on a
device whose profile has a battery; `volts` and `percent` are `null` before the first reading, and `percent` also with no battery connected.

The `weather` block (temperature in degrees Celsius, relative humidity in percent, and the heat index, all with
0.1 resolution) is only present when the device has a DHT sensor. While there is no valid reading (just after boot, or
after three failed readings in a row) its three values are `null`. A single failed reading keeps the last good value.

### GET /api/v1/settings
```
$ curl http://<ip>/api/v1/settings
{"heightCm":140,"criticalLevelCm":20,"minLevelCm":50, ...}
```
Names, ranges and meanings are the table in `docs/protocol.md`.

### POST /api/v1/pump
```
$ curl -X POST http://<ip>/api/v1/pump -H "Content-Type: application/json" -d '{"on":true}'
{"ok":true}
```
The same safety rules as everywhere apply: a start can be refused (cooldown, too soon, tank full, fault) and
a stop right after a start is refused as too soon.

### PUT /api/v1/settings
```
$ curl -X PUT http://<ip>/api/v1/settings -H "Content-Type: application/json" -d '{"minLevelCm":90,"heightCm":100}'
{"ok":true}
```
All values are applied together or not at all. Values must be integers.

## The device describes its own API (OpenAPI)

`GET /api/v1/openapi.json` returns an [OpenAPI 3.0](https://spec.openapis.org/oas/v3.0.3) document. A client can fetch
it **at run time** and learn from it which endpoints exist, what the requests and answers look like, the error codes,
and all the settings with their limits and defaults. It is built from the same tables the firmware validates with, so it
cannot disagree with what the device accepts. `info.version` is the version of this API (`/api/v1`), not the firmware.

```
$ curl http://<ip>/api/v1/openapi.json
{"openapi":"3.0.3","info":{"title":"WaterPumpController REST API","version":"1.0.0", ...},"servers":[{"url":"/api/v1"}], ...}
```

`servers[0].url` is relative (`/api/v1`): resolve it against the address you fetched the document from. Operations have
stable ids: `getState`, `getSettings`, `updateSettings`, `setPump`, `getOpenApiDocument`.

A copy of the document is kept in [`docs/openapi.json`](openapi.json), so a client can be generated at build time with no
device at hand. A test fails when the copy is out of date; regenerate it with
`OPENAPI_UPDATE=1 pio test -e native -f test_openapi` (PowerShell: `$env:OPENAPI_UPDATE=1; pio test -e native -f test_openapi`).

### Using it

- **C#, loaded at run time.** `tools/csharp-client` is a small program that downloads the document when it starts and builds
  everything from it: the endpoint table, and the settings with their ranges, so a value is checked before it is sent. It
  needs only the .NET base library. Run `dotnet run -- http://<ip> pumpMaxTimeOnM=15` in that folder.
- **C#, generated client.** Any OpenAPI tool can generate a typed client from `docs/openapi.json` or from the live URL
  (for example NSwag or Kiota). This was not tried here; the document passes the standard OpenAPI 3.0.3 validator.
- **JavaScript:**
  ```js
  const spec = await (await fetch('http://<ip>/api/v1/openapi.json')).json();
  console.log(spec.info.title, Object.keys(spec.paths));
  ```
- **Python:** `requests.get('http://<ip>/api/v1/openapi.json').json()`; any OpenAPI library can load it.

### Web pages and other origins

The document is sent with `Access-Control-Allow-Origin: *`, so a web page served from another site (for example a hosted
Swagger UI) can read it. The **other** endpoints send no CORS headers: a browser blocks a page from another origin from
calling them. That is deliberate (a web page open on your computer could otherwise switch the pump). A page served from
the device itself, or a native/desktop/server client such as the C# program, is not affected. If you want pages from a
specific site to call the API, say so: the firmware could allow that one origin.

## Windows PowerShell
In Windows PowerShell `curl` is an alias for `Invoke-WebRequest` and does not accept the curl options used
above. Use `Invoke-RestMethod`:
```powershell
Invoke-RestMethod http://<ip>/api/v1/state
Invoke-RestMethod -Method Post -Uri http://<ip>/api/v1/pump -ContentType 'application/json' -Body '{"on":true}'
Invoke-RestMethod -Method Put -Uri http://<ip>/api/v1/settings -ContentType 'application/json' -Body '{"minLevelCm":60}'
```
PowerShell throws on 4xx/5xx answers. To see the status code and the error body:
```powershell
try { Invoke-RestMethod -Method Put -Uri http://<ip>/api/v1/settings -ContentType 'application/json' -Body '{"medianWindow":99}' }
catch { $_.Exception.Response.StatusCode.value__; $_.ErrorDetails.Message }
```

## Answers and errors

Success is HTTP `200` with `{"ok":true}` (or the data for the `GET` calls). A refused request has an HTTP
error status and a body `{"ok":false,"err":"<CODE>"}`. The codes are the same as in `docs/protocol.md`.

| HTTP status | `err` | Meaning |
|---|---|---|
| 400 | `BAD_REQUEST` | Body missing, too large, not valid JSON, or wrong field types |
| 400 | `UNKNOWN_FIELD` | A setting name does not exist |
| 415 | `BAD_REQUEST` | `Content-Type` is not `application/json` |
| 405 | `BAD_REQUEST` | Wrong method for an existing path (for example `GET /api/v1/pump`) |
| 422 | `INVALID_VALUE` | Not an integer, out of range, or breaks the rule between settings |
| 404 | `NOT_AVAILABLE` | The device has no pump |
| 401 | `UNAUTHORIZED` | No login (or the session ended) for a request that needs one; on `/login` a wrong user or password; on `/password` a wrong current password |
| 429 | `TOO_MANY_ATTEMPTS` | 5 wrong logins in a row: the login waits one minute |
| 409 | `PUMP_COOLDOWN`, `PUMP_TOO_SOON`, `HIGH_LEVEL`, `PUMP_FAULT` | The pump refused the request |
| 500 | `INTERNAL` | Device error, queue full, or no answer within 2 seconds |

Unknown paths answer `404` with `{"ok":false,"err":"UNKNOWN_COMMAND"}`.

## How it behaves
- It runs on the ESP-IDF HTTP server (`esp_http_server`) in its own task, shared with the WebSocket.
- `GET` answers from a copy that is refreshed whenever the state or the settings change (at most 250 ms old).
  It never waits for the pump logic.
- `POST` and `PUT` go through the same command queue as the WebSocket, so only one task ever changes the
  pump state. The call waits up to 2 seconds for the result. A change made over REST is also announced to
  WebSocket clients as events.
- After a successful `POST`/`PUT`, a `GET` already shows the new state.

## Logging
Every call is logged on the serial console (tag `REST`, Info level): one line when it arrives and one when it
is answered. Writes also show the request body, and any answer other than a successful read shows the answer body.
```
[I][REST] GET /api/v1/state from 192.168.100.5
[I][REST] GET /api/v1/state -> 200
[I][REST] POST /api/v1/pump from 192.168.100.5 body: {"on":true}
[I][REST] POST /api/v1/pump -> 409 {"ok":false,"err":"HIGH_LEVEL"}
[I][REST] GET /api/v1/nothing -> 404 {"ok":false,"err":"UNKNOWN_COMMAND"}
```

## Security
**Login.** Without one, anyone who can reach the device can read the state, the settings, the WiFi and the sensor node, and
switch the pump (`POST /pump`). These need a login: changing settings (`PUT /settings`), the WiFi (`PUT /wifi`) and the sensor
node (`PUT /remote`), `POST /restart`, `POST /firmware` and `GET /log`. `POST /login` gives a token; send it with each request as
`Authorization: Bearer <token>`. The first user is `admin` with the password `admin` until it is changed (`POST /password`, which
asks for the current password; 6 to 64 characters; the user may use letters, digits and `. _ -`). The password is kept only as a
salted PBKDF2-HMAC-SHA256 hash (5000 rounds), never as text. A session ends after 30 minutes without use, at `POST /logout`, at a
restart or when the password changes (the other sessions); at most 4 sessions at once. After 5 wrong logins in a row `POST /login`
answers `429` for a minute. A forgotten password is cleared by erasing the flash (`pio run -t erase`, which also removes the WiFi
settings) and uploading again.

**The connection is plain HTTP**: the password and the token cross the network unencrypted, so anybody who can listen on it can
read them. Run the device only on a network you trust, and do not expose port 80 to the internet. (HTTPS is not implemented.)

Write requests require `Content-Type: application/json`. A web page on another site cannot send that with a
simple cross-site request, and the device does not allow cross-origin requests (no CORS headers), so browsers
refuse them. This does not protect against tools like `curl` or other devices on the network.

## Compatibility rules
- Adding endpoints, fields or error codes does not change the version. Clients must ignore what they do not know.
- Renaming or removing anything, or changing a meaning, requires a new path version (`/api/v2/`).
- Changes to this document need explicit approval (see `constitution.md`).
