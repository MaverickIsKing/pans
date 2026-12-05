#include <sstream>
#include <netdb.h>
#include <ifaddrs.h>
#include <limits>

#include <pans/address.h>
#include <pans/logger/log.h>
#include <pans/types.h>

namespace pans {

namespace {

LoggerPtr g_logger = PANS_LOG_NAME("system");

template<typename T>
T byteswapOnLittleEndian(T value) noexcept
{
    if constexpr (sizeof(T) == sizeof(u16))
    {
        return static_cast<T>(htons(static_cast<u16>(value)));
    }
    else
    {
        return static_cast<T>(htonl(static_cast<u32>(value)));
    }
}
 
template<typename T>
T CreateMask(u32 bits) noexcept
{
    constexpr auto width = sizeof(T) * 8;
    if(bits == 0)
    {
        return std::numeric_limits<T>::max();
    }
    if(bits >= width)
    {
        return 0;
    }
    return static_cast<T>(std::numeric_limits<T>::max() >> bits);
}

template<typename T>
u32 CountBits(T value) noexcept
{
    u32 result = 0;
    while(value)
    {
        value &= value - 1;
        ++result;
    }
    return result;
}

} // namespace

Address::ptr Address::LookupAny(const std::string& host, int family, int type, int protocol)
{
    std::vector<Address::ptr> result;
    if(Lookup(result, host, family, type, protocol))
    {
        return result[0];
    }
    return nullptr;
}

IPAddress::ptr Address::LookupAnyIPAdress(const std::string& host, int family, int type, int protocol)
{
    std::vector<Address::ptr> result;
    if(Lookup(result, host, family, type, protocol))
    {
        for(auto& i : result)
        {
            IPAddress::ptr v = std::dynamic_pointer_cast<IPAddress>(i);
            if(v)
            {
                return v;
            }
        }
    }
    return nullptr;
}

bool Address::Lookup(std::vector<Address::ptr>& result, const std::string& host, int family, int type, int protocol)
{
    addrinfo hints{}, *results{}, *next{};
    hints.ai_flags = 0;
    hints.ai_family = family;
    hints.ai_socktype = type;
    hints.ai_protocol = protocol;
    hints.ai_addrlen = 0;
    hints.ai_canonname = NULL;
    hints.ai_addr = NULL;
    hints.ai_next = NULL;

    std::string node;
    const char* service = NULL;
    if(!host.empty() && host[0] == '[')
    {
        const char* endipv6 = (const char*)memchr(host.c_str() + 1, ']', host.size() - 1);
        if(endipv6)
        {
            if(*(endipv6 + 1) == ':')
            {
                service = endipv6 + 2;
            }
            node = host.substr(1, endipv6 - host.c_str() - 1);
        }
    }
    if(node.empty())
    {
        service = (const char*)memchr(host.c_str(), ':', host.size());
        if(service)
        {
            if(memchr(service + 1, ':', host.c_str() + host.size() - service - 1))
            {
                node = host.substr(0, service - host.c_str());
                ++service;
            }
            else
            {
                service = nullptr;
            }
        }
    }
    if(node.empty())
    {
        node = host;
    }
    int error = getaddrinfo(node.c_str(), service, &hints, &results);
    if(error)
    {
        LOG_ERROR << "Address::Lookup getaddrinfo(" << host << ", " << family << ", " << type << ", " << protocol << ", error = " << error << "errstr = " << gai_strerror(error);
        return false;
    }
    const std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> guard(results, freeaddrinfo);
    next = results;
    while(next)
    {
        result.push_back(Create(next->ai_addr, (socklen_t)next->ai_addrlen));
        next = next->ai_next;
    }
    return !result.empty();
}

bool Address::GetInterfaceAddresses(std::multimap<std::string, std::pair<Address::ptr, u32>>& result, int family)
{
    ifaddrs* next = nullptr, *results = nullptr;
    if(getifaddrs(&results) !=0)
    {
        LOG_ERROR << "Address::GetInterfaceAddresses getifaddrs error, errno= " << errno << " errstr = " << strerror(errno);
        return false;
    }
    try
    {
        for(next = results; next; next = next->ifa_next)
        {
            if(next->ifa_addr == nullptr || next->ifa_netmask == nullptr || next->ifa_name == nullptr)
            {
                continue;
            }
            Address::ptr addr;
            u32 prefix_len = INVALID32;
            if(family != AF_UNSPEC && family != next->ifa_addr->sa_family)
            {
                continue;
            }
            switch(next->ifa_addr->sa_family)
            {
                case AF_INET:
                {
                    addr = Create(next->ifa_addr, sizeof(sockaddr_in));
                    u32 netmask = ((sockaddr_in*)next->ifa_netmask)->sin_addr.s_addr;
                    prefix_len = CountBits(netmask);
                }
                break;
                case AF_INET6:
                {
                    addr = Create(next->ifa_addr, sizeof(sockaddr_in6));
                    in6_addr& netmask = ((sockaddr_in6*)next->ifa_netmask)->sin6_addr;
                    prefix_len = 0;
                    for(int i = 0; i < 16; ++i)
                    {
                        prefix_len += CountBits(netmask.s6_addr[i]);
                    }
                }
                break;
                default:
                break;
            }
            if(addr)
            {
                result.insert(std::make_pair(next->ifa_name, std::make_pair(addr, prefix_len)));
            }
        }
    }
    catch(...)
    {
        LOG_ERROR << "Address::GetInterfaceAddresses execption";
        freeifaddrs(results);
        return false;
    }
    freeifaddrs(results);
    return !result.empty();
}

bool Address::GetInterfaceAddresses(std::vector<std::pair<Address::ptr, u32>>& result, const std::string& iface, int family)
{
    if(iface.empty() || iface == "*")
    {
        if(family == AF_INET6)
        {
            result.push_back(std::make_pair(std::make_shared<IPv6Address>(), 0U));
        }
        else if(family == AF_INET || family == AF_UNSPEC)
        {
            result.push_back(std::make_pair(std::make_shared<IPv4Address>(), 0U));
        }
        return !result.empty();
    }
    std::multimap<std::string, std::pair<Address::ptr, u32>> results;
    if(!GetInterfaceAddresses(results, family))
    {
        return false;
    }
    auto its = results.equal_range(iface);
    for(; its.first != its.second; ++its.first)
    {
        result.push_back(its.first->second);
    }
    return !result.empty();
}

int Address::getFamily() const noexcept
{
    return getAddr()->sa_family;
}

std::string Address::toString() const
{
    std::stringstream ss;
    insert(ss);
    return ss.str();
}

}// namespace pans