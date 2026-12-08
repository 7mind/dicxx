// What writes a text to a stream as a whole where the standard library has no std::osyncstream:
// dicxx/detail/whole_write.hpp.
//
// The replacement is compiled and run here with every standard library, also where the library
// itself writes through std::osyncstream. A case that WRITER_TEST declares runs with the
// replacement and, where the standard library has std::osyncstream, once more with the statement
// that the replacement stands in for: the two do the same to a stream. What the replacement
// promises beyond that has cases of its own at the end.
#define DICXX_TEST_MAIN
#include "support/testing.hpp"

#include <array>
#include <cstddef>
#include <ios>
#include <latch>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <streambuf>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "dicxx/detail/whole_write.hpp"
#include "dicxx/roles/info.hpp"
#include "dicxx/roles/logger.hpp"

namespace {

namespace replacement = dicxx::detail::replacement;

using Writer = void (*)(std::ostream&, std::string_view);

void with_the_replacement(std::ostream& stream, std::string_view text) { replacement::write_whole(stream, text); }

#if DICXX_STD_SYNCBUF
void with_the_standard_library(std::ostream& stream, std::string_view text) {
    std::osyncstream(stream) << text << std::flush;
}
#define STANDARD_WRITER_TEST(name) \
    TEST(name##_as_the_standard_one_does) { name##_by(&with_the_standard_library); }
#else
#define STANDARD_WRITER_TEST(name)
#endif

#define WRITER_TEST(name)                            \
    void name##_by(Writer write);                    \
    TEST(name) { name##_by(&with_the_replacement); } \
    STANDARD_WRITER_TEST(name)                       \
    void name##_by(Writer write)

// Noting is a stream buffer that notes what it is asked to do: every piece of text that it is
// given, and every request to hand on what it holds.
class Noting : public std::streambuf {
  public:
    std::vector<std::string> asked;

  protected:
    std::streamsize xsputn(const char* text, std::streamsize count) override {
        asked.push_back("take [" + std::string(text, static_cast<std::size_t>(count)) + "]");
        return count;
    }
    int_type overflow(int_type character) override {
        if (!traits_type::eq_int_type(character, traits_type::eof())) {
            asked.push_back("take [" + std::string(1, traits_type::to_char_type(character)) + "]");
        }
        return traits_type::not_eof(character);
    }
    int sync() override {
        asked.push_back("hand on");
        return 0;
    }
};

// Failing is a stream buffer that fails in one of the ways a buffer can.
class Failing : public std::streambuf {
  public:
    enum class How { takes_a_part, throws, cannot_hand_on };

    explicit Failing(How how) : how_(how) {}

    std::string taken;
    int asked_to_hand_on = 0;

  protected:
    std::streamsize xsputn(const char* text, std::streamsize count) override {
        if (how_ == How::throws) {
            throw std::runtime_error("the buffer takes nothing");
        }
        const std::streamsize part = how_ == How::takes_a_part ? count / 2 : count;
        taken.append(text, static_cast<std::size_t>(part));
        return part;
    }
    int_type overflow(int_type) override { return traits_type::eof(); }
    int sync() override {
        ++asked_to_hand_on;
        return how_ == How::cannot_hand_on ? -1 : 0;
    }

  private:
    How how_;
};

WRITER_TEST(a_text_reaches_the_stream_as_it_is) {
    std::ostringstream out;
    write(out, "one line\n");
    write(out, "");
    write(out, std::string_view("a text with a null\0 in it\n", 26));
    write(out, "and one without an end of line");
    CHECK_EQ(out.str(), std::string("one line\na text with a null\0 in it\nand one without an end of line", 65));
    CHECK(out.good());
}

WRITER_TEST(a_text_is_given_to_the_buffer_in_one_piece_and_handed_on_at_once) {
    Noting buffer;
    std::ostream stream(&buffer);
    write(stream, "a line of the log\n");
    CHECK_EQ(buffer.asked.size(), 2u);
    REQUIRE(buffer.asked.size() == 2);
    CHECK_EQ(buffer.asked[0], "take [a line of the log\n]");
    CHECK_EQ(buffer.asked[1], "hand on");

    // nothing is given for an empty text, and what the buffer holds is handed on all the same
    buffer.asked.clear();
    write(stream, "");
    REQUIRE(buffer.asked.size() == 1);
    CHECK_EQ(buffer.asked[0], "hand on");
}

WRITER_TEST(the_stream_itself_is_not_asked) {
    // a stream that has failed is written to, and stays failed
    std::ostringstream failed;
    failed.setstate(std::ios_base::failbit);
    write(failed, "written all the same\n");
    CHECK_EQ(failed.str(), "written all the same\n");
    CHECK(failed.fail());

    // what the stream would do to its next output is neither done nor used up
    std::ostringstream padded;
    padded.width(12);
    padded.fill('.');
    write(padded, "short\n");
    CHECK_EQ(padded.str(), "short\n");
    CHECK_EQ(padded.width(), 12);

    // a stream that is tied to another one does not flush that one
    Noting other;
    std::ostream tied_to(&other);
    std::ostringstream tied;
    tied.tie(&tied_to);
    write(tied, "text\n");
    CHECK(other.asked.empty());

    // a stream without a buffer takes nothing
    std::ostream none(nullptr);
    write(none, "lost\n");
    CHECK(none.rdbuf() == nullptr);
}

WRITER_TEST(a_write_that_fails_leaves_no_mark_on_the_stream_and_throws_nothing) {
    Failing partial(Failing::How::takes_a_part);
    std::ostream to_partial(&partial);
    write(to_partial, "12345678");
    CHECK_EQ(partial.taken, "1234");
    // what was not taken as a whole is not handed on
    CHECK_EQ(partial.asked_to_hand_on, 0);
    CHECK(to_partial.good());

    Failing throwing(Failing::How::throws);
    std::ostream to_throwing(&throwing);
    write(to_throwing, "12345678");
    CHECK_EQ(throwing.asked_to_hand_on, 0);
    CHECK(to_throwing.good());

    Failing stuck(Failing::How::cannot_hand_on);
    std::ostream to_stuck(&stuck);
    write(to_stuck, "12345678");
    CHECK_EQ(stuck.taken, "12345678");
    CHECK_EQ(stuck.asked_to_hand_on, 1);
    CHECK(to_stuck.good());
}

// Slow is a stream buffer that takes a text one character at a time and lets other threads run in
// between. It has no lock of its own: writers that did not take turns would mix their texts in it,
// and a sanitizer for threads would see them touch it at the same time.
class Slow : public std::streambuf {
  public:
    std::string text;
    int handed_on = 0;

  protected:
    std::streamsize xsputn(const char* from, std::streamsize count) override {
        for (std::streamsize at = 0; at < count; ++at) {
            text += from[at];
            if (at % yield_every == 0) {
                std::this_thread::yield();
            }
        }
        return count;
    }
    int_type overflow(int_type character) override {
        if (!traits_type::eq_int_type(character, traits_type::eof())) {
            text += traits_type::to_char_type(character);
        }
        return traits_type::not_eof(character);
    }
    int sync() override {
        ++handed_on;
        return 0;
    }

  private:
    static constexpr std::streamsize yield_every = 8;
};

WRITER_TEST(what_several_threads_write_to_one_stream_does_not_mix) {
    constexpr std::size_t writers = 8;
    constexpr std::size_t lines_of_a_writer = 200;
    constexpr std::size_t length_of_a_line = 64;

    Slow buffer;
    std::ostream stream(&buffer);
    std::latch start(1);
    std::vector<std::thread> threads;
    for (std::size_t writer = 0; writer < writers; ++writer) {
        threads.emplace_back([&stream, &start, writer, write] {
            const std::string line = std::string(length_of_a_line, static_cast<char>('a' + writer)) + "\n";
            start.wait();
            for (std::size_t written = 0; written < lines_of_a_writer; ++written) {
                write(stream, line);
            }
        });
    }
    start.count_down();
    for (std::thread& thread : threads) {
        thread.join();
    }

    std::array<std::size_t, writers> lines_of{};
    std::size_t mixed = 0;
    std::size_t begin = 0;
    while (begin < buffer.text.size()) {
        const std::size_t end = buffer.text.find('\n', begin);
        REQUIRE(end != std::string::npos);
        const std::string_view line = std::string_view(buffer.text).substr(begin, end - begin);
        // a line of the right length, of one letter, which is the letter of a writer
        const bool whole = line.size() == length_of_a_line &&
                           line.find_first_not_of(line.front()) == std::string_view::npos && line.front() >= 'a' &&
                           static_cast<std::size_t>(line.front() - 'a') < writers;
        if (whole) {
            ++lines_of[static_cast<std::size_t>(line.front() - 'a')];
        } else {
            ++mixed;
        }
        begin = end + 1;
    }
    CHECK_EQ(mixed, 0u);
    for (std::size_t writer = 0; writer < writers; ++writer) {
        CHECK_EQ(lines_of[writer], lines_of_a_writer);
    }
    CHECK_EQ(buffer.handed_on, static_cast<int>(writers * lines_of_a_writer));
}

// ---- what the replacement promises and the standard leaves open ----

// Forwarding is a stream buffer that writes every text that it is given to another stream, whole.
class Forwarding : public std::streambuf {
  public:
    Forwarding() = default;
    void to(std::ostream& target) { target_ = &target; }

  protected:
    std::streamsize xsputn(const char* text, std::streamsize count) override {
        replacement::write_whole(*target_, std::string_view(text, static_cast<std::size_t>(count)));
        return count;
    }
    int_type overflow(int_type) override { return traits_type::eof(); }

  private:
    std::ostream* target_ = nullptr;
};

TEST(a_buffer_that_writes_to_another_stream_does_not_wait_for_itself) {
    // one buffer more than there are locks: two of them share a lock
    std::array<Forwarding, replacement::whole_write_locks + 1> buffers;
    std::size_t first = buffers.size();
    std::size_t second = buffers.size();
    for (std::size_t i = 0; i < buffers.size() && first == buffers.size(); ++i) {
        for (std::size_t j = i + 1; j < buffers.size(); ++j) {
            if (&replacement::lock_of(&buffers[i]) == &replacement::lock_of(&buffers[j])) {
                first = i;
                second = j;
                break;
            }
        }
    }
    REQUIRE(first != buffers.size());

    std::ostringstream last;
    std::ostream outer(&buffers[first]);
    std::ostream inner(&buffers[second]);
    buffers[first].to(inner);
    buffers[second].to(last);
    replacement::write_whole(outer, "through two buffers with one lock\n");
    CHECK_EQ(last.str(), "through two buffers with one lock\n");
}

TEST(a_buffer_has_one_lock) {
    std::stringbuf one;
    std::stringbuf other;
    CHECK(&replacement::lock_of(&one) == &replacement::lock_of(&one));
    CHECK(&replacement::lock_of(&other) == &replacement::lock_of(&other));
}

// ---- what the library writes with, whichever of the two it is ----

TEST(the_log_and_the_output_of_the_roles_are_written_whole) {
    Noting buffer;
    std::ostream stream(&buffer);
    dicxx::roles::write_whole(stream, "a line\n");
    dicxx::roles::Output{stream}.print("printed by a role\n");
    REQUIRE(buffer.asked.size() == 4);
    CHECK_EQ(buffer.asked[0], "take [a line\n]");
    CHECK_EQ(buffer.asked[1], "hand on");
    CHECK_EQ(buffer.asked[2], "take [printed by a role\n]");
    CHECK_EQ(buffer.asked[3], "hand on");

    buffer.asked.clear();
    const dicxx::roles::Logger logger(stream, dicxx::roles::Level::info, dicxx::roles::Format::text);
    logger.info("Task finished", {{"task", "seed"}});
    logger.debug("not written at this level");
    REQUIRE(buffer.asked.size() == 2);
    CHECK(buffer.asked[0].starts_with("take [time="));
    CHECK(buffer.asked[0].ends_with(" level=INFO msg=\"Task finished\" task=seed\n]"));
    CHECK_EQ(buffer.asked[1], "hand on");
}

}  // namespace
