// A hash table that works during constant evaluation, where the standard associative containers
// do not.
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace dicxx::detail {

// IndexMap gives every distinct key the next index, starting at 0, in the order of first
// insertion. Values live in vectors of the caller, indexed by what the map returns.
//
// Hash is a function object from a key to std::uint64_t; equal keys must hash alike. Keys are
// compared with ==.
template <class K, class Hash> class IndexMap {
  public:
    // absent is what find returns for a key that was not inserted.
    static constexpr std::int32_t absent = -1;

    constexpr std::int32_t find(const K& key) const {
        if (slots_.empty()) {
            return absent;
        }
        const std::uint64_t hash = Hash{}(key);
        for (std::size_t slot = hash & mask();; slot = (slot + 1) & mask()) {
            const std::int32_t index = slots_[slot];
            if (index == absent) {
                return absent;
            }
            if (hashes_[static_cast<std::size_t>(index)] == hash && keys_[static_cast<std::size_t>(index)] == key) {
                return index;
            }
        }
    }

    constexpr bool contains(const K& key) const { return find(key) != absent; }

    // insert returns the index of the key and whether the key is new.
    constexpr std::pair<std::int32_t, bool> insert(const K& key) {
        if (std::int32_t found = find(key); found != absent) {
            return {found, false};
        }
        if ((keys_.size() + 1) * max_load_denominator > slots_.size() * max_load_numerator) {
            grow();
        }
        const std::uint64_t hash = Hash{}(key);
        const std::int32_t index = static_cast<std::int32_t>(keys_.size());
        keys_.push_back(key);
        hashes_.push_back(hash);
        place(hash, index);
        return {index, true};
    }

    // keys returns the keys in the order of their indices.
    constexpr const std::vector<K>& keys() const noexcept { return keys_; }
    constexpr std::size_t size() const noexcept { return keys_.size(); }
    constexpr const K& operator[](std::int32_t index) const { return keys_[static_cast<std::size_t>(index)]; }

  private:
    static constexpr std::size_t initial_slots = 16;
    // at most three quarters of the slots are taken
    static constexpr std::size_t max_load_numerator = 3;
    static constexpr std::size_t max_load_denominator = 4;

    constexpr std::size_t mask() const noexcept { return slots_.size() - 1; }

    constexpr void place(std::uint64_t hash, std::int32_t index) {
        std::size_t slot = hash & mask();
        while (slots_[slot] != absent) {
            slot = (slot + 1) & mask();
        }
        slots_[slot] = index;
    }

    constexpr void grow() {
        const std::size_t size = slots_.empty() ? initial_slots : slots_.size() * 2;
        slots_.assign(size, absent);
        for (std::size_t i = 0; i < keys_.size(); ++i) {
            place(hashes_[i], static_cast<std::int32_t>(i));
        }
    }

    std::vector<K> keys_;
    std::vector<std::uint64_t> hashes_;
    // the number of slots is a power of two
    std::vector<std::int32_t> slots_;
};

}  // namespace dicxx::detail
