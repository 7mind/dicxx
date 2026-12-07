// Set<T>: the component that a set binding makes.
#pragma once

#include <cstddef>
#include <iterator>
#include <vector>

namespace dicxx {

namespace detail {
template <class T> struct SetAccess;
}

// Set<T> is the component of a set of T: the elements whose condition the activation satisfies, in
// the order of their definition. A component asks for it like for any other:
//
//     explicit Monitor(const dicxx::Set<HealthCheck>& checks);
//
// The elements are components of the locator, each made by its own binding; the set refers to
// them. T may be an interface: an element is then an object of an implementing class.
template <class T> class Set {
  public:
    class iterator {
      public:
        using iterator_category = std::random_access_iterator_tag;
        using value_type = T;
        using difference_type = std::ptrdiff_t;
        using pointer = T*;
        using reference = T&;

        iterator() = default;
        reference operator*() const { return **at_; }
        pointer operator->() const { return *at_; }
        reference operator[](difference_type n) const { return *at_[n]; }
        iterator& operator++() {
            ++at_;
            return *this;
        }
        iterator operator++(int) {
            iterator old = *this;
            ++at_;
            return old;
        }
        iterator& operator--() {
            --at_;
            return *this;
        }
        iterator operator--(int) {
            iterator old = *this;
            --at_;
            return old;
        }
        iterator& operator+=(difference_type n) {
            at_ += n;
            return *this;
        }
        iterator& operator-=(difference_type n) {
            at_ -= n;
            return *this;
        }
        friend iterator operator+(iterator i, difference_type n) { return i += n; }
        friend iterator operator+(difference_type n, iterator i) { return i += n; }
        friend iterator operator-(iterator i, difference_type n) { return i -= n; }
        friend difference_type operator-(const iterator& a, const iterator& b) { return a.at_ - b.at_; }
        friend bool operator==(const iterator& a, const iterator& b) = default;
        friend auto operator<=>(const iterator& a, const iterator& b) = default;

      private:
        friend class Set;
        explicit iterator(T* const* at) : at_(at) {}
        T* const* at_ = nullptr;
    };
    using const_iterator = iterator;
    using value_type = T;

    Set() = default;

    std::size_t size() const noexcept { return elements_.size(); }
    bool empty() const noexcept { return elements_.empty(); }
    T& operator[](std::size_t index) const { return *elements_[index]; }
    iterator begin() const noexcept { return iterator(elements_.data()); }
    iterator end() const noexcept { return iterator(elements_.data() + elements_.size()); }

  private:
    friend struct detail::SetAccess<T>;
    std::vector<T*> elements_;
};

namespace detail {

template <class T> struct SetAccess {
    static void add(Set<T>& set, T* element) { set.elements_.push_back(element); }
};

}  // namespace detail

}  // namespace dicxx
