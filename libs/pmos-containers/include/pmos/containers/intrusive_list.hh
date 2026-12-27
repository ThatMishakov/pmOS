#pragma once
#include <stddef.h>
#include <utility>

namespace pmos::containers
{

template<typename T> struct DoubleListHead {
    DoubleListHead<T> *next, *prev;
};

template<typename T, DoubleListHead<T> T:: *Head> class CircularDoubleList
{
public:
    DoubleListHead<T> head = {&head, &head};

    class iterator
    {
        friend CircularDoubleList;
        DoubleListHead<T> *current;
        iterator(DoubleListHead<T> *p) noexcept: current(p) {}

    public:
        iterator &operator++() noexcept;
        iterator &operator--() noexcept;

        iterator operator++(int) noexcept;
        iterator operator--(int) noexcept;

        T &operator*() const noexcept;
        T *operator->() const noexcept;

        bool operator==(const iterator &other) const noexcept;
        bool operator!=(const iterator &other) const noexcept;

        // Potentially a very bad idea
        operator T *() const noexcept { return &**this; }
    };

    void push_front(T *p) noexcept;
    void push_back(T *p) noexcept;
    static void remove(T *p) noexcept;
    static void remove(iterator it) noexcept;

    static iterator erase(iterator it) noexcept;
    static iterator erase(T *p) noexcept;

    bool empty() const noexcept;

    iterator begin() noexcept;
    iterator end() noexcept;

    T &front() noexcept;
    T &back() noexcept;

    const T &front() const noexcept;
    const T &back() const noexcept;

    CircularDoubleList() = default;
    CircularDoubleList(const CircularDoubleList &) = delete;
    CircularDoubleList &operator=(const CircularDoubleList &) = delete;

    CircularDoubleList(CircularDoubleList &&) noexcept;
    CircularDoubleList &operator=(CircularDoubleList &&) noexcept;

    void swap(CircularDoubleList &other) noexcept;
};

template<typename T> struct SingleListHead {
    SingleListHead<T> *next;
};

template<typename T, SingleListHead<T> T:: *Head> class SingleList
{
public:
    SingleListHead<T> head = {nullptr};

    class iterator
    {
        friend SingleList;
        SingleListHead<T> *current;
        iterator(SingleListHead<T> *current) noexcept: current(current) {}

    public:
        iterator &operator++() noexcept;
        iterator operator++(int) noexcept;

        T &operator*() const noexcept;
        T *operator->() const noexcept;

        bool operator==(const iterator &other) const noexcept;
        bool operator!=(const iterator &other) const noexcept;

        // Potentially a very bad idea
        operator T *() const noexcept { return &**this; }
    };

    // This can return a nonexistent node
    iterator find_before(T *p) noexcept;
    iterator find(T *p) noexcept;

    iterator push_front(T *p) noexcept;

    static iterator erase_after(iterator it) noexcept;
    static iterator insert_after(iterator it, T *p) noexcept;
    void erase_front() noexcept;

    bool empty() const noexcept;

    iterator begin() noexcept;
    iterator before_begin() noexcept;
    static iterator end() noexcept;

    T &front() noexcept;
    // const T &front() const noexcept;

    SingleList() = default;
    SingleList(const SingleList &) = delete;
    SingleList &operator=(const SingleList &) = delete;

    SingleList(SingleList &&) noexcept;
    SingleList &operator=(SingleList &&) noexcept;

    void swap(SingleList &other) noexcept;

    void splice_after(iterator pos, SingleList &other) noexcept;
};

template<typename T, DoubleListHead<T> T:: *Head>
void CircularDoubleList<T, Head>::push_front(T *p) noexcept
{
    (p->*Head).next = head.next;
    (p->*Head).prev = &head;
    head.next->prev = &(p->*Head);
    head.next       = &(p->*Head);
}

template<typename T, DoubleListHead<T> T:: *Head>
void CircularDoubleList<T, Head>::push_back(T *p) noexcept
{
    (p->*Head).prev = head.prev;
    (p->*Head).next = &head;
    head.prev->next = &(p->*Head);
    head.prev       = &(p->*Head);
}

template<typename T, DoubleListHead<T> T:: *Head>
void CircularDoubleList<T, Head>::remove(T *p) noexcept
{
    (p->*Head).prev->next = (p->*Head).next;
    (p->*Head).next->prev = (p->*Head).prev;
}

template<typename T, DoubleListHead<T> T:: *Head>
void CircularDoubleList<T, Head>::remove(iterator it) noexcept
{
    remove(&*it);
}

template<typename T, DoubleListHead<T> T:: *Head>
typename CircularDoubleList<T, Head>::iterator CircularDoubleList<T, Head>::erase(T *p) noexcept
{
    auto next = (p->*Head).next;
    remove(p);
    return iterator(next);
}

template<typename T, DoubleListHead<T> T:: *Head>
typename CircularDoubleList<T, Head>::iterator CircularDoubleList<T, Head>::erase(iterator it) noexcept
{
    auto next = it;
    ++next;
    remove(it);
    return next;
}

template<typename T, DoubleListHead<T> T:: *Head>
bool CircularDoubleList<T, Head>::empty() const noexcept
{
    return head.next == &head;
}

template<typename T, DoubleListHead<T> T:: *Head>
typename CircularDoubleList<T, Head>::iterator &
    CircularDoubleList<T, Head>::iterator::operator++() noexcept
{
    current = current->next;
    return *this;
}

template<typename T, DoubleListHead<T> T:: *Head>
typename CircularDoubleList<T, Head>::iterator &
    CircularDoubleList<T, Head>::iterator::operator--() noexcept
{
    current = current->prev;
    return *this;
}

template<typename T, DoubleListHead<T> T:: *Head>
typename CircularDoubleList<T, Head>::iterator
    CircularDoubleList<T, Head>::iterator::operator++(int) noexcept
{
    iterator tmp = *this;
    current      = current->next;
    return tmp;
}

template<typename T, DoubleListHead<T> T:: *Head>
typename CircularDoubleList<T, Head>::iterator
    CircularDoubleList<T, Head>::iterator::operator--(int) noexcept
{
    iterator tmp = *this;
    current      = current->prev;
    return tmp;
}

template<typename T, DoubleListHead<T> T:: *Head>
T &CircularDoubleList<T, Head>::iterator::operator*() const noexcept
{
    return *reinterpret_cast<T *>(reinterpret_cast<char *>(current) -
                                  reinterpret_cast<size_t>(&(reinterpret_cast<T *>(0)->*Head)));
}

template<typename T, DoubleListHead<T> T:: *Head>
T *CircularDoubleList<T, Head>::iterator::operator->() const noexcept
{
    return &**this;
}

template<typename T, DoubleListHead<T> T:: *Head>
bool CircularDoubleList<T, Head>::iterator::operator==(
    const CircularDoubleList<T, Head>::iterator &other) const noexcept
{
    return current == other.current;
}

template<typename T, DoubleListHead<T> T:: *Head>
bool CircularDoubleList<T, Head>::iterator::operator!=(
    const CircularDoubleList<T, Head>::iterator &other) const noexcept
{
    return !(*this == other);
}

template<typename T, DoubleListHead<T> T:: *Head>
typename CircularDoubleList<T, Head>::iterator CircularDoubleList<T, Head>::begin() noexcept
{
    return iterator(head.next);
}

template<typename T, DoubleListHead<T> T:: *Head>
typename CircularDoubleList<T, Head>::iterator CircularDoubleList<T, Head>::end() noexcept
{
    return iterator(&head);
}

template<typename T, DoubleListHead<T> T:: *Head> T &CircularDoubleList<T, Head>::front() noexcept
{
    return *begin();
}

template<typename T, DoubleListHead<T> T:: *Head>
CircularDoubleList<T, Head>::CircularDoubleList(CircularDoubleList &&other) noexcept
{
    swap(other);
}

template<typename T, DoubleListHead<T> T:: *Head>
CircularDoubleList<T, Head> &CircularDoubleList<T, Head>::operator=(CircularDoubleList &&other) noexcept
{
    swap(other);
    return *this;
}

template<typename T, DoubleListHead<T> T:: *Head>
void CircularDoubleList<T, Head>::swap(CircularDoubleList &other) noexcept
{
    if (this == &other)
        return;

    auto tmp = head;
    head = other.head;
    other.head = tmp;

    if (head.next == &other.head) {
        head.next = &head;
        head.prev = &head;
    } else {
        head.next->prev = &head;
        head.prev->next = &head;
    }

    if (other.head.next == &head) {
        other.head.next = &other.head;
        other.head.prev = &other.head;
    } else {
        other.head.next->prev = &other.head;
        other.head.prev->next = &other.head;
    }
}

template<typename T, SingleListHead<T> T:: *Head>
typename SingleList<T, Head>::iterator SingleList<T, Head>::push_front(T *p) noexcept
{
    return insert_after(before_begin(), p);
}

template<typename T, SingleListHead<T> T:: *Head>
typename SingleList<T, Head>::iterator SingleList<T, Head>::begin() noexcept
{
    return iterator(head.next);
}

template<typename T, SingleListHead<T> T:: *Head>
typename SingleList<T, Head>::iterator SingleList<T, Head>::before_begin() noexcept
{
    return iterator(&head);
}

template<typename T, SingleListHead<T> T:: *Head>
typename SingleList<T, Head>::iterator SingleList<T, Head>::end() noexcept
{
    return iterator(nullptr);
}

template<typename T, SingleListHead<T> T:: *Head>
bool SingleList<T, Head>::empty() const noexcept
{
    return head.next == nullptr;
}

template<typename T, SingleListHead<T> T:: *Head>
T &SingleList<T, Head>::front() noexcept
{
    return *begin();
}

// template<typename T, SingleListHead<T> T:: *Head>
// const T &SingleList<T, Head>::front() const noexcept
// {
//     return *begin();
// }

template<typename T, SingleListHead<T> T:: *Head>
void SingleList<T, Head>::erase_front() noexcept
{
    erase_after(before_begin());
}

template<typename T, SingleListHead<T> T:: *Head>
typename SingleList<T, Head>::iterator SingleList<T, Head>::erase_after(iterator it) noexcept
{
    auto next = it.current->next;
    it.current->next = next->next;
    return iterator(next->next);
}

template<typename T, SingleListHead<T> T:: *Head>
typename SingleList<T, Head>::iterator &SingleList<T, Head>::iterator::operator++() noexcept
{
    current = current->next;
    return *this;
}

template<typename T, SingleListHead<T> T:: *Head>
typename SingleList<T, Head>::iterator SingleList<T, Head>::iterator::operator++(int) noexcept
{
    iterator tmp = *this;
    current      = current->next;
    return tmp;
}

template<typename T, SingleListHead<T> T:: *Head>
T &SingleList<T, Head>::iterator::operator*() const noexcept
{
    return *reinterpret_cast<T *>(reinterpret_cast<char *>(current) -
                                  reinterpret_cast<size_t>(&(reinterpret_cast<T *>(0)->*Head)));
}

template<typename T, SingleListHead<T> T:: *Head>
T *SingleList<T, Head>::iterator::operator->() const noexcept
{
    return &**this;
}

template<typename T, SingleListHead<T> T:: *Head>
bool SingleList<T, Head>::iterator::operator==(const SingleList<T, Head>::iterator &other) const noexcept
{
    return current == other.current;
}

template<typename T, SingleListHead<T> T:: *Head>
bool SingleList<T, Head>::iterator::operator!=(const SingleList<T, Head>::iterator &other) const noexcept
{
    return current != other.current;
}

template<typename T, SingleListHead<T> T:: *Head>
typename SingleList<T, Head>::iterator SingleList<T, Head>::insert_after(iterator it, T *p) noexcept
{
    (p->*Head).next = it.current->next;
    it.current->next = &(p->*Head);
    return iterator(&(p->*Head));
}

template<typename T, SingleListHead<T> T:: *Head>
typename SingleList<T, Head>::iterator SingleList<T, Head>::find_before(T *p) noexcept
{
    auto it = before_begin();
    while (it.current->next != nullptr and it.current->next != &(p->*Head))
        ++it;
    return it;
}

template<typename T, SingleListHead<T> T:: *Head>
void SingleList<T, Head>::splice_after(typename pmos::containers::SingleList<T, Head>::iterator pos, pmos::containers::SingleList<T, Head> &other) noexcept
{
    if (other.empty())
        return;

    auto first = other.before_begin().current->next;
    auto last = first;
    while (last->next != nullptr)
        last = last->next;

    last->next = pos.current->next;
    pos.current->next = first;

    other.head.next = nullptr;
}

template<typename T, SingleListHead<T> T:: *Head>
SingleList<T, Head>::SingleList(SingleList &&other) noexcept
{
    swap(other);
}

template<typename T, SingleListHead<T> T:: *Head>
void SingleList<T, Head>::swap(SingleList<T, Head> &other) noexcept
{
    std::swap(head, other.head);
}

} // namespace pmos::containers

namespace std
{

template<typename T, pmos::containers::DoubleListHead<T> T:: *Head>
void swap(pmos::containers::CircularDoubleList<T, Head> &a, pmos::containers::CircularDoubleList<T, Head> &b) noexcept
{
    a.swap(b);  
}

template<typename T, pmos::containers::SingleListHead<T> T:: *Head>
void swap(pmos::containers::SingleList<T, Head> &a, pmos::containers::SingleList<T, Head> &b) noexcept
{
    a.swap(b);
}

}
