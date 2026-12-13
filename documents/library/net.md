# Net

`source/library/net`

The network : wired Ethernet on the board, the PC's own on the PC.

## Usage

```c
NETInitialise();                            // Start it (it does not wait)
NETSTATE s = NETGetState();                 // Starting, failed, no link, waiting for DHCP, up
bool up = NETIsUp();
uint32_t a = NETGetAddress();               // a.b.c.d as $aabbccdd
NETDescribe(buffer,size);                   // One line, for the log and the menu
NETHttpGet(url,&data,&size,&status);        // A whole web page or file (the caller frees data)
bool t = NETTimeIsSet();                    // The clock is right
```

## The board

- The ESP32-P4-PC's Ethernet : the IP101 PHY on the EMAC's RMII interface, with ESP-IDF's default ESP32-P4 pins and the 50MHz reference clock coming in on GPIO50, the PHY's reset on GPIO51, and DHCP.
- Once there is an address, the time is set by SNTP from pool.ntp.org, in UTC.
- `NETHttpGet` uses ESP-IDF's HTTP client, with its certificate bundle for HTTPS and up to five redirects. The data goes in PSRAM. Requests can be up to 2K long (the weather's are about 520 bytes).
- TCP for RetroNET uses lwIP's BSD sockets directly (`adaptor_tcp.c`).

## The PC

`source/runtime/source/net.c` : always up, the PC's time, and `NETHttpGet` with libcurl.

## Files

| File | |
| --- | --- |
| `include/net_module.h` | The interface |
| `src/net_ethernet.c` | Ethernet, DHCP and SNTP on the board |
| `src/net_http.c` | HTTP and HTTPS on the board |
