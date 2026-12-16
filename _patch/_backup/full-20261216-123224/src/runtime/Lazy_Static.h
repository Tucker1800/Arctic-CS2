#pragma once

// Function-local statics whose initialiser is a constructor are left
// zero-filled under a manual map: the MSVC init guard reads as
// already-initialised, so a std::string ends up with a null data pointer and
// a std::vector with a null begin. These helpers keep only a pointer in
// zero-filled .bss and construct on first use.
namespace arctic {
template <class T>
T& lazyStatic() {
    static T* p;
    if (!p)
        p = new T();
    return *p;
}

template <class T, class F>
T& lazyStaticInit(F&& f) {
    static T* p;
    if (!p)
        p = new T(f());
    return *p;
}
}  // namespace arctic
