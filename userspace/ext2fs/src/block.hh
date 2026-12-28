#pragma once
#include <pmos/async/coroutines.hh>
#include <pmos/helpers.hh>
#include <vector>
#include <span>

pmos::async::task<std::expected<void, int>> read_data(uint64_t offset, std::span<std::byte> output);
