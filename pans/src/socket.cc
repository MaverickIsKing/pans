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
        return false;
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
    if(ms < 0)
    {
        ms = 0;   
    }
    struct timeval tv{int(ms / 1000), int(ms % 1000 * 1000)};
    (void)setOption(SOL_SOCKET, SO_SNDTIMEO, tv);
}

void Socket::setRecvTimeout(s64 ms)
{
    if(ms < 0)
    {
        ms = 0;   
    }
    struct timeval tv{int(ms / 1000), int(ms % 1000 * 1000)};
    (void)setOption(SOL_SOCKET, SO_RCVTIMEO, tv);
}

Socket::ptr Socket::accept()
{
    auto client = std::make_shared<Socket>(m_family, m_type, m_protocol);
    return acceptInto(*client) ? client : nullptr;
}

bool Socket::acceptInto(Socket& target)
{
    if(target.isValid())
    {
        errno = EBUSY;
        return false;
    }
    const int listeningFd = getSocket();
    const int fd = ::accept(listeningFd, nullptr, nullptr);
    if(fd < 0)
    {
        LOG_ERROR << "accept(" << listeningFd << ") errno = " << errno << " errstr = " << strerror(errno);
        return false;
    }
    target.m_sock = fd;
    try
    {
        if(target.init(fd))
        {
            return true;
        }
    }
    catch(...)
    {
        (void)target.close();
        throw;
    }
    (void)target.close();
    return false;
}

bool Socket::bind(const Address::ptr& a)
{
    if(!validAddress(a) || !newSock())
    {
        return false;
    }
    if(::bind(m_sock, a->getAddr(), a->getAddrLen()))
    {
        LOG_ERROR << "bind error, errno = " << errno << " errstr = " << strerror(errno);
        return false;
    }
    if(!getLocalAddress())
    {
        return false;
    }
    return true;
}

bool Socket::listen(int backlog)
{
    if(!isValid())
    {
        LOG_ERROR << "listen to invalid sock";
        return false;
    }
    if(::listen(m_sock, backlog))
    {
        LOG_ERROR << "listen error, errno = " << errno << " errstr = " << strerror(errno);
        return false;
    }
    return true;
}

bool Socket::connect(const Address::ptr& a, u64 timeout)
{
    if(!validAddress(a) || !newSock())
    {
        return false;
    }
    if(timeout == INVALID64)
    {
        if(::connect(m_sock, a->getAddr(), a->getAddrLen()))
        {
            LOG_ERROR << "sock = " << m_sock << " connect(" << *a << ") timeout = " << -1 << " errno = " << errno << " errstr = " << strerror(errno);
            return false;
        }
    }
    else
    {
        if(::connect_with_timeout(m_sock, a->getAddr(), a->getAddrLen(), timeout))
        {
            LOG_ERROR << "sock = " << m_sock << " connect(" << *a << ") timeout = " << timeout << " errno = " << errno << " errstr = " << strerror(errno);
            return false;
        }
    }
    m_connected = true;
    m_remoteAddress = a;
    (void)getRemoteAddress();
    (void)getLocalAddress();
    return true;
}

bool Socket::reconnect(u64 timeout)
{
    if(!m_remoteAddress)
    {
        LOG_ERROR << "reconnect to remote address with nullptr";
        return false;
    }
    m_localAddress.reset();
    return connect(m_remoteAddress, timeout);
}

bool Socket::close() noexcept
{
    m_connected = false;
    int fd = m_sock.exchange(-1);
    return fd < 0 || ::close(fd) == 0;
}

bool Socket::shutdown(int direction)
{
    return ::shutdown(m_sock, direction) == 0;
}

ssize_t Socket::send(const void* buffer, size_t length, int flags)
{
    if(isConnected())
    {
        return ::send(m_sock, buffer, length, flags);
    }
    return -1;
}
ssize_t Socket::send(const iovec* buffers, size_t length, int flags)
{
    if(isConnected())
    {
        msghdr msg{};
        msg.msg_iov = (iovec*)buffers;
        msg.msg_iovlen = length;
        return ::sendmsg(m_sock, &msg, flags);
    }
    return -1;
}
ssize_t Socket::recv(void* buffer, size_t length, int flags)
{
    if(isConnected())
    {
        return ::recv(m_sock, buffer, length, flags);
    }
    return -1;
}
ssize_t Socket::recv(iovec* buffers, size_t length, int flags)
{
    if(isConnected())
    {
        msghdr msg{};
        msg.msg_iov = (iovec*)buffers;
        msg.msg_iovlen = length;
        return ::recvmsg(m_sock, &msg, flags);
    }
    return -1;
}


