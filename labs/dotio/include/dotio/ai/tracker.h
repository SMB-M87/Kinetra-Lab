#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <stdexcept>

namespace dotio {
template <typename T>
concept Activatable = requires(T t) {
    { t.is_active } -> std::convertible_to<bool>;
};

template <typename T> struct Tracker {
  private:
    T *instances_{};
    size_t size_{};
    size_t index_{};
    T *instance_;
    explicit Tracker(T *instance) : instance_(instance) {}

  public:
    explicit Tracker(T *instances, const size_t size, const size_t index)
        : instances_(instances), size_(size), index_(index), instance_(&instances_[0]) {}

    T &operator[](const std::size_t index) { return get_instances()[index % size_]; }

    void add_instance(T instance)
        requires Activatable<T>
    {
        T &i = instances_[index_++] = instance;
        i.is_active = true;

        if (index_ == size_)
            index_ = 0;
    }

    T *get_instances() const { return instances_; }

    [[nodiscard]] size_t get_size() const { return size_; }

    T &operator*() { return *instance_; }

    Tracker &operator++() {
        ++instance_;
        return *this;
    }

    bool operator!=(const Tracker &other) const { return instance_ != other.instance_; }

    Tracker begin() { return Tracker(&instances_[0]); }
    Tracker end() { return Tracker(&instances_[size_]); }

    [[nodiscard]] size_t get_capacity() const { return size_; };

    [[nodiscard]] size_t next() const { return index_; }
    void set_next(size_t index) {
        if (index >= size_)
            throw std::out_of_range("Tracker slot out of range");
        index_ = index;
    }
};

template <typename T, size_t size> struct TrackerData {
  private:
    T objects_[size]{};
    Tracker<T> tracker_;

  public:
    static constexpr std::size_t capacity = size;

    T &operator[](const std::size_t index) { return tracker_[index % size]; }

    void operator+=(T instance) { return tracker_.add_instance(instance); }

    TrackerData() : tracker_(objects_, size, 0) {}
    TrackerData(const TrackerData &other) : TrackerData() { *this = other; }
    TrackerData &operator=(const TrackerData &other) {
        if (this == &other)
            return *this;
        std::copy(std::begin(other.objects_), std::end(other.objects_), std::begin(objects_));
        tracker_.set_next(other.next());
        return *this;
    }

    [[nodiscard]] Tracker<T> &get_tracker() { return tracker_; }
    const T &at(const std::size_t index) const { return objects_[index % size]; }
    [[nodiscard]] std::size_t next() const { return tracker_.next(); }
};
}
