#include <Network/NatTraversal.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>
#include <vector>

namespace {
#ifdef _WIN32
    using SocketHandle = SOCKET;
    constexpr SocketHandle kInvalidSocket = INVALID_SOCKET;

    void closeSocket(SocketHandle s) {
        if (s != INVALID_SOCKET) closesocket(s);
    }

    void setSocketTimeouts(SocketHandle s, int timeoutMs) {
        DWORD tv = static_cast<DWORD>(timeoutMs);
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
    }

    struct ScopedWsa {
        ScopedWsa() {
            WSADATA wsa{};
            WSAStartup(MAKEWORD(2, 2), &wsa);
        }
        ~ScopedWsa() {
            WSACleanup();
        }
    };
#else
    using SocketHandle = int;
    constexpr SocketHandle kInvalidSocket = -1;

    void closeSocket(SocketHandle s) {
        if (s >= 0) close(s);
    }

    void setSocketTimeouts(SocketHandle s, int timeoutMs) {
        struct timeval tv{};
        tv.tv_sec = timeoutMs / 1000;
        tv.tv_usec = (timeoutMs % 1000) * 1000;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    }

    struct ScopedWsa {};
#endif

    bool startsWith(const std::string& s, const char* prefix) {
        return s.rfind(prefix, 0) == 0;
    }

    bool isPrivateIpv4(const std::string& ip) {
        if (startsWith(ip, "192.168.") || startsWith(ip, "10.")) return true;
        if (startsWith(ip, "172.")) {
            auto dot2 = ip.find('.', 4);
            if (dot2 != std::string::npos) {
                try {
                    int second = std::stoi(ip.substr(4, dot2 - 4));
                    return second >= 16 && second <= 31;
                } catch (...) {}
            }
        }
        return false;
    }

#ifndef _WIN32
    bool isVirtualOrVpnIface(const std::string& name, unsigned int flags) {
        if ((flags & IFF_LOOPBACK) != 0 || (flags & IFF_POINTOPOINT) != 0) return true;
        static constexpr const char* kSkipPrefixes[] = {
            "tun", "tap", "wg", "ppp", "lo", "docker", "br-", "veth",
            "virbr", "vmnet", "vboxnet", "dummy", "rmnet", "ccmni", "pdp", "tailscale"
        };
        for (const char* p : kSkipPrefixes) {
            if (startsWith(name, p)) return true;
        }
        return false;
    }

    bool isPhysicalLanIface(const std::string& name) {
        static constexpr const char* kPreferPrefixes[] = {
            "wlan", "wlp", "eth", "enp", "ens", "eno", "enx", "en0", "ap0", "swlan"
        };
        for (const char* p : kPreferPrefixes) {
            if (startsWith(name, p)) return true;
        }
        return false;
    }
#endif

    bool parseHttpUrl(const std::string& url, std::string& outHost, uint16_t& outPort, std::string& outPath) {
        std::string rest = url;
        if (startsWith(rest, "http://")) rest.erase(0, 7);
        else return false;

        auto slashPos = rest.find('/');
        std::string hostPort = (slashPos == std::string::npos) ? rest : rest.substr(0, slashPos);
        outPath = (slashPos == std::string::npos) ? "/" : rest.substr(slashPos);

        auto colonPos = hostPort.rfind(':');
        if (colonPos == std::string::npos) {
            outHost = hostPort;
            outPort = 80;
        } else {
            outHost = hostPort.substr(0, colonPos);
            try {
                outPort = static_cast<uint16_t>(std::stoi(hostPort.substr(colonPos + 1)));
            } catch (...) {
                return false;
            }
        }
        return !outHost.empty();
    }

