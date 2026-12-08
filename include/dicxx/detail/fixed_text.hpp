// FixedText: a text that is put together during constant evaluation and leaves it as a value,
// where there is no std::define_static_string (P3491) to give it static storage.
#pragma once

#include <cstddef>
#include <string_view>

namespace dicxx::detail {

// cut_mark is what a text ends with when it did not fit: the reader must see that something is
// missing.
inline constexpr std::string_view cut_mark = " [...]";

// FixedText<Capacity> holds at most Capacity characters. What is appended beyond that is dropped,
// and the text then ends with cut_mark.
//
// It has data() and size(), which is what the message of a static_assert needs (P2741).
template <std::size_t Capacity> class FixedText {
    static_assert(Capacity >= cut_mark.size(), "dicxx: a FixedText must have room for the mark of a text that was cut");

  public:
    constexpr FixedText() noexcept = default;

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
    constexpr std::string_view view() const noexcept { return std::string_view(characters_, size_); }
    constexpr operator std::string_view() const noexcept { return view(); }
    // cut reports whether the text did not fit.
    constexpr bool cut() const noexcept { return cut_; }

  private:
    char characters_[Capacity + 1]{};
    std::size_t size_ = 0;
    bool cut_ = false;
};

}  // namespace dicxx::detail
