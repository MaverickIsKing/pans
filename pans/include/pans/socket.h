#ifndef PANS_INCLUDE_PANS_SOCKET_H
#define PANS_INCLUDE_PANS_SOCKET_H

#include <atomic>
#include <mutex>
#include <span>
#include <type_traits>
#include <sys/uio.h>
#include <openssl/types.h>
#include <openssl/ssl.h>

#include <pans/address.h>
#include <pans/types.h>

namespace pans {

class Socket : public std::enable_shared_from_this<Socket>
{
public:
    using ptr = std::shared_ptr<Socket>;
    using weak_ptr = std::weak_ptr<Socket>;

    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&&) = delete;
    Socket& operator=(Socket&&) = delete;

    enum Type { TCP = SOCK_STREAM, UDP = SOCK_DGRAM };
    enum Family { IPv4 = AF_INET, IPv6 = AF_INET6, UNIX = AF_UNIX };

    [[nodiscard]] static ptr CreateTCP(const Address::ptr& address);
    [[nodiscard]] static ptr CreateUDP(const Address::ptr& address);
    //ipv4 sockets
    [[nodiscard]] static ptr CreateTCPSocket();
    [[nodiscard]] static ptr CreateUDPSocket();
    //ipv6 sockets
    [[nodiscard]] static ptr CreateTCPSocket6();
    [[nodiscard]] static ptr CreateUDPSocket6();

    [[nodiscard]] static ptr CreateUnixTCPSocket();
    [[nodiscard]] static ptr CreateUnixUDPSocket();

    Socket(int family, int type, int protocol = 0) noexcept;

    virtual ~Socket() noexcept;

    [[nodiscard]] s64 getSendTimeout() const;
    [[nodiscard]] s64 getRecvTimeout() const;

    void setSendTimeout(s64 milliseconds);
    void setRecvTimeout(u64 milliseconds);
    void setSendTimeout(std::chrono::milliseconds duration) { setSendTimeout(duration.count()); }
    void setRecvTimeout(std::chrono::milliseconds duration) { setRecvTimeout(duration.count()); }

    [[nodiscard]] bool getOption(int level, int option, void* value, socklen_t length) const;
    [[nodiscard]] bool setOption(int level, int option, const void* value, socklen_t length);

    template<typename T>
    requires std::is_trivially_copyable_v<T>
    [[nodiscard]] bool getOption(int level, int option, T& value) const
    {
        socklen_t length = sizeof(T);
        return getOption(level, option, &value, length);
    }

    template <typename T>
    requires std::is_trivially_copyable_v<T>
    [[nodiscard]] bool setOption(int level, int option, const T& value) const
    {
        return setOption(level, option, &value, sizeof(T));
    }

    [[nodiscard]] virtual ptr accept();

    [[nodiscard]] virtual bool bind(const Address::ptr& address);

    [[nodiscard]] virtual bool connect(const Address::ptr& address, u64 timeout_ms = INVALID64);

    [[nodiscard]] virtual bool reconnect(u64 timeout_ms = INVALID64);

    [[nodiscard]] virtual bool listen(int backlog = SOMAXCONN);

    [[nodiscard]] virtual bool close() noexcept;

    // tcp has two way connection, we can block one side but still maintain the socket
    [[nodiscard]] bool shutdown(int direction = SHUT_RDWR);

    [[nodiscard]] virtual ssize_t send(const void* buffer, size_t length, int flags = 0);
    [[nodiscard]] virtual ssize_t send(const iovec* buffers, size_t length, int flags = 0);
    [[nodiscard]] virtual ssize_t recv(void* buffer, size_t length, int flags = 0);
    [[nodiscard]] virtual ssize_t recv(iovec* buffers, size_t length, int flags = 0);

    template<typename Char, size_t Extent>
    requires std::is_same_v<std::remove_const_t<Char>, char>
    [[nodiscard]] ssize_t send(std::span<Char, Extent> data, int flags = 0)
    {
        return send(data.data(), data.size(), flags);
    }

    template<size_t Extent>
    [[nodiscard]] ssize_t recv(std::span<char, Extent> data, int flags = 0)
    {
        return recv(data.data(), data.size(), flags);
    }

};

}// namespace pans

#endif