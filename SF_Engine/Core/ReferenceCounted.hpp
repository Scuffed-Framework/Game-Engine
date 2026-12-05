#pragma once
#include <atomic>
#include <cstddef>
#include <mimalloc.h>
#include <new>
#include <utility>

namespace SF::Engine
{
    struct RefCounts
    {
        std::atomic<int> strong{0};
        std::atomic<int> weak{1}; // collective weak ref held by all strong refs

        void (*DestroyObject)(RefCounts *) noexcept = nullptr;

        bool TryAddStrong() noexcept
        {
            int n = strong.load(std::memory_order_relaxed);
            while (n != 0)
                if (strong.compare_exchange_weak(n, n + 1, std::memory_order_acq_rel, std::memory_order_relaxed))
                    return true;
            return false;
        }

        int ReleaseWeak() noexcept
        {
            const int n = weak.fetch_sub(1, std::memory_order_acq_rel) - 1;
            if (n == 0)
                mi_free(this); // counts is at offset 0 of the block
            return n;
        }

        int ReleaseStrong() noexcept
        {
            const int n = strong.fetch_sub(1, std::memory_order_acq_rel) - 1;
            if (n == 0)
            {
                DestroyObject(this);
                ReleaseWeak(); // drop the collective weak ref
            }
            return n;
        }
    };

    template<typename Base>
    class ReferenceCountedObject : public Base
    {
    public:
        template<typename... Args>
        explicit ReferenceCountedObject(RefCounts *pCounts, Args &&...args) :
            Base(std::forward<Args>(args)...), m_pCounts{pCounts}
        {
        }

        ~ReferenceCountedObject() override = default;

        RefCounts *GetRefCounts() const noexcept { return m_pCounts; }

        int AddRef() override { return m_pCounts->strong.fetch_add(1, std::memory_order_relaxed) + 1; }
        int Release() override { return m_pCounts->ReleaseStrong(); }

        int AddWeakRef() noexcept { return m_pCounts->weak.fetch_add(1, std::memory_order_relaxed) + 1; }
        int ReleaseWeakRef() noexcept { return m_pCounts->ReleaseWeak(); }

        int GetNumStrongRefs() const noexcept { return m_pCounts->strong.load(std::memory_order_relaxed); }
        int GetNumWeakRefs() const noexcept { return m_pCounts->weak.load(std::memory_order_relaxed); }

    private:
        RefCounts *m_pCounts;
    };

    namespace Detail
    {
        template<typename T>
        struct RCBlock // standard layout: &block == &block.counts
        {
            RefCounts counts;
            alignas(T) std::byte storage[sizeof(T)];

            T *Object() noexcept { return std::launder(reinterpret_cast<T *>(storage)); }
        };
    } // namespace Detail

    template<typename T, typename... Args>
    T *MakeRC(Args &&...args)
    {
        using Block = Detail::RCBlock<T>;

        void *pMem = mi_malloc_aligned(sizeof(Block), alignof(Block));
        if (!pMem)
            throw std::bad_alloc{};

        Block *pBlock                = ::new (pMem) Block; // value-inits counts; storage left uninitialized
        pBlock->counts.DestroyObject = [](RefCounts *c) noexcept { reinterpret_cast<Block *>(c)->Object()->~T(); };

        try
        {
            return ::new (static_cast<void *>(pBlock->storage)) T(&pBlock->counts, std::forward<Args>(args)...);
        } catch (...)
        {
            mi_free(pBlock); // counts is trivially destructible apart from atomics, nothing to run
            throw;
        }
    }

#define NEW_RC_OBJ(Type, ...) SF::Engine::MakeRC<Type>(__VA_ARGS__)
} // namespace SF::Engine
