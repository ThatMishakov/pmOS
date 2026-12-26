return Source {
    name = "mlibc",
    Local("mlibc"),
    dependencies = { "meson", "git", "ca-certificates" },
    prepare = [[
meson subprojects download freestanding-c-hdrs freestanding-cxx-hdrs freestanding-lgrt
    ]],
}
