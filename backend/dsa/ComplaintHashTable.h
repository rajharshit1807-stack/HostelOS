#ifndef COMPLAINT_HASH_TABLE_H
#define COMPLAINT_HASH_TABLE_H

#include <cstddef>
#include <string>
#include <vector>

/*
 * Educational Hash Table with Separate Chaining and Dynamic Rehashing.
 * Used for O(1) average-case lookup of complaints by complaintId.
 * Time Complexities:
 *   - insert() / upsert() / find() / remove(): O(1) average, O(n) worst-case
 *   - rehash(): O(n) when load factor exceeds 0.75 (amortized O(1) per insert)
 */
template <typename ValueType>
class ComplaintHashTable {
private:
    struct Entry {
        std::string key;
        ValueType value;
    };

    std::vector<std::vector<Entry>> buckets;
    std::size_t count;

    static std::size_t computeHash(const std::string& key, std::size_t bucketCount) {
        std::size_t hash = 0;
        for (char ch : key) {
            hash = hash * 131 + static_cast<unsigned char>(ch);
        }
        return hash % bucketCount;
    }

    void rehash(std::size_t newBucketCount) {
        std::vector<std::vector<Entry>> newBuckets(newBucketCount);
        for (const auto& bucket : buckets) {
            for (const auto& entry : bucket) {
                std::size_t idx = computeHash(entry.key, newBucketCount);
                newBuckets[idx].push_back(entry);
            }
        }
        buckets.swap(newBuckets);
    }

public:
    explicit ComplaintHashTable(std::size_t initialBuckets = 17)
        : buckets(initialBuckets > 0 ? initialBuckets : 17), count(0) {}

    std::size_t size() const {
        return count;
    }

    bool isEmpty() const {
        return count == 0;
    }

    std::size_t bucketCount() const {
        return buckets.size();
    }

    double loadFactor() const {
        return static_cast<double>(count) / static_cast<double>(buckets.size());
    }

    void clear() {
        for (auto& bucket : buckets) {
            bucket.clear();
        }
        count = 0;
    }

    // Inserts a new key-value pair; returns false if key already exists (prevents duplicates)
    bool insert(const std::string& key, const ValueType& value) {
        if (contains(key)) {
            return false;
        }
        if (static_cast<double>(count + 1) / static_cast<double>(buckets.size()) > 0.75) {
            rehash(buckets.size() * 2 + 1);
        }
        std::size_t idx = computeHash(key, buckets.size());
        buckets[idx].push_back(Entry{key, value});
        ++count;
        return true;
    }

    // Inserts or updates an existing key's value
    void upsert(const std::string& key, const ValueType& value) {
        std::size_t idx = computeHash(key, buckets.size());
        for (auto& entry : buckets[idx]) {
            if (entry.key == key) {
                entry.value = value;
                return;
            }
        }
        if (static_cast<double>(count + 1) / static_cast<double>(buckets.size()) > 0.75) {
            rehash(buckets.size() * 2 + 1);
            idx = computeHash(key, buckets.size());
        }
        buckets[idx].push_back(Entry{key, value});
        ++count;
    }

    bool contains(const std::string& key) const {
        std::size_t idx = computeHash(key, buckets.size());
        for (const auto& entry : buckets[idx]) {
            if (entry.key == key) {
                return true;
            }
        }
        return false;
    }

    bool find(const std::string& key, ValueType& outValue) const {
        std::size_t idx = computeHash(key, buckets.size());
        for (const auto& entry : buckets[idx]) {
            if (entry.key == key) {
                outValue = entry.value;
                return true;
            }
        }
        return false;
    }

    bool remove(const std::string& key) {
        std::size_t idx = computeHash(key, buckets.size());
        auto& bucket = buckets[idx];
        for (std::size_t i = 0; i < bucket.size(); ++i) {
            if (bucket[i].key == key) {
                bucket[i] = bucket.back();
                bucket.pop_back();
                --count;
                return true;
            }
        }
        return false;
    }
};

#endif
