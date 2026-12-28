arch = chariot.target_arch
assert(({
    x86_64=true,
    i686=true,
    riscv64=true,
    loongarch64=true,
    m68k=true,
    aarch64=true
})[arch], "unsupported architecture: " .. arch)

for key in pairs(chariot.options) do
    assert(key == "toolchain" or key == "kernel-arch", "unknown option: " .. key)
end
toolchain = chariot.options.toolchain or "clang"
assert(toolchain == "clang" or toolchain == "gcc", "unsupported toolchain: " .. toolchain)

kernel_arch = chariot.options["kernel-arch"] or arch
assert(kernel_arch == arch or (arch == "i686" and kernel_arch == "x86_64"),
    "unsupported kernel/userspace combination: " .. kernel_arch .. "/" .. arch)

services = {"ahcid", "devicesd", "logd", "processd", "terminald", "blockd",
                  "ps2d", "tests", "ns16550", "pmbus", "nvmed", "virtio-blk", "ext2fs"}
if arch == "x86_64" or arch == "i686" then table.insert(services, "i8042") end
-- if arch ~= "m68k" then table.insert(services, "ext4") end

require("recipes.common")
require("recipes.cmake")
require("recipes.meson")
require("recipes.toolchain")
require("recipes.init")