    std::string httpRequest(const std::string& host, uint16_t port, const std::string& rawRequest, int timeoutMs = 1800) {
        struct addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_STREAM;

        struct addrinfo* res = nullptr;
        const std::string portStr = std::to_string(port);
        if (getaddrinfo(host.c_str(), portStr.c_str(), &hints, &res) != 0 || !res) {
            return {};
        }

        SocketHandle fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
        if (fd == kInvalidSocket) {
            freeaddrinfo(res);
            return {};
        }

        setSocketTimeouts(fd, timeoutMs);

        if (connect(fd, res->ai_addr, static_cast<int>(res->ai_addrlen)) != 0) {
            closeSocket(fd);
            freeaddrinfo(res);
            return {};
        }
        freeaddrinfo(res);

        size_t sent = 0;
        while (sent < rawRequest.size()) {
            int n = static_cast<int>(send(fd, rawRequest.data() + sent, static_cast<int>(rawRequest.size() - sent), 0));
            if (n <= 0) break;
            sent += static_cast<size_t>(n);
        }

        std::string response;
        char buf[4096];
        for (;;) {
            int n = static_cast<int>(recv(fd, buf, sizeof(buf), 0));
            if (n <= 0) break;
            response.append(buf, static_cast<size_t>(n));
            if (response.size() > 262144) break;
        }
        closeSocket(fd);
        return response;
    }

    std::string extractXmlTag(const std::string& xml, const std::string& tagName) {
        const std::string openTag = "<" + tagName + ">";
        const std::string closeTag = "</" + tagName + ">";
        auto pos = xml.find(openTag);
        if (pos == std::string::npos) return {};
        pos += openTag.size();
        auto end = xml.find(closeTag, pos);
        if (end == std::string::npos) return {};
        return xml.substr(pos, end - pos);
    }

    bool findUpnpService(const std::string& xml, std::string& outServiceType, std::string& outControlUrl) {
        static constexpr const char* kServices[] = {
            "urn:schemas-upnp-org:service:WANIPConnection:1",
            "urn:schemas-upnp-org:service:WANIPConnection:2",
            "urn:schemas-upnp-org:service:WANPPPConnection:1"
        };

        for (const char* svc : kServices) {
            auto pos = xml.find(svc);
            if (pos == std::string::npos) continue;
            auto svcEnd = xml.find("</service>", pos);
            if (svcEnd == std::string::npos) continue;
            const std::string block = xml.substr(pos, svcEnd - pos);
            std::string ctrl = extractXmlTag(block, "controlURL");
            if (!ctrl.empty()) {
                outServiceType = svc;
                outControlUrl = ctrl;
                return true;
            }
        }
        return false;
    }

    std::string discoverUpnpLocation(int timeoutMs = 1500) {
        SocketHandle fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd == kInvalidSocket) return {};

        setSocketTimeouts(fd, timeoutMs);

        struct sockaddr_in mcast{};
        mcast.sin_family = AF_INET;
        mcast.sin_port = htons(1900);
        inet_pton(AF_INET, "239.255.255.250", &mcast.sin_addr);

        static constexpr const char* kSearchTargets[] = {
            "urn:schemas-upnp-org:device:InternetGatewayDevice:1",
            "urn:schemas-upnp-org:service:WANIPConnection:1"
        };

        for (const char* st : kSearchTargets) {
            std::ostringstream oss;
            oss << "M-SEARCH * HTTP/1.1\r\n"
                << "HOST: 239.255.255.250:1900\r\n"
                << "MAN: \"ssdp:discover\"\r\n"
                << "MX: 2\r\n"
                << "ST: " << st << "\r\n\r\n";
            std::string req = oss.str();
            sendto(fd, req.data(), static_cast<int>(req.size()), 0,
                   reinterpret_cast<const struct sockaddr*>(&mcast), sizeof(mcast));
        }

