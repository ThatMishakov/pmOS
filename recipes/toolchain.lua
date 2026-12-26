function Toolchain()
    if toolchain == "clang" then
        return {RequireTool("clang"), RequireTool("compiler-rt")}
elseif toolchain == "gcc" then
        return {RequireTool("binutils"), RequireTool("gcc")}
    else
        error("unsupported toolchain: " .. toolchain)
    end
end

function RustEnv()
    local env = Env()
    env.RUST_TARGET = (arch == "riscv64" and "riscv64gc" or arch) .. "-unknown-pmos"
    return env
end

function BootEnv()
    local env = Env()
    env.BOOT_SERVICES = table.concat(services, ' ')
    env.PATH = "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin"

    -- TODO
    local libs = "/usr/lib/ld.so /usr/lib/libc.so /usr/lib/libdl.so /usr/lib/libpthread.so /usr/lib/libpmoscxx.so /usr/lib/libm.so /usr/lib/librt.so /usr/lib/libpmos-helpers.so"
    if toolchain == "gcc" then
        libs = libs .. " /usr/lib/libstdc++.so.6 /usr/lib/libgcc_s.so.1"
    else
        libs = libs .. " /usr/lib/libc++.so.1 /usr/lib/libc++abi.so.1 /usr/lib/libunwind.so.1"
    end
    env.LIBRARIES = libs

    return env
end

function Env()
    local env = {}

    if toolchain == "clang" then
        env.C_COMPILER = "clang"
        env.CXX_COMPILER = "clang++"
        env.TOOLS_PREFIX = "llvm"
        env.COMPILER_TARGET_FLAGS = "--target=" .. arch .. "-unknown-pmos"
        env.MESON_TARGET_ARGS = "'" .. env.COMPILER_TARGET_FLAGS .. "', "
        env.UNWIND_LIB = "unwind"
    elseif toolchain == "gcc" then
        env.TOOLS_PREFIX = arch .. "-pmos"
        env.C_COMPILER = env.TOOLS_PREFIX .. "-gcc"
        env.CXX_COMPILER = env.TOOLS_PREFIX .. "-g++"
        env.COMPILER_TARGET_FLAGS = ""
        env.MESON_TARGET_ARGS = ""
        env.UNWIND_LIB = "gcc_s"
    else
        error("unsupported toolchain: " .. toolchain)
    end

    env.CPU_FAMILY = arch
    if arch:match("^i.86$") then
        env.CPU_FAMILY = "x86"
    end

    if arch == "m68k" then
        env.ENDIAN = "big"
    else
        env.ENDIAN = "little"
    end

    env.PMOS_ARCH = arch
    env.TARGET_ARCH = arch
    env.PMOS_TOOLCHAIN = toolchain
    env.PMOS_KERNEL_ARCH = kernel_arch
    return env
end

function Cxx()
    if toolchain == "gcc" then
        return RequirePackage("libstdc++")
    elseif toolchain == "clang" then
        return RequirePackage("libcxx")
    else
        error("unsupported toolchain: " .. toolchain)
    end
end

function Services()
    local deps = {}
    for _, service in ipairs(services) do
        table.insert(deps, RequirePackage(service))
    end
    return deps
end
