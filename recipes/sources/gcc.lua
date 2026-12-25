return Source {
    name = "gcc",
    Git("https://gitlab.com/mishakov/gcc-pmos.git", "7a60a6559c2f5f51030664c66731f258b411cf73"),
    patches = {
        "recipes/patches/gcc/0002-libstdc++-v3-pmos-shared.patch",
        "recipes/patches/gcc/0003-loongarch-pmos-bootstrap-crt.patch",
        "recipes/patches/gcc/0004-loongarch-pmos-driver-options.patch"
    },
}
