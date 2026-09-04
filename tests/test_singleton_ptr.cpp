#include <iostream>
#include <mutex>
#include <atomic>
#include <thread>
#include <vector>
#include <cstdio>

#define SINGLETON_VERSION_1 1
#define SINGLETON_VERSION_2 2
#define SINGLETON_VERSION_3 3
#define SINGLETON_VERSION_4 4
#define SINGLETON_VERSION_5 5

#ifndef SINGLETON_VERSION
#define SINGLETON_VERSION SINGLETON_VERSION_5
#endif

#if SINGLETON_VERSION == SINGLETON_VERSION_1
// not thread safe
class Singleton
{
public:
    static Singleton* Instance()
    {
        if (m_instance == nullptr)
        {
            m_instance = new Singleton();
        }
        return m_instance;
    }

    void log(const std::string& msg)
    {
        std::cout << "[LOG]: " << msg << std::endl;
    }
    
    Singleton(const Singleton&) = delete;
    Singleton(Singleton&&) = delete;
    Singleton& operator=(const Singleton&) = delete;
    Singleton& operator=(Singleton&&) = delete;

private:
    Singleton() = default;
    ~Singleton() = default;
private:
    inline static Singleton* m_instance = nullptr;
};

int main()
{
    Singleton::Instance()->log("Hello Singleton.1");
    return 0;
}

#elif SINGLETON_VERSION == SINGLETON_VERSION_2
// can guarantee singleton and thread safe, but not efficient because requires lock everytime
class Singleton
{
public:
    static Singleton* Instance()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_instance == nullptr)
        {
            m_instance = new Singleton();
        }
        return m_instance;
    }

    void log(const std::string& msg)
    {
        std::cout << "[LOG]: " << msg << std::endl;
    }

    Singleton(const Singleton&) = delete;
    Singleton(Singleton&&) = delete;
    Singleton& operator=(const Singleton&) = delete;
    Singleton& operator=(Singleton&&) = delete;
private:
    Singleton() = default;
    ~Singleton() = default;
private:
    inline static Singleton* m_instance = nullptr;
    inline static std::mutex m_mutex;
};

int main()
{
    Singleton::Instance()->log("Hello Singleton.2");
    return 0;
}

#elif SINGLETON_VERSION == SINGLETON_VERSION_3
// double check lock incerease efficiency, but can not handle muti-threads reordering
// thread can acquire an uninstantiated object, not safe
class Singleton
{
public:
    static Singleton* Instance()
    {
        if(m_instance == nullptr)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_instance == nullptr)
            {
                m_instance = new Singleton();
            }
        }
        return m_instance;
    }

    void log(const std::string& msg)
    {
        std::cout << "[LOG]: " << msg << std::endl;
    }

    Singleton(const Singleton&) = delete;
    Singleton(Singleton&&) = delete;
    Singleton& operator=(const Singleton&) = delete;
    Singleton& operator=(Singleton&&) = delete;
private:
    Singleton() = default;
    ~Singleton() = default;
private:
    inline static Singleton* m_instance = nullptr;
    inline static std::mutex m_mutex;
};

int main()
{
    Singleton::Instance()->log("Hello Singleton.3");
    return 0;
}

#elif SINGLETON_VERSION == SINGLETON_VERSION_4
// now handles reordering safty
// but lack destruction (release memory) of the singleton when finished
class Singleton
{
public:
    static Singleton* Instance()
    {
        Singleton* temp = m_instance.load(std::memory_order_acquire);
        if (temp == nullptr)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            temp = m_instance.load(std::memory_order_relaxed);
            if (temp == nullptr)
            {
                temp = new Singleton();
                m_instance.store(temp, std::memory_order_release);
            }
        }
        return temp;
    }

    void log(const std::string& msg)
    {
        std::cout << "[LOG]: " << msg << std::endl;
    }
    
    Singleton(const Singleton&) = delete;
    Singleton(Singleton&&) = delete;
    Singleton& operator=(const Singleton&) = delete;
    Singleton& operator=(Singleton&&) = delete;

private:
    Singleton() = default;
    ~Singleton() = default;
    
private:
    inline static std::atomic<Singleton*> m_instance{};
    inline static std::mutex m_mutex;
};

int main()
{
    Singleton::Instance()->log("Hello Singleton.4");
    return 0;
}

#else
// ideal version
template<typename T>
class Singleton
{
public:
    static T* Instance()
    {
        T* temp = m_instance.load(std::memory_order_acquire);
        if (temp == nullptr)
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            temp = m_instance.load(std::memory_order_relaxed);
            if (temp == nullptr)
            {
                temp = new T();
                // register (schedule) clean-up only after the object is instantiated
                RegisterCleanup();
                m_instance.store(temp, std::memory_order_release);
            }
        }
        return temp;
    }

    Singleton(const Singleton&) = delete;
    Singleton(Singleton&&) = delete;
    Singleton& operator=(const Singleton&) = delete;
    Singleton& operator=(Singleton&&) = delete;

protected:
    Singleton() = default;
    ~Singleton() = default;

private:
    static void Destroy() noexcept
    {
        // withdraw the pointer before free its memory to avoid hanging pointer
        T* instance = m_instance.exchange(nullptr, std::memory_order_acq_rel);
        delete instance;
    }

    class Cleanup
    {
    public:
        Cleanup() = default;
        Cleanup(const Cleanup&) = delete;
        Cleanup& operator=(const Cleanup&) = delete;

        ~Cleanup()
        {
            Singleton<T>::Destroy();
        }
    };

    static void RegisterCleanup()
    {
        // local static object will only instantiate once and destruct when the program ends
        static Cleanup cleanup;
        (void)cleanup;
    }

    inline static std::atomic<T*> m_instance{};
    inline static std::mutex m_mutex;
};

class A : public Singleton<A>
{
    friend class Singleton<A>;
public:
    void log(const std::string& msg)
    {
        std::cout << "[LOG]: " << msg << " data=" << m_data << std::endl;
    }
private:
    // to observe instantiation and destruction
    A()
    {
        std::puts("A::A() -- only once");
        m_data++;
    }
    ~A()
    {
        std::puts("A::~A() -- only once");
    }
private:
    int m_data{0};
};

int main()
{
    std::vector<std::thread> threads;
    threads.reserve(8);

    for (int i = 0; i < 8; ++i)
    {
        threads.emplace_back([] {
            A::Instance()->log("Hello Meyers Singleton.5");
        });
    }

    for (auto& thread : threads)
    {
        thread.join();
    }
}

#endif