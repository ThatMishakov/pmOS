#pragma once
#include <stddef.h>
#include "intrusive_list.hh"
#include "vector.hh"
#include <bit>

namespace pmos::containers
{

template<typename Type, DoubleListHead<Type> Type:: *Head, size_t BucketCount, class Hash>
class HashMap
{
public:

    void insert(Type *item) noexcept;
    void remove(Type *item) noexcept;

    Type *find(auto &&key) noexcept;

private:
    struct Bucket {
        CircularDoubleList<Type, Head> list;
    };

    Bucket buckets[BucketCount];
    Hash hash_func;
};

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
class SingleHashMap
{
public:
    using list_type = SingleList<Type, Head>;
    using local_iterator = typename list_type::iterator;
    using size_type = size_t;

    struct iterator
    {
        friend SingleHashMap;
        typename list_type::iterator current;
        SingleHashMap *parent;
        iterator(typename list_type::iterator p, SingleHashMap *h) noexcept: current(p), parent(h) {}

        bool operator==(const iterator &other) const noexcept;
        bool operator!=(const iterator &other) const noexcept;

        Type &operator*() const noexcept;
        Type *operator->() const noexcept;

        // Potentially a very bad idea
        operator Type *() const noexcept;
    };

    // end() -> fail
    iterator insert(Type *item) noexcept;
    iterator remove(Type *item) noexcept;

    iterator find(auto &&key) noexcept;

    bool ensure_capacity(size_t capacity) noexcept;

    bool empty() const noexcept;
    size_t size() const noexcept;

    list_type to_list() noexcept;

    iterator begin() noexcept;
    iterator end() noexcept;

    template< typename K >
    constexpr size_type bucket( const K& x ) const;

    constexpr size_type bucket_count() const;
private:
    struct Bucket {
        list_type list;
    };
    using bucket_storage = vector<Bucket>;

    size_t count = 0;
    bucket_storage buckets;
    [[no_unique_address]] Hash hash_func;
    [[no_unique_address]] KeyOf key_of;

    iterator get_next(size_t bucket_index, typename list_type::iterator it) noexcept;

    void move_to(bucket_storage &from, bucket_storage &to) noexcept;
    bool should_rehash(size_t including = 0) const noexcept;

