// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      net_ethernet.c
//      Purpose :   The board's wired Ethernet : the ESP32-P4's EMAC and the IP101 PHY.
//      Date :      12th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The Olimex ESP32-P4-PC's Ethernet is an IP101 PHY on the EMAC's RMII interface, on
//      ESP-IDF's default ESP32-P4 pins (ETH_ESP32_EMAC_DEFAULT_CONFIG) : MDC 31, MDIO 52,
//      the 50MHz reference clock in on GPIO50, TX_EN 49, TXD0 34, TXD1 35 (shared with the
//      BOOT button), CRS_DV 28, RXD0 29, RXD1 30. The PHY's reset is GPIO51 ; its address
//      is found by looking. The address comes from DHCP.
//
//      Starting does not wait : the link and DHCP happen in the background, reported by
//      events (in the default event loop's task), which set the state.
//

#include "net_module.h"
#include <string.h>
#include "esp_eth.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_sntp.h"
#include <time.h>

#define PIN_MDC         (31)
#define PIN_MDIO        (52)
#define PIN_PHY_RESET   (51)

static volatile NETSTATE state = NET_STARTING;
static volatile uint32_t address = 0;

/**
 * @brief      Ethernet events : the link going up or down.
 */
static void _EthernetEvent(void *arg,esp_event_base_t base,int32_t id,void *data) {
    switch (id) {
        case ETHERNET_EVENT_CONNECTED:
            state = NET_WAITING_IP;
            LOG("Ethernet : link up");
            break;
        case ETHERNET_EVENT_DISCONNECTED:
            state = NET_LINK_DOWN;address = 0;
            LOG("Ethernet : link down");
            break;
        default:
            break;
    }
}

/**
 * @brief      DHCP has given an address.
 */
static void _AddressEvent(void *arg,esp_event_base_t base,int32_t id,void *data) {
    ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
    uint32_t ip = event->ip_info.ip.addr;                                           // (Network order : a is the low byte.)
    address = ((ip & 0xFF) << 24) | (((ip >> 8) & 0xFF) << 16) | (((ip >> 16) & 0xFF) << 8) | (ip >> 24);
    state = NET_UP;
    LOG("Ethernet : address " IPSTR,IP2STR(&event->ip_info.ip));
    if (!esp_sntp_enabled()) {                                                      // The time, for TLS and the NABU's
        esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);                                // clock (UTC, until there is a
        esp_sntp_setservername(0,"pool.ntp.org");                                   // setting for the time zone).
        esp_sntp_init();
    }
}

/**
 * @brief      A step failed : say so, and give up.
 */
static bool _Check(esp_err_t err,const char *what) {
    if (err == ESP_OK) return true;
    LOG("Ethernet : %s failed (%s)",what,esp_err_to_name(err));
    state = NET_FAILED;
    return false;
}

/**
 * @brief      Start the Ethernet.
 */
void NETInitialise(void) {
    esp_log_level_set("esp_eth.netif.netif_glue",ESP_LOG_WARN);                     // (Quieter log.)
    if (!_Check(esp_netif_init(),"netif")) return;
    esp_err_t err = esp_event_loop_create_default();
    if (err != ESP_ERR_INVALID_STATE && !_Check(err,"event loop")) return;          // (It may be there already.)

    esp_netif_config_t netifConfig = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *netif = esp_netif_new(&netifConfig);

    eth_mac_config_t macConfig = ETH_MAC_DEFAULT_CONFIG();
    eth_esp32_emac_config_t emacConfig = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    emacConfig.smi_gpio.mdc_num = PIN_MDC;
    emacConfig.smi_gpio.mdio_num = PIN_MDIO;
    esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&emacConfig,&macConfig);

    eth_phy_config_t phyConfig = ETH_PHY_DEFAULT_CONFIG();
    phyConfig.phy_addr = -1;                                                        // Find it.
    phyConfig.reset_gpio_num = PIN_PHY_RESET;
    esp_eth_phy_t *phy = esp_eth_phy_new_ip101(&phyConfig);

    esp_eth_config_t config = ETH_DEFAULT_CONFIG(mac,phy);
    esp_eth_handle_t handle = NULL;
    if (!_Check(esp_eth_driver_install(&config,&handle),"driver")) return;
    if (!_Check(esp_netif_attach(netif,esp_eth_new_netif_glue(handle)),"netif attach")) return;
    esp_event_handler_register(ETH_EVENT,ESP_EVENT_ANY_ID,_EthernetEvent,NULL);
    esp_event_handler_register(IP_EVENT,IP_EVENT_ETH_GOT_IP,_AddressEvent,NULL);
    state = NET_LINK_DOWN;
    _Check(esp_eth_start(handle),"start");
}

NETSTATE NETGetState(void) {
    return state;
}

bool NETIsUp(void) {
    return state == NET_UP;
}

uint32_t NETGetAddress(void) {
    return address;
}

/**
 * @brief      The state, as one line.
 */
void NETDescribe(char *buffer,int size) {
    uint32_t a = address;
    switch (state) {
        case NET_STARTING:      snprintf(buffer,size,"Ethernet starting");break;
        case NET_FAILED:        snprintf(buffer,size,"Ethernet failed");break;
        case NET_LINK_DOWN:     snprintf(buffer,size,"Ethernet : no cable");break;
        case NET_WAITING_IP:    snprintf(buffer,size,"Ethernet : waiting for an address");break;
        case NET_UP:            snprintf(buffer,size,"Ethernet %u.%u.%u.%u",
                                    (unsigned)(a >> 24),(unsigned)((a >> 16) & 0xFF),(unsigned)((a >> 8) & 0xFF),(unsigned)(a & 0xFF));
                                break;
    }
}

/**
 * @brief      Has SNTP set the clock ? (Any time after 2024.)
 */
bool NETTimeIsSet(void) {
    return time(NULL) > 1704067200;
}
