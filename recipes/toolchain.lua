function Toolchain()
    if toolchain == "clang" then
        return {RequireTool("clang"), RequireTool("compiler-rt")}
    elseif toolchain == "gcc" then
        return RequireTool("gcc")
    else
        error("unsupported toolchain: " .. toolchain)
    end
end

function Env()
    return {
        PMOS_ARCH = arch,
        PMOS_TOOLCHAIN = toolchain,
        BOOT_SERVICES = table.concat(services, ' '),
        PMOS_KERNEL_ARCH = kernel_arch,
    }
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
