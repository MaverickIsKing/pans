#include <openssl/err.h>
#include <netinet/tcp.h>
#include <pans/socket.h>

#include <pans/hook.h>
#include <pans/fd_manager.h>
#include <pans/iomanager.h>
#include <pans/logger/log.h>

namespace pans {
namespace {

LoggerPtr g_logger = PANS_LOG_NAME("system");

}// namespace

Socket::ptr Socket::CreateTCP(const Address::ptr& a)
{
    if(!a)
    {
        errno = EINVAL;
        return {};
    }
    return std::make_shared<Socket>(a->getFamily(), TCP);
}

Socket::ptr Socket::CreateUDP(const Address::ptr& a)
{
    if(!a)
    {
        errno = EINVAL;
        return {};
    }
    auto s = std::make_shared<Socket>(a->getFamily(), UDP);
    s->m_connected = true;
    return s->newSock() ? s : nullptr;
}

Socket::ptr Socket::CreateTCPSocket()
{
    return std::make_shared<Socket>(IPv4, TCP); 
}

Socket::ptr Socket::CreateTCPSocket6()
{
    return std::make_shared<Socket>(IPv6, TCP); 
}

Socket::ptr Socket::CreateUnixTCPSocket()
{
    return std::make_shared<Socket>(UNIX, TCP);
}

Socket::ptr Socket::CreateUDPSocket()
{
    return CreateUDP(std::make_shared<IPv4Address>());
}

Socket::ptr Socket::CreateUDPSocket6()
{
    return CreateUDP(std::make_shared<IPv6Address>());
}

Socket::ptr Socket::CreateUnixUDPSocket()
{
    return CreateUDP(std::make_shared<UnixAddress>());
}

Socket::Socket(int family, int type, int protocol) noexcept : m_family(family), m_type(type), m_protocol(protocol)
{}

Socket::~Socket()
{
    (void)close();
}

bool Socket::validAddress(const Address::ptr& a) const noexcept
{
    if(!a || a->getFamily() != m_family)
    {
        LOG_ERROR << "invalid address family, expected = " << m_family << ", given = " << (a? a->getFamily() : -1);
        errno = EAFNOSUPPORT;
        return false;
    }
    return true;
}

bool Socket::newSock()
{
    if(isValid())
    {
        return true;
    }
    m_sock = ::socket(m_family, m_type | SOCK_CLOEXEC, m_protocol);
    if(!isValid())
    {
        LOG_ERROR << "Socket::newSock() error, errno = " << errno << " errstr = " << strerror(errno);
        return false;
    }
    initSock();
    return true;
}

void Socket::initSock()
{
    int one = 1;
    (void)setOption(SOL_SOCKET, SO_REUSEADDR, one);
    if(m_type == TCP && m_family != UNIX)
    {
        (void)setOption(IPPROTO_TCP, TCP_NODELAY, one);
    }
}

bool Socket::init(int fd)
{
    FdCtx::ptr ctx = FdManager::Instance().get(fd);
    if(ctx && ctx->isSocket() && !ctx->isClosed())
    {
        m_sock.store(fd, std::memory_order_relaxed);
        m_connected = true;
        initSock();
        (void)getLocalAddress();
        (void)getRemoteAddress();
        return true;
    }
    return false;
}

bool Socket::getOption(int level, int option, void* value, socklen_t* length) const
{
    return ::getsockopt(m_sock, level, option, value, length) == 0;
}

bool Socket::setOption(int level, int option, const void* value, socklen_t length)
{
    if(::setsockopt(m_sock, level, option, value, length) != 0)
    {
        LOG_ERROR << "setOption sock = " << m_sock << " level = " << level << " errno = " << errno << " errstr = " << strerror(errno);
    }
    return true;
}

s64 Socket::getSendTimeout() const
{
    FdCtx::ptr ctx = FdManager::Instance().get(m_sock);
    if(ctx)
    {
        return ctx->getTimeout(SO_SNDTIMEO);
    }
    return -1;
}

s64 Socket::getRecvTimeout() const
{
    FdCtx::ptr ctx = FdManager::Instance().get(m_sock);
    if(ctx)
    {
        return ctx->getTimeout(SO_RCVTIMEO);
    }
    return -1;
}

void Socket::setSendTimeout(s64 ms)
{
    struct timeval tv{int(ms / 1000), int(ms % 1000 * 1000)};
    (void)setOption(SOL_SOCKET, SO_SNDTIMEO, tv);
}

void Socket::setRecvTimeout(s64 ms)
{
    struct timeval tv{int(ms / 1000), int(ms % 1000 * 1000)};
    (void)setOption(SOL_SOCKET, SO_RCVTIMEO, tv);
}

}// namespace pans