    static constexpr size_t min_size = 8;
};

template<typename Type, DoubleListHead<Type> Type:: *Head, size_t BucketCount, class Hash>
void HashMap<Type, Head, BucketCount, Hash>::insert(Type *item) noexcept
{
    size_t bucket_index = hash_func(*item) % BucketCount;
    buckets[bucket_index].list.push_back(item);
}

template<typename Type, DoubleListHead<Type> Type:: *Head, size_t BucketCount, class Hash>
void HashMap<Type, Head, BucketCount, Hash>::remove(Type *item) noexcept
{
    size_t bucket_index = hash_func(*item) % BucketCount;
    buckets[bucket_index].list.remove(item);
}

template<typename Type, DoubleListHead<Type> Type:: *Head, size_t BucketCount, class Hash>
Type *HashMap<Type, Head, BucketCount, Hash>::find(auto &&key) noexcept
{
    size_t bucket_index = hash_func(key) % BucketCount;
    auto &bucket = buckets[bucket_index];
    for (auto it = bucket.list.begin(); it != bucket.list.end(); ++it) {
        if (key == *it) {
            return &*it;
        }
    }
    return nullptr;
}


template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
typename SingleHashMap<Type, Head, KeyOf, Hash>::list_type SingleHashMap<Type, Head, KeyOf, Hash>::to_list() noexcept
{
    list_type result;
    for (auto &bucket: buckets)
        result.splice_after(result.before_begin(), bucket.list);
    count = 0;
    return result;
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
bool SingleHashMap<Type, Head, KeyOf, Hash>::empty() const noexcept
{
    return count == 0;
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
size_t SingleHashMap<Type, Head, KeyOf, Hash>::size() const noexcept
{
    return count;
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
typename SingleHashMap<Type, Head, KeyOf, Hash>::iterator SingleHashMap<Type, Head, KeyOf, Hash>::end() noexcept
{
    return iterator(list_type::end(), this);
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
typename SingleHashMap<Type, Head, KeyOf, Hash>::iterator SingleHashMap<Type, Head, KeyOf, Hash>::remove(Type *item) noexcept
{
    if (empty())
        return end();

    size_t bucket_index = hash_func(key_of(*item)) & (buckets.size() - 1);
    auto &bucket = buckets[bucket_index];
    auto it = bucket.list.find_before(item);
    local_iterator next = bucket.list.end();
    if (it != bucket.list.end()) {
        next = bucket.list.erase_after(it);
        --count;
    }
    return get_next(bucket_index, next);
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
typename SingleHashMap<Type, Head, KeyOf, Hash>::iterator SingleHashMap<Type, Head, KeyOf, Hash>::get_next(size_t bucket_index, typename list_type::iterator it) noexcept
{
    if (it != list_type::end())
        return iterator(it, this);

    for (size_t i = bucket_index + 1; i < buckets.size(); ++i) {
        auto &bucket = buckets[i];
        if (!bucket.list.empty())
            return iterator(bucket.list.begin(), this);
    }

    return end();
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
typename SingleHashMap<Type, Head, KeyOf, Hash>::iterator SingleHashMap<Type, Head, KeyOf, Hash>::find(auto &&key) noexcept
{
    if (empty())
        return end();

    size_t bucket_index = hash_func(key) & (buckets.size() - 1);
    auto &bucket = buckets[bucket_index];
    for (auto it = bucket.list.begin(); it != bucket.list.end(); ++it) {
        if (key == key_of(*it)) {
            return iterator(it, this);
        }
    }

    return end();
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
Type *SingleHashMap<Type, Head, KeyOf, Hash>::iterator::operator->() const noexcept
{
    return current.operator->();
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
Type &SingleHashMap<Type, Head, KeyOf, Hash>::iterator::operator*() const noexcept
{
    return current.operator*();
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
bool SingleHashMap<Type, Head, KeyOf, Hash>::iterator::operator!=(const iterator &other) const noexcept
{
    return !operator==(other);
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
bool SingleHashMap<Type, Head, KeyOf, Hash>::iterator::operator==(const iterator &other) const noexcept
{
    return current == other.current;
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
typename SingleHashMap<Type, Head, KeyOf, Hash>::iterator SingleHashMap<Type, Head, KeyOf, Hash>::insert(Type *item) noexcept
{
    if (buckets.empty() && !buckets.resize(8))
        return end();

    if (should_rehash(1)) {
        bucket_storage new_buckets;
        auto new_capacity = buckets.size() * 2;
        if (new_buckets.resize(new_capacity)) {
            move_to(buckets, new_buckets);
            buckets.swap(new_buckets);
        }
    }

    size_t bucket_index = hash_func(key_of(*item)) & (buckets.size() - 1);
    auto &bucket = buckets[bucket_index];
    auto it = bucket.list.push_front(item);
    ++count;
    return iterator(it, this);
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
void SingleHashMap<Type, Head, KeyOf, Hash>::move_to(bucket_storage &from, bucket_storage &to) noexcept
{
    for (auto &bucket: from) {
        for (auto it = bucket.list.begin(); it != bucket.list.end(); it = bucket.list.begin()) {
            bucket.list.erase_after(bucket.list.before_begin());
            size_t new_bucket_index = hash_func(key_of(*it)) & (to.size() - 1);
            auto &new_bucket = to[new_bucket_index];
            new_bucket.list.push_front(&*it);
        }
    }
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
bool SingleHashMap<Type, Head, KeyOf, Hash>::should_rehash(size_t including) const noexcept
{
    return ((count + including) >= buckets.size()) || ((count + including) * 4 < buckets.size() && buckets.size() > min_size);
}

template<typename Type, SingleListHead<Type> Type:: *Head, class KeyOf, class Hash>
bool SingleHashMap<Type, Head, KeyOf, Hash>::ensure_capacity(size_t capacity) noexcept
{
    if (capacity <= buckets.size())
        return true;

    constexpr size_t max_pow2 = size_t(1) << (sizeof(size_t) * 8 - 1);
    if (capacity > max_pow2)
        return false;

    size_t new_capacity = capacity < 8 ? 8 : std::bit_ceil(capacity);

    bucket_storage new_buckets;
    if (!new_buckets.resize(new_capacity))
        return false;

    move_to(buckets, new_buckets);
    buckets.swap(new_buckets);
    return true;
}

} // namespace pmos::containers
