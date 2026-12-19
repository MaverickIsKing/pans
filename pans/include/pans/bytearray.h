#ifndef PANS_INCLUDE_PANS_BYTEARRAY_H
#define PANS_INCLUDE_PANS_BYTEARRAY_H

#include <bit>
#include <cstring>
#include <filesystem>
#include <span>
#include <vector>

#include <pans/endian_swap.h>
#include <pans/types.h>

namespace pans {

class ByteArray
{
public:
    static constexpr size_t DEFAULT_SIZE = 4 * 1024;
    using ptr = std::shared_ptr<ByteArray>;

    explicit ByteArray(size_t initial_capacity = DEFAULT_SIZE, std::endian order = std::endian::big);

    ByteArray(const ByteArray&) = delete;
    ByteArray& operator=(const ByteArray&) = delete;

    ByteArray(ByteArray&& other) noexcept;
    ByteArray& operator=(ByteArray&& other) noexcept;

    [[nodiscard]] std::span<const char> readable() const noexcept
    {
        return std::span<const char>(m_data).subspan(m_readPos, m_writePos - m_readPos);
    }

    [[nodiscard]] size_t size() const noexcept { return m_writePos - m_readPos; }
    [[nodiscard]] std::endian byteOrder() const noexcept { return m_byteOrder; }
    [[nodiscard]] bool empty() const noexcept { return size() == 0; }
    [[nodiscard]] bool hasReservation() const noexcept { return m_hasReservation; }
    [[nodiscard]] bool acceptable(size_t count) const noexcept
    {
        return !m_hasReservation && count <= m_data.capacity() - m_writePos;
    }
    [[nodiscard]] std::span<char> prepare(size_t count);
    [[nodiscard]] std::span<const char> view(size_t offset, size_t count) const;
    [[nodiscard]] size_t maxSize() const noexcept { return m_data.max_size(); }

    void commit(size_t count);
    void append(std::span<const char> data);
    void consume(size_t count);
    void clear();

private:
    friend class BinaryReader;
    void requireIdle() const;
    [[nodiscard]] std::span<const char> snapshotSource(std::span<const char> source, size_t write_count, std::vector<char>& snapshot) const;
    void swap(ByteArray& other) noexcept;
private:
    std::endian m_byteOrder = std::endian::big;
    std::vector<char> m_data;
    size_t m_readPos = 0;
    size_t m_writePos = 0;
    bool m_hasReservation = false;
};

template<typename T>
concept BinaryInteger = std::integral<T> && !std::same_as<T, bool>;

template<typename T>
concept BinaryUnsignedInteger = std::unsigned_integral<T> && !std::same_as<T, bool>;

class BinaryWriter
{
public:
    explicit BinaryWriter(ByteArray& buffer) noexcept : m_buffer(buffer)
    {}

    void writeBytes(std::span<const char> data);
    template<BinaryInteger T>
    void writeFixedInt(T value)
    {
        auto target = m_buffer.prepare(sizeof(T));
        if constexpr(sizeof(T) > 1)
        {
            if(m_buffer.byteOrder() != std::endian::native)
            {
                value = pans::byteswap(value);
            }
        }
        std::memcpy(target.data(), &alue, sizeof(T));
        m_buffer.commit(sizeof(T));
    }

    void writeVarUInt(u64 value);
    void writeVarInt(s64 value);

    template<BinaryUnsignedInteger T>
    requires (sizeof(T) <= sizeof(u64))
    void writeVarUInt(T value)
    {
        writeVarUInt(static_cast<u64>(value));
    }

    template<BinaryInteger T>
    requires (sizeof(T) <= sizeof(s64))
    void writeVarInt(T value)
    {
        writeVarInt(static_cast<s64>(value));
    }

    template<BinaryUnsignedInteger T>
    requires (sizeof(T) > sizeof(u64))
    void writeVarUInt(T value) = delete;

    template<BinaryInteger T>
    requires (sizeof(T) > sizeof(s64))
    void writeVarInt(T value) = delete;

    void writeString(std::string_view text);

    template<std::floating_point T>
    requires (sizeof(T) == 4 || sizeof(T) == 8)
    void writeFloat(T value)
    {
        using U = std::conditional_t<sizeof(T) == 4, u32, u64>;
        writeFixedInt(std::bit_cast<U>(value));
    }

private:
    ByteArray& m_buffer;
};

class BinaryReader
{

};

}// namespace pans

#endif