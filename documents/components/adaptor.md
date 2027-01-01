# Adaptor

`source/components/adaptor`

The Internet Adapter, built in. It runs in a task of its own (an SDL thread on the PC ; a FreeRTOS task on the board's second core) and sees only the HCCA's bytes. What it does, and where it gets things, is in `documents/adaptor.md`.

## Usage

```c
ADPInitialise();                            // Start the task (the built-in adaptor, or the external one)
ADPReset();                                 // The NABU was reset : close files and connections, start again
ADPSetChannel(name);                        // "cycle 2 raw", a catalogue program ("WEATHER.NABU"), or ""
ADPSetCycle(n);                             // The same, for cycle n (0 : none)
const char *c = ADPGetChannel();
ADPSetWeatherLocation(place);               // "London, UK", or "latitude,longitude"
ADPSetSettingsCallback(function);           // Called when the NABU changes a setting
ADPSetExternal("host:port");                // The PC : a real adaptor instead (-adaptor)
uint32_t s = ADPGetLastSegment();           // For the debugger
```

## How it works

The task reads a command's bytes in turn (`ADPGet` and the others wait for each one) and sends its reply. When the NABU is reset, the waiting stops and the task goes back to its start, closing what RetroNET had open.

| File | Commands |
| --- | --- |
| `adaptor.c` | The task, and the boot protocol (81h-85h) |
| `adaptor_segment.c` | Segments : files in `software/nabu/segments/<channel>/`, then the cloud (a cycle's `.pak`, or the program as 000001), kept in an 8MB cache ; the time segment ; making packets from `.nabu` files, with their CRC |
| `adaptor_retronet.c` | RetroNET : which part does each command, a 64K scratch area, HTTP downloads |
| `adaptor_files.c` | The file store (A3h-B6h, DCh-DDh, DFh, E7h-E8h, directories EAh-ECh) and the printer (DAh, DBh), in `software/nabu/store` |
| `adaptor_tcp.c` | TCP (D0h-D8h, the server with them), and EDh, EEh : BSD sockets, which the board's lwIP has too |
| `adaptor_nhacp.c` | NHACP (8Fh) |
| `adaptor_control.c` | Adaptor control (BAh) : the catalogue, news, the version, the date and time ; CP/M drives (DEh) |
| `adaptor_weather.c` | The weather (BAh 20h-22h), from open-meteo.com, and its icons |
| `adaptor_json.c` | A small JSON reader for the catalogue, news and weather |
| `adaptor_external.c` | `-adaptor host:port` : the HCCA's bytes to and from a real adaptor over TCP (the PC only) |
| `adaptor_task.c` | Starting the task, and sleeping, on each platform |

## Files

| File | |
| --- | --- |
| `include/adaptor_module.h` | The interface |
| `include/adaptor_local.h` | Shared inside the part |
| `src/*.c` | As above |

`src/adaptor_http.c` gets web pages and files, by asking the `network` component's task and waiting. `ADPHttpAsk()` tells "there isn't one", which is remembered for a segment, from "it couldn't be asked for", which isn't.
