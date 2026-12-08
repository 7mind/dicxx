// write_whole(stream, text): a text reaches a stream as a whole and is handed on at once, also
// when several threads write to the stream at the same time.
//
// It is the statement "std::osyncstream(stream) << text << std::flush;" (P0053) where the
// standard library has a std::osyncstream that the library uses (DICXX_STD_SYNCBUF): not with the
// standard library of LLVM 23, which has none unless it is asked for, and whose own does not
// flush. There the text is written by replacement::write_whole, which does to the stream what
// the statement does with the standard library of GCC. The replacement is declared with every
// standard library, so that its tests run with each of them.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <ostream>
#include <streambuf>
#include <string_view>

#include "dicxx/detail/config.hpp"

#if DICXX_STD_SYNCBUF
#include <syncstream>
#endif

namespace dicxx::detail {

namespace replacement {

// whole_write_locks is the number of locks that the writers of all stream buffers share.
inline constexpr std::size_t whole_write_locks = 16;

// lock_of gives the lock of a stream buffer, by which the writers of one buffer take turns. It is
// one of a fixed number, chosen by the address of the buffer, so two buffers may have the same
// one; the std::osyncstream of GCC 13 to 15 has its locks in that way too. A thread may take a
// lock again that it holds: a buffer that writes what it is given to another stream with
// write_whole does not wait for itself when the two buffers share a lock.
inline std::recursive_mutex& lock_of(const std::streambuf* buffer) {
    // never destroyed: a thread may still write while the program ends
    static const auto locks = new std::array<std::recursive_mutex, whole_write_locks>;
    // objects are aligned, so the lowest bits of an address tell no two of them apart
    const std::uintptr_t place = reinterpret_cast<std::uintptr_t>(buffer) / alignof(std::max_align_t);
    return (*locks)[place % whole_write_locks];
}

// write_whole gives the text to the buffer of the stream in one piece and then has the buffer
// hand on what it holds, while no other call does so for the same buffer. As std::osyncstream, it
// does not go through the stream itself: a stream that has failed is written to all the same,
// and a write that fails leaves no mark on the stream and throws nothing.
inline void write_whole(std::ostream& stream, std::string_view text) noexcept {
    std::streambuf* buffer = stream.rdbuf();
    if (buffer == nullptr) {
        return;
    }
    try {
        const std::lock_guard<std::recursive_mutex> turn(lock_of(buffer));
        const auto size = static_cast<std::streamsize>(text.size());
        if (size != 0 && buffer->sputn(text.data(), size) != size) {
            return;
        }
        buffer->pubsync();
    } catch (...) {
        // not passed on: std::osyncstream writes in its destructor, which lets nothing out
    }
}

}  // namespace replacement

inline void write_whole(std::ostream& stream, std::string_view text) {
#if DICXX_STD_SYNCBUF
    std::osyncstream(stream) << text << std::flush;
#else
    replacement::write_whole(stream, text);
#endif
}

}  // namespace dicxx::detail
