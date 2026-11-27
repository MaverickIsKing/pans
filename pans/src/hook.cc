#include <dlfcn.h>
#include <mutex>
#include <poll.h>

#include <pans/hook.h>
#include <pans/fiber.h>
#include <pans/iomanager.h>
#include <pans/config/config.h>
#include <pans/fd_manager.h>

#define HOOK_FUN(XX) \
    XX(sleep)        \
    XX(usleep)       \
    XX(nanosleep)    \
    XX(socket)       \
    XX(socketpair)   \
    XX(connect)      \
    XX(accept)       \
    XX(read)         \
    XX(readv)        \
    XX(recv)         \
    XX(recvfrom)     \
    XX(recvmsg)      \
    XX(recvmmsg)     \
    XX(write)        \
    XX(writev)       \
    XX(send)         \
    XX(sendto)       \
    XX(sendmsg)      \
    XX(close)        \
    XX(fcntl)        \
    XX(ioctl)        \
    XX(getsockopt)   \
    XX(setsockopt)

#ifdef __INTELLISENSE__
#pragma diag_suppress 1094
#endif

namespace pans {

namespace {

thread_local bool t_hook_enable = false;
std::atomic<u64> s_connect_timeout{5000};

__attribute__((constructor(101))) void hook_init() noexcept
{
    static std::once_flag once;
    try
    {
        std::call_once(once, [](){
#define XX(name) \
            name ## _f = reinterpret_cast<name ## _fun>(dlsym(RTLD_NEXT, #name));\
            if(name ## _f == nullptr) std::abort();
            HOOK_FUN(XX)
#undef XX
        });
    }
    catch(...)
    {
        std::abort();
    }
}

bool HookRuntimeAvaliable() noexcept
{
    return IsHookEnable() && IOManager::GetThis() != nullptr && Fiber::GetThis() != nullptr;
}

FdCtx::ptr GetFdContext(int fd, bool auto_create = false) noexcept
{
    try
    {
        return FdManager::Instance().get(fd, auto_create);
    }
    catch(...)
    {
        return nullptr;
    }
}

struct WaitState
{
    static constexpr int PENDING = 0;
    static constexpr int READY = 1;
    IOManager* iom{nullptr};
    Fiber::ptr fiber;
    std::atomic<int> outcome{PENDING};
    std::atomic<bool> armed{false};
    std::atomic<bool> scheduled{false};

    bool claim(int value) noexcept
    {
        int expected = PENDING;
        return outcome.compare_exchange_strong(expected, value);
    }

    void schedule() noexcept
    {
        if(!armed.load() || scheduled.exchange(true, std::memory_order_acq_rel))
        {
            return;
        }
        try
        {
            if(fiber->getState() == Fiber::State::WAITING)
            {
                (void)fiber->wake();
            }
            iom->addTask(fiber);
        }
        catch(...)
        {

        }
    }

    void arm() noexcept
    {
        armed.store(true);
        if(outcome.load() != PENDING)
        {
            schedule();
        }
    }
};

class WaitRegistration final
{
public:
    WaitRegistration(IOManager& iom, const std::shared_ptr<WaitState>& tinfo) : m_iom(iom), m_id(iom.registerCancellationAction([tinfo](){
        if(tinfo->claim(ECANCELED))
        {
            tinfo->schedule();
        }
    }))
    {}
    ~WaitRegistration()
    {
        m_iom.unregisterCancellationAction(m_id);
    }

    explicit operator bool() const noexcept
    {
        return m_id != 0;
    }
private:
    IOManager& m_iom;
    u64 m_id;
};

int WaitForEvent(int fd, IOManager::Event event, u64 timeout_ms, const FdCtx::ptr& ctx = {}, u64 epoch = 0, const std::atomic<bool>* stop_flag = nullptr) noexcept
{
    try
    {
        IOManager* iom = IOManager::GetThis();
        Fiber::ptr fiber = Fiber::GetThis();
        if(!iom || !fiber || fiber->getState() != Fiber::State::EXEC)
        {
            errno = ENOTSUP;
            return -1;
        }
        auto tinfo = std::make_shared<WaitState>();
        tinfo->iom = iom;
        tinfo->fiber = std::move(fiber);
        WaitRegistration registration(*iom, tinfo);
        if(!registration)
        {
            errno = ECANCELED;
            return -1;
        }
        int ret = iom->addEvent(fd, event, [tinfo](){
            if(tinfo->claim(tinfo->iom->isShuttingDown() ? ECANCELED : WaitState::READY))
            {
                tinfo->schedule();
            }
        });
        if(ret != 0)
        {
            if(errno == 0)
            {
                errno = EIO;
            }
            return -1;
        }
        Timer::ptr timer;
        if(timeout_ms != INVALID64)
        {
            try
            {
                timer = iom->addTimer(timeout_ms, [tinfo, fd, event](){
                    if(!tinfo->claim(ETIMEDOUT))
                    {
                        return;
                    }
                    (void)tinfo->iom->cancelEvent(fd, event);
                    tinfo->schedule();
                });
            }
            catch(...)
            {
                (void)iom->delEvent(fd, event);
                if(iom->isShuttingDown())
                {
                    errno = ECANCELED;
                    return -1;
                }
                throw;
            }
        }
        if(((ctx && ctx->getCancelEpoch(event == IOManager::Event::READ) != epoch) || (stop_flag  && stop_flag->load(std::memory_order_acquire))) && tinfo->claim(ECANCELED))
        {
            (void)iom->cancelEvent(fd, event);
        }
        tinfo->arm();
        Fiber::YieldToHold(Fiber::WaitReason::IO);
        if(timer)
        {
            (void)timer->cancel();
        }
        int retcode = tinfo->outcome.load(std::memory_order_acquire);
        if(retcode == WaitState::READY)
        {
            return 0;
        }
        errno = retcode == WaitState::PENDING ? ECANCELED : retcode;
    }
    catch(const std::bad_alloc&)
    {
        errno = ENOMEM;
    }
    catch(...)
    {
        errno = EIO;
    }
    return -1;
}

template<typename OriginFun, typename... Args>
static ssize_t DoIO(int fd, OriginFun fun, IOManager::Event event, int timeout_so, Args&&... args) noexcept
{
    if(!HookRuntimeAvaliable())
    {
        return fun(fd, std::forward<Args>(args)...);
    }
    try
    {
        FdCtx::ptr ctx = FdManager::Instance().get(fd, true);
        if(!ctx || !ctx->isSocket() || ctx->getUserNonBlock())
        {
            return fun(fd, std::forward<Args>(args)...);
        }
        IOManager* iom = IOManager::GetThis();
        const u64 timeout_ms = ctx->getTimeout(timeout_so);
        const bool reading = event == IOManager::Event::READ;
        const u64 epoch = ctx->getCancelEpoch(reading);
retry:
        if(iom->isShuttingDown())
        {
            errno = ECANCELED;
            return -1;
        }
        if(ctx->isClosed())
        {
            errno = EBADF;
            return -1;
        }
        if(ctx->getCancelEpoch(reading) != epoch)
        {
            errno = ECANCELED;
            return -1;
        }
        ssize_t n = 0;
        do
        {
            n = fun(fd. std::forward<Args>(args)...);
        }
        while(n == -1 && errno == EINTR);
        if(n == -1 && (errno == EAGAIN || errno = EWOULDBLOCK))
        {
            if(WaitForEvent(fd, event, timeout_ms, ctx, epoch) != 0)
            {
                return -1;
            }
            goto retey;
        }
        return n;
    }
    catch(const std::bad_alloc&)
    {
        errno = ENOMEM;
    }
    catch(...)
    {
        errno = EIO;
    }
    return -1;
}

} // namespace

} // namespace pans

extern "C" {

#define XX(name) name ## _fun name ## _f = nullptr;
    HOOK_FUN(XX)
#undef XX
    
unsigned int sleep(unsigned int)
{

}


int usleep(useconds_t)
{

}


int nanosleep(const struct timespec*, struct timespec*)
{

}


int socket(int, int, int)
{

}


int socketpair(int, int, int, int[2])
{

}


int connect(int, const struct sockaddr*, socklen_t)
{

}


int accept(int, struct sockaddr*, socklen_t*)
{

}


ssize_t read(int fd, void* buf, size_t count)
{
    return pans::DoIO(fd, read_f, pans::IOManager::Event::READ, SO_RCVTIMEO, buf, count);
}


ssize_t readv(int fd, const struct iovec* iov, int iovcnt)
{
    return pans::DoIO(fd, readv_f, pans::IOManager::Event::READ, SO_RCVTIMEO, iov, iovcnt);
}


ssize_t recv(int sockfd, void* buf, size_t len, int flags)
{
    return pans::DoIO(sockfd, recv_f, pans::IOManager::Event::READ, SO_RCVTIMEO, buf, len, flags);
}


ssize_t recvfrom(int sockfd, void* buf, size_t len, int flags, struct sockaddr* src_addr, socklen_t* addrlen)
{
    return pans::DoIO(sockfd, recvfrom_f, pans::IOManager::Event::READ, SO_RCVTIMEO, buf, len, flags, src_addr, addrlen);
}


ssize_t recvmsg(int sockfd, struct msghdr* msg, int flags)
{
    return pans::DoIO(sockfd, recvmsg_f, pans::IOManager::Event::READ, SO_RCVTIMEO, msg, flags);
}


int recvmmsg(int sockfd, struct mmsghdr* msgvec, unsigned int vlen, int flags, struct timespec* timeout)
{
    return pans::DoIO(sockfd, recvmmsg_f, pans::IOManager::Event::READ, SO_RCVTIMEO, msgvec, vlen, flags, timeout);
}


ssize_t write(int fd, const void* buf, size_t count)
{
    return pans::DoIO(fd, write_f, pans::IOManager::Event::WRITE, SO_SNDTIMEO, buf, count);
}


ssize_t writev(int fd, const struct iovec* iov, int iovcnt)
{
    return pans::DoIO(fd, writev_f, pans::IOManager::Event::WRITE, SO_SNDTIMEO, iov, iovcnt);
}


ssize_t send(int s, const void* msg, size_t len, int flags)
{
    return pans::DoIO(s, send_f, pans::IOManager::Event::WRITE, SO_SNDTIMEO, msg, len, flags);
}


ssize_t sendto(int s, const void* msg, size_t len, int flags, const struct sockaddr* to, socklen_t tolen)
{
    return pans::DoIO(s, sendto_f, pans::IOManager::Event::WRITE, SO_SNDTIMEO, msg, len, flags, to, tolen);
}


ssize_t sendmsg(int s, const struct msghdr* msg, int flags)
{
    return pans::DoIO(s, sendmsg_f, pans::IOManager::Event::WRITE, SO_SNDTIMEO, msg, flags);
}


int close(int)
{

}


int fcntl(int, int, ...)
{

}


int ioctl(int, unsigned long, ...)
{

}


int getsockopt(int, int, int, void*, socklen_t*)
{

}


int setsockopt(int, int, int, const void*, socklen_t)
{

}


int connect_with_timeout(int fd, const struct sockaddr* address, socklen_t address_length, u64 timeout_ms)
{

}

} // extern "C"