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
    void setRecvTimeout(s64 milliseconds);
    void setSendTimeout(std::chrono::milliseconds duration) { setSendTimeout(duration.count()); }
    void setRecvTimeout(std::chrono::milliseconds duration) { setRecvTimeout(duration.count()); }

    [[nodiscard]] bool getOption(int level, int option, void* value, socklen_t* length) const;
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

    [[nodiscard]] virtual ssize_t sendTo(const void* buffer, size_t length, const Address::ptr& to, int flags = 0);
    [[nodiscard]] virtual ssize_t sendTo(const iovec* buffers, size_t counter, const Address::ptr& to, int flags = 0);
    [[nodiscard]] virtual ssize_t recvFrom(void* buffer, size_t length, Address::ptr from, int flags = 0);
    [[nodiscard]] virtual ssize_t recvFrom(iovec* buffers, size_t count, Address::ptr from, int flags = 0);

    [[nodiscard]] virtual ssize_t recvFromAny(void* buffer, size_t length, Address::ptr& from, int flags = 0);
    [[nodiscard]] virtual ssize_t recvFrom(mmsghdr* buffers, unsigned batch_size, int flags = 0, timespec* timeout = nullptr);
    
    [[nodiscard]] virtual Address::ptr getLocalAddress();
    [[nodiscard]] Address::ptr getRemoteAddress();

    [[nodiscard]] int getFamily() const noexcept { return m_family; }
    [[nodiscard]] int getType() const noexcept { return m_type; }
    [[nodiscard]] int getProtocol() const noexcept { return m_protocol; }
    [[nodiscard]] bool isConnected() const noexcept { return m_connected; }
    [[nodiscard]] bool isValid() const noexcept { return m_sock >= 0; }
    [[nodiscard]] int getSocket() const noexcept { return m_sock; }
    [[nodiscard]] int getError() const;

    virtual std::ostream& dump(std::ostream& os) const;
    [[nodiscard]] virtual std::string toString() const;
    
    [[nodiscard]] bool cancelRead();
    [[nodiscard]] bool cancelWrite();
    [[nodiscard]] bool cancelAccept();
    [[nodiscard]] bool cancelAll();
protected:
    [[nodiscard]] bool acceptInto(Socket& target);
    [[nodiscard]] virtual bool init(int fd);
    [[nodiscard]] bool newSock();
    void initSock();
    [[nodiscard]] bool validAddress(const Address::ptr& address) const noexcept;
protected:
    std::atomic<int> m_sock{-1};
    int m_family;
    int m_type;
    int m_protocol;
    std::atomic<bool> m_connected{false};
    Address::ptr m_localAddress;
    Address::ptr m_remoteAddress;
};

class SSLSocket : public Socket
{
public:
    using ptr = std::shared_ptr<SSLSocket>;

    [[nodiscard]] static ptr CreateTCP(const Address::ptr& address);
    [[nodiscard]] static ptr CreateTCPSocket();
    [[nodiscard]] static ptr CreateTCPSocket6();

    SSLSocket(int family, int type = TCP, int protocol = 0) noexcept;

    [[nodiscard]] Socket::ptr accept() override;
    [[nodiscard]] ptr acceptTransport();
    [[nodiscard]] bool acceptHandshake();
    [[nodiscard]] bool connect(const Address::ptr& address, u64 timeout_ms = INVALID64) override;
    [[nodiscard]] bool close() noexcept override;
    [[nodiscard]] ssize_t send(const void* buffer, size_t length, int flags = 0) override;
    [[nodiscard]] ssize_t send(const iovec* buffers, size_t length, int flags = 0) override;
    [[nodiscard]] ssize_t recv(void* buffer, size_t length, int flags = 0) override;
    [[nodiscard]] ssize_t recv(iovec* buffers, size_t length, int flags = 0) override;
    [[nodiscard]] ssize_t sendTo(const void* buffer, size_t length, const Address::ptr& to, int flags = 0) override;
    [[nodiscard]] ssize_t sendTo(const iovec* buffers, size_t counter, const Address::ptr& to, int flags = 0) override;
    [[nodiscard]] ssize_t recvFrom(void* buffer, size_t length, Address::ptr from, int flags = 0) override;
    [[nodiscard]] ssize_t recvFrom(iovec* buffers, size_t count, Address::ptr from, int flags = 0) override;
    [[nodiscard]] ssize_t recvFromAny(void* buffer, size_t length, Address::ptr& from, int flags = 0) override;
    [[nodiscard]] ssize_t recvFrom(mmsghdr* buffers, unsigned batch_size, int flags = 0, timespec* timeout = nullptr) override;

    [[nodiscard]] bool loadCertificates(const std::string& certificate, const std::string& key);
    void setPeerVerification(bool enabled, std::string ca_file = {}, std::string server_name = {});
    std::ostream& dump(std::ostream& stream) const override;
private:
    [[nodiscard]] bool tlsInit();
    [[nodiscard]] bool setVerification();
    [[nodiscard]] bool connectHandshake();
private:
    struct ClientVerification
    {
        bool verifyPeer{true};
        std::string caFile;
        std::string serverName;
    };
    std::shared_ptr<SSL_CTX> m_ctx;
    std::unique_ptr<SSL, decltype(&SSL_free)> m_ssl{nullptr, SSL_free};
    std::unique_ptr<ClientVerification> m_clientVerification;
};

std::ostream& operator<<(std::ostream& stream, const Socket& socket);

}// namespace pans

#endif