        char buf[4096];
        for (int tries = 0; tries < 6; ++tries) {
            int n = static_cast<int>(recvfrom(fd, buf, sizeof(buf) - 1, 0, nullptr, nullptr));
            if (n <= 0) break;
            buf[n] = '\0';
            std::string resp(buf, static_cast<size_t>(n));
            std::istringstream iss(resp);
            std::string line;
            while (std::getline(iss, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                std::string lower = line;
                std::transform(lower.begin(), lower.end(), lower.begin(),
                               [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (startsWith(lower, "location:")) {
                    std::string loc = line.substr(9);
                    while (!loc.empty() && std::isspace(static_cast<unsigned char>(loc.front()))) loc.erase(loc.begin());
                    if (startsWith(loc, "http://")) {
                        closeSocket(fd);
                        return loc;
                    }
                }
            }
        }

        closeSocket(fd);
        return {};
    }

    std::string sendSoapAction(const std::string& controlUrl,
                               const std::string& serviceType,
                               const std::string& actionName,
                               const std::string& soapBodyInner) {
        std::string host, path;
        uint16_t port = 80;
        if (!parseHttpUrl(controlUrl, host, port, path)) return {};

        std::ostringstream body;
        body << "<?xml version=\"1.0\"?>\r\n"
             << "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
             << "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
             << "<s:Body>"
             << "<u:" << actionName << " xmlns:u=\"" << serviceType << "\">"
             << soapBodyInner
             << "</u:" << actionName << ">"
             << "</s:Body></s:Envelope>";
        const std::string bodyStr = body.str();

        std::ostringstream req;
        req << "POST " << path << " HTTP/1.1\r\n"
            << "Host: " << host << ":" << port << "\r\n"
            << "Content-Type: text/xml; charset=\"utf-8\"\r\n"
            << "Content-Length: " << bodyStr.size() << "\r\n"
            << "SOAPAction: \"" << serviceType << "#" << actionName << "\"\r\n"
            << "Connection: close\r\n\r\n"
            << bodyStr;

        return httpRequest(host, port, req.str(), 2000);
    }
}

std::string NatTraversal::detectRealLocalLanIp() {
#ifdef _WIN32
    ScopedWsa wsa;
    ULONG bufLen = 16384;
    std::vector<uint8_t> buffer(bufLen);
    auto* adapters = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data());
    ULONG ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                     nullptr, adapters, &bufLen);
    if (ret == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(bufLen);
        adapters = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buffer.data());
        ret = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                   nullptr, adapters, &bufLen);
    }
    if (ret != NO_ERROR) return "127.0.0.1";

    std::string tier1PhysPrivate;
    std::string tier2OtherPrivate;
    std::string tier3Fallback;

    for (auto* a = adapters; a != nullptr; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp) continue;
        if (a->IfType == IF_TYPE_SOFTWARE_LOOPBACK || a->IfType == IF_TYPE_TUNNEL || a->IfType == IF_TYPE_PPP) continue;
        const bool isPhys = (a->IfType == IF_TYPE_IEEE80211 || a->IfType == IF_TYPE_ETHERNET_CSMACD);

        for (auto* ua = a->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
            if (!ua->Address.lpSockaddr || ua->Address.lpSockaddr->sa_family != AF_INET) continue;
            char buf[INET_ADDRSTRLEN]{};
            const auto* sin = reinterpret_cast<const struct sockaddr_in*>(ua->Address.lpSockaddr);
            if (!inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf))) continue;

            std::string ip(buf);
            if (startsWith(ip, "127.") || startsWith(ip, "169.254.")) continue;

            if (isPhys && isPrivateIpv4(ip)) {
                if (tier1PhysPrivate.empty()) tier1PhysPrivate = ip;
            } else if (isPrivateIpv4(ip)) {
                if (tier2OtherPrivate.empty()) tier2OtherPrivate = ip;
            } else if (tier3Fallback.empty()) {
                tier3Fallback = ip;
            }
        }
    }
    if (!tier1PhysPrivate.empty()) return tier1PhysPrivate;
    if (!tier2OtherPrivate.empty()) return tier2OtherPrivate;
    if (!tier3Fallback.empty()) return tier3Fallback;
    return "127.0.0.1";
