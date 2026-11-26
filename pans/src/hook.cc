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

} // namespace

} // namespace pans

extern "C" {
    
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

int socketpair(int, int, int, int[2]);


int connect(int, const struct sockaddr*, socklen_t)
{

}


int accept(int, struct sockaddr*, socklen_t*)
{

}


ssize_t read(int, void*, size_t)
{

}


ssize_t readv(int, const struct iovec*, int)
{

}


ssize_t recv(int, void*, size_t, int)
{

}


ssize_t recvfrom(int, void*, size_t, int, struct sockaddr*, socklen_t*)
{

}


ssize_t recvmsg(int, struct msghdr*, int)
{

}


int recvmmsg(int, struct mmsghdr*, unsigned int, int, struct timespec*)
{

}


ssize_t write(int, const void*, size_t)
{

}


ssize_t writev(int, const struct iovec*, int)
{

}


ssize_t send(int, const void*, size_t, int)
{

}


ssize_t sendto(int, const void*, size_t, int, const struct sockaddr*, socklen_t)
{

}


ssize_t sendmsg(int, const struct msghdr*, int)
{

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