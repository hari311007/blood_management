#pragma once
#include <functional>
#include <stdexcept>
#include <vector>

namespace lifeline {

// Unit IV: class template with a comparator parameter. Pops the "greatest" element first.
template <typename T, typename Compare = std::less<T>>
class PriorityQueue {
    std::vector<T> heap_;
    Compare cmp_;
    void up(size_t i) {
        while (i > 0) {
            size_t p = (i - 1) / 2;
            if (cmp_(heap_[p], heap_[i])) { std::swap(heap_[p], heap_[i]); i = p; } else break;
        }
    }
    void down(size_t i) {
        for (;;) {
            size_t l = 2 * i + 1, r = l + 1, m = i, n = heap_.size();
            if (l < n && cmp_(heap_[m], heap_[l])) m = l;
            if (r < n && cmp_(heap_[m], heap_[r])) m = r;
            if (m == i) break;
            std::swap(heap_[i], heap_[m]);
            i = m;
        }
    }
public:
    void push(const T& v) { heap_.push_back(v); up(heap_.size() - 1); }
    T pop() {
        if (heap_.empty()) throw std::out_of_range("queue empty");
        T top = heap_[0];
        heap_[0] = heap_.back();
        heap_.pop_back();
        if (!heap_.empty()) down(0);
        return top;
    }
    const T& top() const { return heap_.at(0); }
    bool empty() const { return heap_.empty(); }
    size_t size() const { return heap_.size(); }
    void clear() { heap_.clear(); }
    std::vector<T> sorted() const {  // highest priority first, queue untouched
        PriorityQueue copy(*this);
        std::vector<T> out;
        while (!copy.empty()) out.push_back(copy.pop());
        return out;
    }
};

// Unit IV: non-type parameter N and default type T. Keeps the last N values.
template <typename T = double, int N = 7>
class MovingWindow {
    T data_[N];
    int count_ = 0, pos_ = 0;
public:
    MovingWindow() { for (int i = 0; i < N; ++i) data_[i] = T(); }
    void add(T v) { data_[pos_] = v; pos_ = (pos_ + 1) % N; if (count_ < N) ++count_; }
    T sum() const { T s = T(); for (int i = 0; i < count_; ++i) s += data_[i]; return s; }
    double average() const { return count_ == 0 ? 0.0 : static_cast<double>(sum()) / count_; }
    int size() const { return count_; }
    static constexpr int capacity() { return N; }
};

// Unit IV: overloaded function templates
template <typename T> T maxOf(T a, T b) { return a > b ? a : b; }
template <typename T> T maxOf(T a, T b, T c) { return maxOf(maxOf(a, b), c); }
template <typename T> T clampTo(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

}  // namespace lifeline