#else
    struct ifaddrs* ifaddr = nullptr;
    if (getifaddrs(&ifaddr) != 0 || !ifaddr) {
        return "127.0.0.1";
    }

    std::string tier1PhysicalPrivate;
    std::string tier2OtherPrivate;
    std::string tier3AnyNonVpn;
    std::string tier4Fallback;

    for (struct ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
        if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
        if (!(ifa->ifa_flags & IFF_UP) || (ifa->ifa_flags & IFF_LOOPBACK)) continue;

        char buf[INET_ADDRSTRLEN]{};
        const auto* sin = reinterpret_cast<const struct sockaddr_in*>(ifa->ifa_addr);
        if (!inet_ntop(AF_INET, &sin->sin_addr, buf, sizeof(buf))) continue;

        const std::string ip(buf);
        if (startsWith(ip, "127.") || startsWith(ip, "169.254.")) continue;

        const std::string ifName = ifa->ifa_name ? std::string(ifa->ifa_name) : std::string{};
        const bool isVpnOrVirt = isVirtualOrVpnIface(ifName, ifa->ifa_flags);
        const bool isPhys = isPhysicalLanIface(ifName);
        const bool isPriv = isPrivateIpv4(ip);

        if (!isVpnOrVirt && isPhys && isPriv) {
            if (tier1PhysicalPrivate.empty()) tier1PhysicalPrivate = ip;
        } else if (!isVpnOrVirt && isPriv) {
            if (tier2OtherPrivate.empty()) tier2OtherPrivate = ip;
        } else if (!isVpnOrVirt) {
            if (tier3AnyNonVpn.empty()) tier3AnyNonVpn = ip;
        } else if (tier4Fallback.empty()) {
            tier4Fallback = ip;
        }
    }

    freeifaddrs(ifaddr);
    if (!tier1PhysicalPrivate.empty()) return tier1PhysicalPrivate;
    if (!tier2OtherPrivate.empty()) return tier2OtherPrivate;
    if (!tier3AnyNonVpn.empty()) return tier3AnyNonVpn;
    if (!tier4Fallback.empty()) return tier4Fallback;
    return "127.0.0.1";
#endif
}

std::string NatTraversal::queryExternalIpViaStun() {
    ScopedWsa wsa;
    static constexpr const char* kStunHosts[][2] = {
        { "stun.l.google.com", "19302" },
        { "stun.cloudflare.com", "3478" }
    };

    for (const auto& server : kStunHosts) {
        struct addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        struct addrinfo* res = nullptr;
        if (getaddrinfo(server[0], server[1], &hints, &res) != 0 || !res) continue;

        SocketHandle fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
        if (fd == kInvalidSocket) {
            freeaddrinfo(res);
            continue;
        }

        setSocketTimeouts(fd, 1500);

        // RFC 5389 STUN Binding Request (20 bytes)
        uint8_t req[20]{};
        req[0] = 0x00; req[1] = 0x01; // Binding Request
        req[2] = 0x00; req[3] = 0x00; // Message Length = 0
        req[4] = 0x21; req[5] = 0x12; req[6] = 0xA4; req[7] = 0x42; // Magic Cookie 0x2112A442
        for (int i = 8; i < 20; ++i) req[i] = static_cast<uint8_t>(0x47 + i);

        sendto(fd, reinterpret_cast<const char*>(req), sizeof(req), 0, res->ai_addr, static_cast<int>(res->ai_addrlen));
        freeaddrinfo(res);

        uint8_t resp[512]{};
        int n = static_cast<int>(recvfrom(fd, reinterpret_cast<char*>(resp), sizeof(resp), 0, nullptr, nullptr));
        closeSocket(fd);
        if (n < 20) continue;

        // 解析 STUN 屬性尋找 XOR-MAPPED-ADDRESS (0x0020) 或 MAPPED-ADDRESS (0x0001)
        size_t pos = 20;
        while (pos + 4 <= static_cast<size_t>(n)) {
            uint16_t attrType = static_cast<uint16_t>((resp[pos] << 8) | resp[pos + 1]);
            uint16_t attrLen = static_cast<uint16_t>((resp[pos + 2] << 8) | resp[pos + 3]);
            pos += 4;
            if (pos + attrLen > static_cast<size_t>(n)) break;

            if ((attrType == 0x0020 || attrType == 0x0001) && attrLen >= 8 && resp[pos + 1] == 0x01) {
                uint8_t ipBytes[4]{};
                if (attrType == 0x0020) {
                    ipBytes[0] = resp[pos + 4] ^ 0x21;
                    ipBytes[1] = resp[pos + 5] ^ 0x12;
                    ipBytes[2] = resp[pos + 6] ^ 0xA4;
                    ipBytes[3] = resp[pos + 7] ^ 0x42;
                } else {
                    std::memcpy(ipBytes, resp + pos + 4, 4);
                }
                char ipStr[INET_ADDRSTRLEN]{};
                if (inet_ntop(AF_INET, ipBytes, ipStr, sizeof(ipStr))) {
                    return std::string(ipStr);
                }
            }
            pos += (attrLen + 3) & ~size_t(3);
        }
    }

    return {};
}

