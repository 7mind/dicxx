// FixedText: a text that is put together during constant evaluation and leaves it as a value,
// where there is no std::define_static_string (P3491) to give it static storage.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

#include "dicxx/detail/text.hpp"

// DICXX_STATIC_REPORT_CAPACITY is the number of characters of a rendered report that the outcome
// of verify_static, of roles::check_static or of a plan_static that failed keeps without
// std::define_static_string. The report of a verification that passed is one line; a failure takes
// about 500 characters, more when the path to it is long. A report that is longer is cut, and its
// last line says so.
#if !defined(DICXX_STATIC_REPORT_CAPACITY)
#define DICXX_STATIC_REPORT_CAPACITY 4096
#endif

namespace dicxx::detail {

// cut_mark is what a text ends with when it did not fit: the reader must see that something is
// missing.
inline constexpr std::string_view cut_mark = " [...]";

// FixedText<Capacity> holds at most Capacity characters. What is appended beyond that is dropped,
// and the text then ends with cut_mark.
//
// It has data() and size(), which is what the message of a static_assert needs (P2741), converts
// to a std::string_view, and compares with one.
template <std::size_t Capacity> class FixedText {
    static_assert(Capacity >= cut_mark.size(), "dicxx: a FixedText must have room for the mark of a text that was cut");

  public:
    constexpr FixedText() noexcept = default;

    // fitted returns the text, or, when it is longer than Capacity, as much of its start as leaves
    // room for the mark, and the mark: what the reader is told in place of the rest. A mark that
    // is itself longer than Capacity is cut like any text.
    static constexpr FixedText fitted(std::string_view text, std::string_view mark) noexcept {
        FixedText out;
        if (text.size() <= Capacity) {
            out.append(text);
            return out;
        }
        out.append(text.substr(0, mark.size() < Capacity ? Capacity - mark.size() : 0));
        out.append(mark);
        out.cut_ = true;
        return out;
    }

    constexpr void append(std::string_view text) noexcept {
        for (char c : text) {
            if (cut_) {
                return;
            }
            if (size_ == Capacity) {
                size_ = Capacity - cut_mark.size();
                for (char mark : cut_mark) {
                    characters_[size_++] = mark;
                }
                cut_ = true;
                return;
            }
            characters_[size_++] = c;
        }
    }

    constexpr const char* data() const noexcept { return characters_; }
    constexpr std::size_t size() const noexcept { return size_; }
    constexpr bool empty() const noexcept { return size_ == 0; }
    constexpr std::string_view view() const noexcept { return std::string_view(characters_, size_); }
    constexpr operator std::string_view() const noexcept { return view(); }
    // cut reports whether the text did not fit.
    constexpr bool cut() const noexcept { return cut_; }

    friend constexpr bool operator==(const FixedText& a, const FixedText& b) noexcept { return a.view() == b.view(); }
    friend constexpr bool operator==(const FixedText& a, std::string_view b) noexcept { return a.view() == b; }

  private:
    char characters_[Capacity + 1]{};
    std::size_t size_ = 0;
    bool cut_ = false;
};

inline constexpr std::size_t static_report_capacity = DICXX_STATIC_REPORT_CAPACITY;
static_assert(static_report_capacity >= 128, "dicxx: DICXX_STATIC_REPORT_CAPACITY must be at least 128: a report that "
                                             "is cut says so in its last line, which needs the room");

// StaticText is the text of a report that the compiler computed, kept in the report itself.
using StaticText = FixedText<static_report_capacity>;

// static_text keeps a rendered report. One that does not fit is cut, and ends with a line that
// says how long it was and which macro sets the capacity.
constexpr StaticText static_text(std::string_view rendered) {
    const std::string mark = "\n[...] the report is cut: it has " + decimal(rendered.size()) +
                             " characters, and DICXX_STATIC_REPORT_CAPACITY is " + decimal(static_report_capacity);
    return StaticText::fitted(rendered, mark);
}

}  // namespace dicxx::detail
