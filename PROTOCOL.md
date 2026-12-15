The protocol of NBFC
====================

My protocol involves exchanging JSON objects between a client and a server. In both directions, the protocol format is `<JSON>\nEND`, meaning that the data is read continuously until a newline followed by the string "END" (\nEND) is encountered. Each message begins with a JSON object and ends with the delimiter \nEND, which signifies the end of the transmission for that particular message. This structure ensures that both the client and the server can correctly parse and process the JSON data encapsulated within the message boundaries.

The server currently accepts at most 255 bytes of JSON per message; larger messages are rejected with a `Message too large` error. The client, in contrast, accumulates responses of arbitrary size until the `\nEND` delimiter arrives.

Example usage using socat:

```
$ socat - UNIX-CONNECT:/var/run/nbfc_service.socket
{"Command": "status"}
END
```

See [tools/test-protocol.py](/tools/test-protocol.py) if you want an example of
a Python client for NBFC.

Commands
========

**status**

Get a JSON that describes the server status

`{"Command": "status"}`

**set-fan-speed**

Set the speed for all fans:

`{"Command": "set-fan-speed", "Speed": <SPEED>}`

Set the speed for a specific fan:

`{"Command": "set-fan-speed", "Fan": <NUMBER>, "Speed": <SPEED>}`

Set the fan mode to "auto" for a specific fan:

`{"Command": "set-fan-speed", "Fan": <NUMBER>, "Speed": "auto"}`

**suspend**

Suspend fan control (the service keeps running, but stops controlling the fans):

`{"Command": "suspend"}`

**resume**

Resume fan control:

`{"Command": "resume"}`