namespace {
    bool isLocalUdpPortAvailable(uint16_t port) {
        if (port == 0) return false;
        SocketHandle fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (fd == kInvalidSocket) return false;

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port = htons(port);

        const bool ok = (::bind(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == 0);
        closeSocket(fd);
        return ok;
    }
}

NatTraversalResult NatTraversal::mapUdpPortAndQueryExternalIp(const std::string& localLanIp,
                                                               uint16_t startPort,
                                                               uint16_t endPort,
                                                               uint32_t leaseSeconds,
                                                               const std::string& description) {
    ScopedWsa wsa;
    NatTraversalResult out;
    const std::string effectiveDesc = description.empty() ? "ProjectGirigara" : description;

    const uint16_t effectiveEnd = (endPort >= startPort) ? endPort : startPort;

    const std::string location = discoverUpnpLocation(1500);
    if (!location.empty()) {
        std::string host, path;
        uint16_t descPort = 80;
        if (parseHttpUrl(location, host, descPort, path)) {
            std::ostringstream getReq;
            getReq << "GET " << path << " HTTP/1.1\r\n"
                   << "Host: " << host << ":" << descPort << "\r\n"
                   << "Connection: close\r\n\r\n";
            const std::string xml = httpRequest(host, descPort, getReq.str(), 1800);

            std::string svcType, ctrlPath;
            if (findUpnpService(xml, svcType, ctrlPath)) {
                out.upnpDiscovered = true;
                out.serviceType = svcType;
                if (startsWith(ctrlPath, "http://")) {
                    out.gatewayControl = ctrlPath;
                } else {
                    if (ctrlPath.empty() || ctrlPath.front() != '/') ctrlPath = "/" + ctrlPath;
                    out.gatewayControl = "http://" + host + ":" + std::to_string(descPort) + ctrlPath;
                }

                // 1. 查詢路由器外網 IP（摩鐵IP）
                const std::string ipResp = sendSoapAction(out.gatewayControl, out.serviceType, "GetExternalIPAddress", "");
                out.externalIp = extractXmlTag(ipResp, "NewExternalIPAddress");

                // 2. 逐一嘗試 startPort..effectiveEnd 向路由器申請 UDP NAT 埠轉發，避開 UPnP 撞車
                for (uint32_t p = startPort; p <= effectiveEnd; ++p) {
                    const uint16_t cand = static_cast<uint16_t>(p);

                    // 若候選端口不是目前已綁定的 startPort，先確認本機該 UDP 端口未被其他程式佔用
                    if (cand != startPort && !isLocalUdpPortAvailable(cand)) {
                        continue;
                    }

                    // 先查詢路由器上是否已有此外部端口映射，避免覆寫同區網其他裝置或其他程式的映射
                    std::ostringstream queryArgs;
                    queryArgs << "<NewRemoteHost></NewRemoteHost>"
                              << "<NewExternalPort>" << cand << "</NewExternalPort>"
                              << "<NewProtocol>UDP</NewProtocol>";
                    const std::string existingResp = sendSoapAction(
                        out.gatewayControl, out.serviceType, "GetSpecificPortMappingEntry", queryArgs.str());
                    if (existingResp.find("200 OK") != std::string::npos) {
                        const std::string existingClient = extractXmlTag(existingResp, "NewInternalClient");
                        const std::string existingDesc = extractXmlTag(existingResp, "NewPortMappingDescription");
                        const bool ownedByOtherDevice = !existingClient.empty() && existingClient != localLanIp;
                        const bool ownedByOtherApp = (existingClient == localLanIp) &&
                                                     !existingDesc.empty() &&
                                                     existingDesc != effectiveDesc;
                        if (ownedByOtherDevice || ownedByOtherApp) {
                            continue;
                        }
                    }

                    std::ostringstream mapArgs;
                    mapArgs << "<NewRemoteHost></NewRemoteHost>"
                            << "<NewExternalPort>" << cand << "</NewExternalPort>"
                            << "<NewProtocol>UDP</NewProtocol>"
                            << "<NewInternalPort>" << cand << "</NewInternalPort>"
                            << "<NewInternalClient>" << localLanIp << "</NewInternalClient>"
                            << "<NewEnabled>1</NewEnabled>"
                            << "<NewPortMappingDescription>" << effectiveDesc << "</NewPortMappingDescription>"
                            << "<NewLeaseDuration>" << leaseSeconds << "</NewLeaseDuration>";
                    const std::string mapResp = sendSoapAction(
                        out.gatewayControl, out.serviceType, "AddPortMapping", mapArgs.str());
                    if (mapResp.find("200 OK") != std::string::npos) {
                        out.portMapped = true;
                        out.mappedPort = cand;
                        out.detailMessage = "UPnP NAT 鑿洞成功（端口 " + std::to_string(cand) + "）";
                        break;
                    }
                }

                if (!out.portMapped) {
                    if (effectiveEnd > startPort) {
                        out.detailMessage = "UPnP 預設端口 " + std::to_string(startPort) + "~" +
                                            std::to_string(effectiveEnd) + " 均無法映射";
                    } else {
                        out.detailMessage = "路由器支援 UPnP 但拒絕埠轉發";
                    }
                }
            }
        }
    }

    // 若路由器未啟用 UPnP 或回傳空外網 IP，自動用 STUN 取得路由器公網 IP
    if (out.externalIp.empty() || out.externalIp == "0.0.0.0") {
        std::string stunIp = queryExternalIpViaStun();
        if (!stunIp.empty()) {
            out.externalIp = std::move(stunIp);
        }
        if (out.detailMessage.empty()) {
            out.detailMessage = "路由器未開 UPnP（僅取得外網IP）";
        }
    }

    return out;
}

bool NatTraversal::unmapUdpPort(const std::string& controlUrl,
                                   const std::string& serviceType,
                                   uint16_t port) {
    if (controlUrl.empty() || serviceType.empty() || port == 0) return false;
    ScopedWsa wsa;
    std::ostringstream args;
    args << "<NewRemoteHost></NewRemoteHost>"
         << "<NewExternalPort>" << port << "</NewExternalPort>"
         << "<NewProtocol>UDP</NewProtocol>";
    const std::string resp = sendSoapAction(controlUrl, serviceType, "DeletePortMapping", args.str());
    return resp.find("200 OK") != std::string::npos;
}
