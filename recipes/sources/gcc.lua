return Source {
    name = "gcc",
    Git("https://gitlab.com/mishakov/gcc-pmos.git", "6fb46b4e02454a805ed88a411e16254a99ff505d"),
    patches = {
        "recipes/patches/gcc/0002-libstdc++-v3-pmos-shared.patch",
        "recipes/patches/gcc/0003-loongarch-pmos-bootstrap-crt.patch",
        "recipes/patches/gcc/0004-loongarch-pmos-driver-options.patch"
    },
}
