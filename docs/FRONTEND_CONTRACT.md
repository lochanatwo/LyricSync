# LiveLyrics frontend contract

This document describes the existing embedded HTTP/WebSocket server. The browser UI must treat this contract as read-only; it must not assume routes or fields that are not listed here.

## Delivery

The server embeds the files from `WebRemote/` with JUCE BinaryData and serves them from the root URL. There is no separate web build or CDN. Current static routes are:

| Route | MIME type | Purpose |
| --- | --- | --- |
| `/` and `/index.html` | `text/html; charset=utf-8` | Remote lyrics page |
| `/app.js` | `text/javascript; charset=utf-8` | Remote UI logic |
| `/key-logic.js` | `text/javascript; charset=utf-8` | Local key/chord helpers |
| `/style.css` | `text/css; charset=utf-8` | Remote UI styles |
| `/manifest.json` | `application/manifest+json; charset=utf-8` | Home Screen metadata |
| `/icon.svg` and `/favicon.ico` | `image/svg+xml; charset=utf-8` | LiveLyrics icon |
| `/state` | `application/json; charset=utf-8` | Current snapshot; query strings are ignored |
| `/capacity` | `text/plain; charset=utf-8` | Returns `available` or `full` |

Static and state responses use `Cache-Control: no-store, no-cache, must-revalidate, max-age=0`, `Pragma: no-cache`, `Expires: 0`, and `Connection: close`. Responses also allow `Access-Control-Allow-Origin: *`. The server listens on `0.0.0.0` and normally starts at port 8080, trying the next 99 ports when busy.

## WebSocket

The WebSocket endpoint is `/ws` on the same origin. The client must construct it as `ws://host:port/ws` for HTTP and `wss://host:port/ws` for HTTPS.

On connection the server sends:

```json
{"type":"hello","clientId":1}
```

It then sends a `state` snapshot and broadcasts a new snapshot whenever host state changes. A snapshot has these fields:

```json
{
  "type":"state", "title":"", "songId":"", "next":"", "lyrics":"",
  "position":0, "hostMs":0, "playing":false, "looping":false,
  "transportSynced":false, "tempoBpm":0, "meterNumerator":4,
  "meterDenominator":4, "controllerId":0, "controllerId2":-1,
  "scrollLine":-1, "hostRole":"", "songKey":-1, "activeLine":-1
}
```

The `lyrics` field is serialized LRC/plain text. `songKey` is a chromatic pitch class (`0` = C through `11` = B), or `-1` when no key is known. `activeLine` is the host/DAW position in source lyric indexes. `scrollLine` is the shared manual scroll position. When `transportSynced` is true, remote scroll requests are ignored.

Client-to-server messages currently understood:

```json
{"type":"hello","name":"Main Singer"}
{"type":"ping","clientSent":123.4}
{"type":"scroll","line":12}
```

The server replies to `ping` with `{"type":"pong","clientSent":123.4,"hostMs":456.7}`. Host-directed device controls are sent as `{"type":"nudge","delta":50}` or `{"type":"reset"}`. Unknown messages are ignored.

## Capacity and unsupported features

The server accepts at most eight WebSocket clients, including pending handshakes. A ninth client is rejected during the WebSocket handshake; the HTTP `/capacity` endpoint reports `full` once eight clients are connected. There is no PIN/authentication, host session, host browser route, server-side settings message, per-device latency field, kick message, remote-scroll permission message, or device last-seen message. The frontend must hide those controls or present them as unavailable rather than inventing protocol fields.

The host UI remains the native JUCE editor. The embedded server currently serves a remote lyrics page only; `/host` is not a backend route.
