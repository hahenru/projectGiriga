#ifndef GIRIGARA_NETWORK_NAT_TRAVERSAL_H
#define GIRIGARA_NETWORK_NAT_TRAVERSAL_H

#include <Core/Export.h>
#include <cstdint>
#include <string>

struct GIRIGARA_API NatTraversalResult {
    bool upnpDiscovered = false;
    bool portMapped = false;
    uint16_t mappedPort = 0;    // 實際 UPnP 映射成功的外部/內部端口
    std::string externalIp;     // 路由器外網 IP（UPnP 或 STUN 查詢結果）
    std::string gatewayControl; // UPnP Control URL（供卸載映射用）
    std::string serviceType;
    std::string detailMessage;
};

class GIRIGARA_API NatTraversal {
public:
    // 取得本機真實區網 IPv4（自動跳過 AdGuard/VPN tun0、Loopback 與虛擬介面）
    static std::string detectRealLocalLanIp();

    // 嘗試透過 UPnP IGD 在路由器上建立 UDP 埠轉發（鑿洞）並取得路由器外網 IP；
    // 若 endPort > startPort，會逐一嘗試 startPort..endPort 以避開 UPnP 埠衝突；
    // 若路由器未啟用 UPnP，則自動降級以 STUN (RFC 5389) 查詢公網路由器 IP
    static NatTraversalResult mapUdpPortAndQueryExternalIp(const std::string& localLanIp,
                                                           uint16_t startPort,
                                                           uint16_t endPort = 0,
                                                           uint32_t leaseSeconds = 3600,
                                                           const std::string& description = "ProjectGirigara");

    // 關閉房間或更換端口時，嘗試移除先前的 UPnP UDP 映射
    static bool unmapUdpPort(const std::string& controlUrl,
                             const std::string& serviceType,
                             uint16_t port);

private:
    static std::string queryExternalIpViaStun();
};

#endif // GIRIGARA_NETWORK_NAT_TRAVERSAL_H
