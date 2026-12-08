// Probe: what std::osyncstream (P0053) does with a request to flush that comes before its text
// is handed over, as in the statement
//
//     std::osyncstream(stream) << text << std::flush;
//
// The standard says that the request is recorded, and that the buffer of the stream is flushed
// when it has been given the text, which is at the end of the statement ([syncstream.syncbuf]).
// The standard library of GCC does that: a reader at the other end of a pipe sees the text at
// once. That of LLVM 23, which has std::osyncstream with -fexperimental-library only, hands the
// text over and does not flush. The library therefore writes with its own replacement with the
// standard library of LLVM, whatever that announces (dicxx/detail/config.hpp, DICXX_STD_SYNCBUF).
//
// The program prints what the buffer of a stream is asked to do, and the build checks it against
// the standard library.
#include <cstdio>
#include <ostream>
#include <streambuf>
#include <string>
#include <syncstream>

namespace {

// Noting is a stream buffer that notes what it is asked to do.
class Noting : public std::streambuf {
  public:
    std::string taken;
    int pieces = 0;
    int asked_to_flush = 0;

  protected:
    std::streamsize xsputn(const char* text, std::streamsize count) override {
        taken.append(text, static_cast<std::size_t>(count));
        ++pieces;
        return count;
    }
    int_type overflow(int_type character) override {
        if (!traits_type::eq_int_type(character, traits_type::eof())) {
            taken += traits_type::to_char_type(character);
            ++pieces;
        }
        return traits_type::not_eof(character);
    }
    int sync() override {
        ++asked_to_flush;
        return 0;
    }
};

}  // namespace

int main() {
    Noting buffer;
    std::ostream stream(&buffer);
    std::osyncstream(stream) << "a line of the log\n" << std::flush;
    const bool whole = buffer.taken == "a line of the log\n" && buffer.pieces == 1;
    std::printf("the text reaches the buffer in one piece: %s\n", whole ? "yes" : "no");
    std::printf("the buffer is flushed when it has the text: %s\n", buffer.asked_to_flush == 1 ? "yes" : "no");
    return whole ? 0 : 1;
}
