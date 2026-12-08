// What the library tells AddressSanitizer about the memory of a locator.
//
// A locator takes the memory of its components from large blocks. The sanitizer sees each block
// as one allocation: left alone it would notice neither a component that is used after its
// destruction nor a write past the end of one. So the library marks the bytes of a block that
// hold no live component. In a build without the sanitizer nothing here does anything.
//
// All translation units of a program must agree on whether the sanitizer is on, as they must for
// the annotated containers of the standard library.
#pragma once

#include <cstddef>

#if defined(__SANITIZE_ADDRESS__)
#if __has_include(<sanitizer/asan_interface.h>)
#include <sanitizer/asan_interface.h>
#else
// The header comes with the runtime of the sanitizer, and an installation may have the runtime
// without it: the Clang 23 of nixpkgs links a program with AddressSanitizer and does not find the
// header. The two functions that the library calls are declared here as the header declares them.
extern "C" {
void __asan_poison_memory_region(void const volatile* addr, std::size_t size);
void __asan_unpoison_memory_region(void const volatile* addr, std::size_t size);
}
#endif
#endif

namespace dicxx::detail {

#if defined(__SANITIZE_ADDRESS__)

// sanitizer_gap is the number of marked bytes that separate two components of a block.
inline constexpr std::size_t sanitizer_gap = 16;
// sanitizer_alignment is the least alignment of a component: the sanitizer tracks memory in units
// of eight bytes, and two components that shared a unit could not be marked apart.
inline constexpr std::size_t sanitizer_alignment = 8;

inline void mark_unusable(const void* memory, std::size_t size) noexcept { __asan_poison_memory_region(memory, size); }
inline void mark_usable(const void* memory, std::size_t size) noexcept { __asan_unpoison_memory_region(memory, size); }

#else

inline constexpr std::size_t sanitizer_gap = 0;
inline constexpr std::size_t sanitizer_alignment = 1;

inline void mark_unusable(const void*, std::size_t) noexcept {}
inline void mark_usable(const void*, std::size_t) noexcept {}

#endif

}  // namespace dicxx::detail
