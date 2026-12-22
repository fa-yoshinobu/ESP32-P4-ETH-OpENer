#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_eth.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "lwip/inet.h"
#include "generic_networkhandler.h"
#include "cipethernetlink.h"
#include "ciptcpipinterface.h"
#include "cipconnectionobject.h"
#include "appcontype.h"
#include "devicedata.h"
#include "eip_status.h"
#include "io_hal.h"

static QueueHandle_t addresses;
void application_online(bool connected);

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    esp_netif_ip_info_t info = {0};
    if (base == IP_EVENT && id == IP_EVENT_ETH_GOT_IP)
        info = ((ip_event_got_ip_t *)data)->ip_info;
    xQueueOverwrite(addresses, &info);
}

static void adapter_task(void *arg) {
    esp_eth_handle_t eth = arg;
    esp_netif_ip_info_t ip;
    uint8_t mac[6];
    while (xQueueReceive(addresses, &ip, portMAX_DELAY) && !ip.ip.addr) {}
    ESP_ERROR_CHECK(esp_eth_ioctl(eth, ETH_CMD_G_MAC_ADDR, mac));
    DoublyLinkedListInitialize(&connection_list, CipConnectionObjectListArrayAllocator,
                               CipConnectionObjectListArrayFree);
    uint32_t serial = 0;
    for (int i = 2; i < 6; ++i) serial = (serial << 8) | mac[i];
    SetDeviceSerialNumber(serial);
    if (CipStackInit((uint16_t)esp_random()) != kEipStatusOk) goto fail;
    CipEthernetLinkSetMac(mac);
    g_tcpip.interface_configuration.ip_address = ip.ip.addr;
    g_tcpip.interface_configuration.network_mask = ip.netmask.addr;
    g_tcpip.interface_configuration.gateway = ip.gw.addr;
#ifdef CONFIG_P4_STATIC
    g_tcpip.config_control = kTcpipCfgCtrlStaticIp;
#else
    g_tcpip.config_control = kTcpipCfgCtrlDhcp;
#endif
    CipTcpIpCalculateMulticastIp(&g_tcpip);
    if (NetworkHandlerInitialize() != kEipStatusOk) goto fail;
    application_online(true);
    ESP_LOGI("adapter", "Ready at " IPSTR, IP2STR(&ip.ip));
    for (;;) {
        esp_netif_ip_info_t next;
        if (xQueueReceive(addresses, &next, 0)) {
            bool online = next.ip.addr != 0;
            // Sockets are bound to the original address. Rebind with clean stack state.
            if (online && memcmp(&ip, &next, sizeof ip)) esp_restart();
            application_online(online);
        }
        if (NetworkHandlerProcessCyclic() != kEipStatusOk) goto fail;
        eip_status_update();
    }
fail:
    io_set_status(MS_ERROR, NS_OFFLINE);
    vTaskDelay(pdMS_TO_TICKS(2000));
    esp_restart();
}

void app_main(void) {
    io_init();
    io_set_status(MS_BOOT, NS_OFFLINE);
    addresses = xQueueCreate(1, sizeof(esp_netif_ip_info_t));
    ESP_ERROR_CHECK(addresses ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_config_t netcfg = ESP_NETIF_DEFAULT_ETH();
    esp_netif_t *net = esp_netif_new(&netcfg);
    ESP_ERROR_CHECK(net ? ESP_OK : ESP_ERR_NO_MEM);

    // IP101GRI, external RMII reference on GPIO50, default P4 data pins.
    eth_esp32_emac_config_t emac = ETH_ESP32_EMAC_DEFAULT_CONFIG();
    emac.smi_gpio.mdc_num = 31;
    emac.smi_gpio.mdio_num = 52;
    eth_mac_config_t mc = ETH_MAC_DEFAULT_CONFIG();
    mc.flags |= ETH_MAC_FLAG_PIN_TO_CORE; // Core 0, with lwIP and away from OpENer.
    eth_phy_config_t pc = ETH_PHY_DEFAULT_CONFIG();
    pc.phy_addr = ESP_ETH_PHY_ADDR_AUTO;
    pc.reset_gpio_num = 51;
    esp_eth_mac_t *mac = esp_eth_mac_new_esp32(&emac, &mc);
    esp_eth_phy_t *phy = esp_eth_phy_new_generic(&pc);
    ESP_ERROR_CHECK(mac && phy ? ESP_OK : ESP_ERR_NO_MEM);
    esp_eth_config_t cfg = ETH_DEFAULT_CONFIG(mac, phy);
    esp_eth_handle_t eth;
    ESP_ERROR_CHECK(esp_eth_driver_install(&cfg, &eth));
    ESP_ERROR_CHECK(esp_netif_attach(net, esp_eth_new_netif_glue(eth)));
#ifdef CONFIG_P4_STATIC
    ESP_ERROR_CHECK(esp_netif_dhcpc_stop(net));
    esp_netif_ip_info_t ip;
    ESP_ERROR_CHECK(esp_netif_str_to_ip4(CONFIG_P4_ADDRESS, &ip.ip));
    ESP_ERROR_CHECK(esp_netif_str_to_ip4(CONFIG_P4_MASK, &ip.netmask));
    ESP_ERROR_CHECK(esp_netif_str_to_ip4(CONFIG_P4_GATEWAY, &ip.gw));
    ESP_ERROR_CHECK(esp_netif_set_ip_info(net, &ip));
#endif
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_LOST_IP, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(ETH_EVENT, ETHERNET_EVENT_DISCONNECTED, on_event, NULL));
    ESP_ERROR_CHECK(xTaskCreatePinnedToCore(adapter_task, "opener", 16384, eth, 12, NULL, 1)
                    == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_eth_start(eth));
}
