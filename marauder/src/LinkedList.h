#pragma once

#include <vector>

template <typename T>
class LinkedList {
public:
    LinkedList() = default;

    int size() const {
        return static_cast<int>(items_.size());
    }

    bool isEmpty() const {
        return items_.empty();
    }

    void add(const T &value) {
        items_.push_back(value);
    }

    T &get(int index) {
        return items_.at(index);
    }

    const T &get(int index) const {
        return items_.at(index);
    }

    void set(int index, const T &value) {
        items_.at(index) = value;
    }

    void remove(int index) {
        items_.erase(items_.begin() + index);
    }

    void clear() {
        items_.clear();
    }

private:
    std::vector<T> items_;
};
