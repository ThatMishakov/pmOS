#pragma once

#include <bit>
#include <concepts>
#include <cstdint>
#include <type_traits>

namespace pmos
{

template<std::unsigned_integral T>
constexpr T byte_swap(T value)
{
    return std::byteswap(value);
}

template<std::unsigned_integral T>
constexpr T convert_le(T value)
{
    if constexpr (std::endian::native == std::endian::little)
        return value;
    else
        return std::byteswap(value);
}

template<std::unsigned_integral T>
constexpr T convert_be(T value)
{
    if constexpr (std::endian::native == std::endian::big)
        return value;
    else
        return std::byteswap(value);
}

template<std::unsigned_integral T, std::endian Order>
    requires (!std::same_as<T, bool>)
class Endian {
    static_assert(
        std::endian::native == std::endian::little ||
        std::endian::native == std::endian::big
    );

    static constexpr T convert(T value)
    {
        if constexpr (Order == std::endian::native)
            return value;
        else
            return std::byteswap(value);
    }

public:
    constexpr Endian() = default;

    constexpr Endian(T value)
        : value_(convert(value))
    {}

    constexpr T load() const noexcept
    {
        return convert(value_);
    }

    constexpr void store(T value) noexcept
    {
        value_ = convert(value);
    }

    constexpr operator T() const noexcept
    {
        return load();
    }

    constexpr Endian &operator=(T value) noexcept
    {
        store(value);
        return *this;
    }

private:
    T value_ {};
};

using le16 = Endian<uint16_t, std::endian::little>;
using le32 = Endian<uint32_t, std::endian::little>;
using le64 = Endian<uint64_t, std::endian::little>;

using be16 = Endian<uint16_t, std::endian::big>;
using be32 = Endian<uint32_t, std::endian::big>;
using be64 = Endian<uint64_t, std::endian::big>;

static_assert(sizeof(le16) == 2);
static_assert(sizeof(le32) == 4);
static_assert(sizeof(le64) == 8);

static_assert(std::is_trivially_copyable_v<le32>);
static_assert(std::is_standard_layout_v<le32>);

} // namespace pmos