ssize_t Socket::sendTo(const void* buffer, size_t length, const Address::ptr& to, int flags)
{
    if(isConnected())
    {
        return ::sendto(m_sock, buffer, length, flags, to->getAddr(), to->getAddrLen());
    }
    return -1;
}
ssize_t Socket::sendTo(const iovec* buffers, size_t count, const Address::ptr& to, int flags)
{
    if(isConnected())
    {
        msghdr msg{};
        msg.msg_iov = (iovec*)buffers;
        msg.msg_iovlen = count;
        msg.msg_name = to->getAddr();
        msg.msg_namelen = to->getAddrLen();
        return ::sendmsg(m_sock, &msg, flags);
    }
    return -1;
}
ssize_t Socket::recvFrom(void* buffer, size_t length, Address::ptr from, int flags)
{
    if(isConnected())
    {
        socklen_t len = from->getAddrLen();
        return ::recvfrom(m_sock, buffer, length, flags, from->getAddr(), &len);
    }
    return -1;
}
ssize_t Socket::recvFrom(iovec* buffers, size_t count, Address::ptr from, int flags)
{
    if(isConnected())
    {
        msghdr msg{};
        msg.msg_iov = (iovec*) buffers;
        msg.msg_iovlen = count;
        msg.msg_name = from->getAddr();
        msg.msg_namelen = from->getAddrLen();
        return ::recvmsg(m_sock, &msg, flags);
    }
    return -1;
}    
ssize_t Socket::recvFromAny(void* buffer, size_t length, Address::ptr& from, int flags)
{
    if(isConnected())
    {
        sockaddr_storage storage{};
        socklen_t len = sizeof(storage);
        auto ret = ::recvfrom(m_sock, buffer, length, flags, reinterpret_cast<sockaddr*>(&storage), &len);
        if(ret >= 0)
        {
            from = Address::Create(reinterpret_cast<sockaddr*>(&storage), len);
        }
        return ret;
    }
    return -1;
}
ssize_t Socket::recvFrom(mmsghdr* buffers, unsigned batch_size, int flags, timespec* timeout)
{
    if(isConnected())
    {
        return recvmmsg(m_sock, buffers, batch_size, flags, timeout);
    }
    return -1;
}

Address::ptr Socket::getLocalAddress()
{
    if(m_localAddress)
    {
        return m_localAddress;
    }
    sockaddr_storage a{};
    socklen_t n = sizeof(a);
    if(::getsockname(m_sock, reinterpret_cast<sockaddr*>(&a), &n))
    {
        LOG_ERROR << "getsockname error sock = " << m_sock << " errno = " << errno << " errstr = " << strerror(errno);
        return std::make_shared<UnknownAddress>(m_family);
    }
    m_localAddress = Address::Create(reinterpret_cast<sockaddr*>(&a), n);
    return m_localAddress;
}

Address::ptr Socket::getRemoteAddress()
{
    if(m_remoteAddress)
    {
        return m_remoteAddress;
    }
    sockaddr_storage a{};
    socklen_t n = sizeof(a);
    if(::getpeername(m_sock, reinterpret_cast<sockaddr*>(&a), &n))
    {
        LOG_ERROR << "getpeername error sock = " << m_sock << " errno = " << errno << " errstr = " << strerror(errno);
        return std::make_shared<UnknownAddress>(m_family);
    }
    m_remoteAddress = Address::Create(reinterpret_cast<sockaddr*>(&a), n);
    return m_remoteAddress;
}

int Socket::getError() const
{
    int error = 0;
    return getOption(SOL_SOCKET, SO_ERROR, error) ? error : errno;
}

bool Socket::cancelRead()
{
    auto c = FdManager::Instance().get(m_sock);
    if(c)
    {
        c->cancelWait(true);
    }
    return IOManager::CancelEventAcrossManagers(m_sock, IOManager::Event::READ);
}

bool Socket::cancelWrite()
{
    auto c = FdManager::Instance().get(m_sock);
    if(c)
    {
        c->cancelWait(false);
    }
    return IOManager::CancelEventAcrossManagers(m_sock, IOManager::Event::WRITE);
}

bool Socket::cancelAccept()
{
    return cancelRead();
}

bool Socket::cancelAll()
{
    const int fd = getSocket();
    if(auto ctx = FdManager::Instance().get(fd))
    {
        ctx->cancelWait(true);
        ctx->cancelWait(false);
    }
    return IOManager::CancelFdAcrossManagers(fd);
}

}// namespace pans