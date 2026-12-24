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
    }
end
