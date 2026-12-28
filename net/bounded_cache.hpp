// bounded_cache.hpp — FIFO-bounded unordered_map/set for server-fed caches.
//
// A hostile or buggy server can mint distinct ids forever (objects, names,
// items, quests, cooldowns...). Every cache keyed by a server-supplied id
// therefore has a hard cap: inserting past it evicts the oldest-inserted
// entry. Reads do not refresh order (a name seen once long ago is exactly
// what should go first), and re-inserting an existing key keeps its place.
#pragma once
#include <cstddef>
#include <deque>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace w3n {

template <typename K, typename V>
class BoundedMap {
public:
    using Map = std::unordered_map<K, V>;
    using iterator = typename Map::iterator;
    using const_iterator = typename Map::const_iterator;

    explicit BoundedMap(size_t cap) : cap_(cap ? cap : 1) {}

    size_t size() const { return map_.size(); }
    size_t capacity() const { return cap_; }
    bool empty() const { return map_.empty(); }
    size_t count(const K& k) const { return map_.count(k); }
    bool contains(const K& k) const { return map_.count(k) != 0; }
    iterator find(const K& k) { return map_.find(k); }
    const_iterator find(const K& k) const { return map_.find(k); }
    iterator begin() { return map_.begin(); }
    iterator end() { return map_.end(); }
    const_iterator begin() const { return map_.begin(); }
    const_iterator end() const { return map_.end(); }

    void clear() {
        map_.clear();
        order_.clear();
    }
    size_t erase(const K& k) { return map_.erase(k); }   // order_ keeps a stale key; eviction skips it
    iterator erase(iterator it) { return map_.erase(it); }

    // Insert or (when overwrite) replace. Returns false when the key already
    // exists and overwrite is off — the first answer for an id stands.
    bool put(const K& k, V v, bool overwrite = true) {
        auto it = map_.find(k);
        if (it != map_.end()) {
            if (!overwrite) return false;
            it->second = std::move(v);
            return true;
        }
        makeRoom();
        map_.emplace(k, std::move(v));
        order_.push_back(k);
        compact();
        return true;
    }
    bool putIfAbsent(const K& k, V v) { return put(k, std::move(v), false); }

    V& operator[](const K& k) {
        auto it = map_.find(k);
        if (it != map_.end()) return it->second;
        makeRoom();
        auto [ins, ok] = map_.emplace(k, V{});
        (void)ok;
        order_.push_back(k);
        compact();
        return ins->second;
    }

    // Drop every entry matching pred(key, value); returns how many went.
    template <typename Pred>
    size_t pruneIf(Pred pred) {
        size_t dropped = 0;
        for (auto it = map_.begin(); it != map_.end();) {
            if (pred(it->first, it->second)) {
                it = map_.erase(it);
                ++dropped;
            } else ++it;
        }
        return dropped;
    }

private:
    void makeRoom() {
        while (map_.size() >= cap_ && !order_.empty()) {
            const K oldest = order_.front();
            order_.pop_front();
            map_.erase(oldest);   // a stale key erases nothing; keep looking
        }
        // order_ exhausted but the map is still full can only happen if
        // entries arrived without put/[]; evict arbitrarily rather than grow.
        while (map_.size() >= cap_ && !map_.empty()) map_.erase(map_.begin());
    }
    void compact() {
        if (order_.size() <= cap_ * 2 + 64) return;
        std::deque<K> kept;
        for (const K& k : order_)
            if (map_.count(k)) kept.push_back(k);
        order_.swap(kept);
    }

    size_t cap_;
    Map map_;
    std::deque<K> order_;
};

template <typename K>
class BoundedSet {
public:
    using Set = std::unordered_set<K>;
    using iterator = typename Set::iterator;
    using const_iterator = typename Set::const_iterator;

    explicit BoundedSet(size_t cap) : cap_(cap ? cap : 1) {}

    size_t size() const { return set_.size(); }
    size_t capacity() const { return cap_; }
    bool empty() const { return set_.empty(); }
    size_t count(const K& k) const { return set_.count(k); }
    bool contains(const K& k) const { return set_.count(k) != 0; }
    iterator find(const K& k) { return set_.find(k); }
    const_iterator find(const K& k) const { return set_.find(k); }
    iterator begin() { return set_.begin(); }
    iterator end() { return set_.end(); }
    const_iterator begin() const { return set_.begin(); }
    const_iterator end() const { return set_.end(); }

    void clear() {
        set_.clear();
        order_.clear();
    }
    size_t erase(const K& k) { return set_.erase(k); }
    iterator erase(iterator it) { return set_.erase(it); }

    std::pair<iterator, bool> insert(const K& k) {
        auto it = set_.find(k);
        if (it != set_.end()) return {it, false};
        while (set_.size() >= cap_ && !order_.empty()) {
            const K oldest = order_.front();
            order_.pop_front();
            set_.erase(oldest);
        }
        while (set_.size() >= cap_ && !set_.empty()) set_.erase(set_.begin());
        auto out = set_.insert(k);
        order_.push_back(k);
        if (order_.size() > cap_ * 2 + 64) {
            std::deque<K> kept;
            for (const K& x : order_)
                if (set_.count(x)) kept.push_back(x);
            order_.swap(kept);
        }
        return out;
    }

private:
    size_t cap_;
    Set set_;
    std::deque<K> order_;
};

}  // namespace w3n
